#include "mixvera/ui/media/live_providers.hpp"

#include "mixvera/ui/media/chroma_key.hpp"
#include "mixvera/ui/media/recorder.hpp"
#include "mixvera/ui/media/ndi_runtime.hpp"
#include "mixvera/ui/media/replay_buffer.hpp"

#include <QAudioDevice>
#include <QCamera>
#include <QCameraDevice>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFont>
#include <QHash>
#include <QImageReader>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QVideoFrame>
#include <QVideoSink>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

#ifdef Q_OS_WIN
#include <windows.h>
#include <tlhelp32.h>
#endif

namespace mixvera::ui {

namespace {

QString param(const core::InputDescriptor& input, const char* key,
    const QString& fallback = QString())
{
    const auto it = input.params.find(key);
    if (it == input.params.end() || it->second.empty()) {
        return fallback;
    }
    return QString::fromStdString(it->second);
}

bool boolParam(const core::InputDescriptor& input, const char* key, bool fallback)
{
    const QString value = param(input, key);
    if (value.isEmpty()) {
        return fallback;
    }
    return value == "1" || value.compare("true", Qt::CaseInsensitive) == 0;
}

int intParam(const core::InputDescriptor& input, const char* key, int fallback, int minimum,
    int maximum)
{
    bool ok = false;
    const int value = param(input, key).toInt(&ok);
    return ok ? std::clamp(value, minimum, maximum) : fallback;
}

QImage placeholder(const QSize& size, const QString& text)
{
    const QSize canvas = size.isValid() && !size.isEmpty() ? size : QSize(1280, 720);
    QImage image(canvas, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor("#101317"));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font = painter.font();
    font.setPixelSize(std::max(16, canvas.width() / 48));
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(QColor("#d8dde5"));
    painter.drawText(image.rect().adjusted(40, 40, -40, -40),
        Qt::AlignCenter | Qt::TextWordWrap, text);
    return image;
}

QImage coverImage(const QImage& source, const QSize& size)
{
    if (source.isNull() || !size.isValid()) {
        return QImage();
    }
    QImage scaled = source.scaled(size, Qt::KeepAspectRatioByExpanding,
        Qt::SmoothTransformation);
    const int x = (scaled.width() - size.width()) / 2;
    const int y = (scaled.height() - size.height()) / 2;
    return scaled.copy(x, y, size.width(), size.height());
}

QString hwAccelArgument()
{
    const QString mode = QSettings().value("decoders/hwAccel", "auto").toString();
    if (mode.isEmpty() || mode == "auto" || mode == "none") {
        return QString();
    }
    return mode;
}

QStringList ffmpegInputArguments(const QString& source, bool dvd)
{
    QStringList arguments;
    if (dvd) {
        arguments << "-f" << "dvdvideo";
    } else if (source.startsWith("rtsp://", Qt::CaseInsensitive)) {
        arguments << "-rtsp_transport" << "tcp";
    } else if (source.startsWith("http://", Qt::CaseInsensitive)
        || source.startsWith("https://", Qt::CaseInsensitive)) {
        arguments << "-reconnect" << "1" << "-reconnect_streamed" << "1"
                  << "-reconnect_delay_max" << "5";
    } else if (source.startsWith("srt://", Qt::CaseInsensitive)
        || source.startsWith("udp://", Qt::CaseInsensitive)
        || source.startsWith("rist://", Qt::CaseInsensitive)) {
        arguments << "-fflags" << "nobuffer";
    }
    const QString hw = hwAccelArgument();
    if (!hw.isEmpty() && !dvd) {
        arguments << "-hwaccel" << hw;
    }
    arguments << "-i" << source;
    return arguments;
}

/// Shared ffmpeg rawvideo puller used by Stream/SRT and DVD. Decoding happens
/// in ffmpeg; Mixvera only receives canvas-sized BGRA frames, which keeps the
/// provider independent of every container and codec Qt might not ship.
class FfmpegVideoProvider final : public SourceProvider {
public:
    FfmpegVideoProvider(const core::InputDescriptor& input, bool dvd)
        : source_(param(input, "url", param(input, "file")))
        , dvd_(dvd)
        , loop_(boolParam(input, "loop", !dvd))
        , fps_(intParam(input, "fps", 30, 1, 120))
        , name_(QString::fromStdString(input.name))
        , retryClock_(new QElapsedTimer)
    {
        if (source_.isEmpty()) {
            error_ = dvd_ ? QObject::tr("Choose a DVD folder, disc or ISO")
                          : QObject::tr("Enter a stream URL");
        }
        retryClock_->start();
    }

    ~FfmpegVideoProvider() override
    {
        stop();
    }

    void setCanvasSize(QSize size) override
    {
        if (!size.isValid() || size.isEmpty() || size == canvas_) {
            return;
        }
        canvas_ = size;
        stop();
    }

    QImage frame() override
    {
        if (!error_.isEmpty() && source_.isEmpty()) {
            return placeholder(canvas_, error_);
        }
        ensureStarted();
        if (!process_) {
            return placeholder(canvas_, error_.isEmpty() ? QObject::tr("Starting decoder…")
                                                        : error_);
        }

        buffer_.append(process_->readAllStandardOutput());
        if (canvas_.isValid()) {
            const int frameBytes = canvas_.width() * canvas_.height() * 4;
            if (frameBytes > 0 && buffer_.size() >= frameBytes) {
                // Keep at most four frames. A live decoder can deliver faster
                // than the UI tick; stale frames must not queue up latency.
                if (buffer_.size() > frameBytes * 4) {
                    buffer_.remove(0, buffer_.size() - frameBytes * 4);
                }
                const int offset = buffer_.size() - frameBytes;
                latest_ = QImage(reinterpret_cast<const uchar*>(buffer_.constData() + offset),
                    canvas_.width(), canvas_.height(), canvas_.width() * 4,
                    QImage::Format_RGB32)
                              .copy();
                buffer_.remove(0, offset);
            }
        }

        if (process_->state() == QProcess::NotRunning && retryClock_->elapsed() > 3000) {
            const QString stderrText = QString::fromUtf8(process_->readAllStandardError()).trimmed();
            if (!stderrText.isEmpty()) {
                error_ = stderrText.split('\n').last().trimmed();
            } else {
                error_ = dvd_ ? QObject::tr("DVD playback ended")
                              : QObject::tr("Stream disconnected; retrying");
            }
            stop();
            retryClock_->restart();
            if (!loop_) {
                // Honour the per-input loop switch: hold the last frame and
                // wait for an explicit restart instead of replaying forever.
                ended_ = true;
            }
        }
        if (latest_.isNull()) {
            return placeholder(canvas_, error_.isEmpty() ? QObject::tr("Starting decoder…")
                                                         : error_);
        }
        return latest_;
    }

    QString detail() const override
    {
        if (!error_.isEmpty()) {
            return error_;
        }
        return QObject::tr("%1: %2").arg(dvd_ ? QObject::tr("DVD") : QObject::tr("Stream"),
            name_.isEmpty() ? source_ : name_);
    }

    bool ready() const override { return !latest_.isNull(); }

    void restart() override
    {
        stop();
        latest_ = QImage();
        error_.clear();
        ended_ = false;
        retryClock_->restart();
    }

private:
    void ensureStarted()
    {
        if (process_ || source_.isEmpty() || !canvas_.isValid() || ended_) {
            return;
        }
        const QString ffmpeg = findFfmpeg();
        if (ffmpeg.isEmpty()) {
            error_ = QObject::tr(
                "ffmpeg was not found. Put ffmpeg.exe beside Mixvera.exe, in "
                "ffmpeg\\bin, or set MIXVERA_FFMPEG.");
            return;
        }
        QStringList arguments = {"-hide_banner", "-loglevel", "error", "-nostdin"};
        if (loop_ && !dvd_) {
            arguments << "-stream_loop" << "-1";
        }
        arguments << ffmpegInputArguments(source_, dvd_);
        arguments << "-an" << "-sn";
        arguments << "-vf"
                  << QString("scale=%1:%2:force_original_aspect_ratio=decrease,"
                             "pad=%1:%2:(ow-iw)/2:(oh-ih)/2:color=black,fps=%3")
                         .arg(canvas_.width())
                         .arg(canvas_.height())
                         .arg(fps_);
        arguments << "-f" << "rawvideo" << "-pix_fmt" << "bgra" << "pipe:1";

        process_ = new QProcess;
        process_->setProgram(ffmpeg);
        process_->setArguments(arguments);
        process_->setProcessChannelMode(QProcess::SeparateChannels);
        QObject::connect(process_, &QProcess::finished, process_,
            [this](int, QProcess::ExitStatus) { retryClock_->restart(); });
        process_->start();
        buffer_.clear();
        error_.clear();
    }

    void stop()
    {
        if (!process_) {
            return;
        }
        if (process_->state() != QProcess::NotRunning) {
            process_->kill();
            process_->waitForFinished(1000);
        }
        delete process_;
        process_ = nullptr;
        buffer_.clear();
    }

    QString source_;
    bool dvd_ = false;
    bool loop_ = true;
    bool ended_ = false;
    int fps_ = 30;
    QString name_;
    QSize canvas_;
    QProcess* process_ = nullptr;
    QByteArray buffer_;
    QImage latest_;
    QString error_;
    std::unique_ptr<QElapsedTimer> retryClock_;
};

QString naturalSlideKey(const QString& fileName)
{
    // PowerPoint names exports Slide1.PNG, Slide2.PNG, ... Slide10.PNG.
    static const QRegularExpression number("(\\d+)");
    const auto match = number.match(fileName);
    if (!match.hasMatch()) {
        return fileName;
    }
    return QString("%1").arg(match.captured(1).toInt(), 6, 10, QLatin1Char('0'));
}

class PowerPointProvider final : public SourceProvider {
public:
    explicit PowerPointProvider(const core::InputDescriptor& input)
        : path_(param(input, "file"))
        , intervalMs_(intParam(input, "interval", 5, 1, 3600) * 1000)
        , loop_(boolParam(input, "loop", true))
        , clock_(new QElapsedTimer)
    {
        clock_->start();
        if (path_.isEmpty()) {
            error_ = QObject::tr("Choose a PowerPoint presentation");
        } else if (!QFileInfo::exists(path_)) {
            error_ = QObject::tr("PowerPoint file not found");
        }
    }

    ~PowerPointProvider() override
    {
        if (process_) {
            process_->kill();
            process_->waitForFinished(1000);
            delete process_;
        }
    }

    void setCanvasSize(QSize size) override
    {
        if (size.isValid() && !size.isEmpty()) {
            canvas_ = size;
        }
    }

    QImage frame() override
    {
        ensureExport();
        if (!error_.isEmpty()) {
            return placeholder(canvas_, error_);
        }
        if (!exportDone_) {
            return placeholder(canvas_, QObject::tr("Exporting PowerPoint slides…"));
        }
        if (slides_.isEmpty()) {
            return placeholder(canvas_, QObject::tr("No slides were exported"));
        }
        if (intervalMs_ > 0 && clock_->elapsed() >= intervalMs_) {
            const qint64 steps = clock_->elapsed() / intervalMs_;
            clock_->restart();
            index_ += static_cast<int>(steps);
            if (index_ >= slides_.size()) {
                index_ = loop_ ? index_ % slides_.size() : slides_.size() - 1;
            }
        }
        if (current_.isNull() || currentIndex_ != index_) {
            QImageReader reader(slides_.at(index_));
            reader.setAutoTransform(true);
            current_ = reader.read();
            currentIndex_ = index_;
        }
        if (current_.isNull()) {
            return placeholder(canvas_, QObject::tr("Could not read exported slide"));
        }
        if (canvas_.isValid() && current_.size() != canvas_) {
            QImage frame(canvas_, QImage::Format_ARGB32_Premultiplied);
            frame.fill(Qt::black);
            QPainter painter(&frame);
            painter.setRenderHint(QPainter::SmoothPixmapTransform);
            const QSize fit = current_.size().scaled(canvas_, Qt::KeepAspectRatio);
            painter.drawImage(QRect(QPoint((canvas_.width() - fit.width()) / 2,
                                      (canvas_.height() - fit.height()) / 2),
                                   fit),
                current_);
            return frame;
        }
        return current_;
    }

    QString detail() const override
    {
        if (!error_.isEmpty()) {
            return error_;
        }
        if (!exportDone_) {
            return QObject::tr("PowerPoint: exporting slides…");
        }
        return QObject::tr("PowerPoint: slide %1 / %2")
            .arg(std::min(index_ + 1, static_cast<int>(slides_.size())))
            .arg(slides_.size());
    }

    bool ready() const override { return !current_.isNull(); }

    void restart() override
    {
        index_ = 0;
        currentIndex_ = -1;
        current_ = QImage();
        clock_->restart();
    }

private:
    void ensureExport()
    {
        if (exportStarted_ || path_.isEmpty() || !QFileInfo::exists(path_)) {
            return;
        }
        exportStarted_ = true;
        if (!temp_.isValid()) {
            error_ = QObject::tr("Could not create a temporary export folder");
            return;
        }
        // The values sit inside PowerShell single quotes, where backslashes
        // are literal; only a single quote needs doubling.
        QString escapedPath = path_;
        escapedPath.replace('\'', "''");
        QString escapedDir = QDir::toNativeSeparators(temp_.path());
        escapedDir.replace('\'', "''");
        const QString script = QString(
            "$ErrorActionPreference='Stop'; $ppt=$null; $pres=$null; "
            "try { $ppt=New-Object -ComObject PowerPoint.Application; "
            "$pres=$ppt.Presentations.Open('%1',$true,$false,$false); "
            "$pres.Export('%2','PNG',1920,1080) } "
            "finally { if($pres){$pres.Close()} if($ppt){$ppt.Quit()} }")
                                   .arg(escapedPath, escapedDir);

        process_ = new QProcess;
        process_->setProgram("powershell");
        process_->setArguments({"-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass",
            "-Command", script});
        process_->setProcessChannelMode(QProcess::SeparateChannels);
        QObject::connect(process_, &QProcess::errorOccurred, process_,
            [this](QProcess::ProcessError processError) {
                if (processError == QProcess::FailedToStart) {
                    exportDone_ = true;
                    error_ = QObject::tr(
                        "PowerPoint export could not start (PowerShell is unavailable)");
                }
            });
        QObject::connect(process_, &QProcess::finished, process_,
            [this](int code, QProcess::ExitStatus status) {
                exportDone_ = true;
                if (code != 0 || status != QProcess::NormalExit) {
                    const QString text
                        = QString::fromUtf8(process_->readAllStandardError()).trimmed();
                    error_ = text.isEmpty() ? QObject::tr("PowerPoint export failed")
                                           : text.split('\n').last().trimmed();
                    return;
                }
                const auto entries = QDir(temp_.path()).entryInfoList(
                    {"*.PNG", "*.png", "*.JPG", "*.jpg"}, QDir::Files, QDir::Name);
                for (const auto& entry : entries) {
                    slides_.append(entry.absoluteFilePath());
                }
                std::sort(slides_.begin(), slides_.end(), [](const QString& left,
                                                             const QString& right) {
                    return naturalSlideKey(QFileInfo(left).fileName())
                        < naturalSlideKey(QFileInfo(right).fileName());
                });
            });
        process_->start();
    }

    QString path_;
    QStringList slides_;
    QTemporaryDir temp_;
    QProcess* process_ = nullptr;
    QSize canvas_;
    int intervalMs_ = 5000;
    bool loop_ = true;
    bool exportStarted_ = false;
    bool exportDone_ = false;
    int index_ = 0;
    int currentIndex_ = -1;
    QImage current_;
    QString error_;
    std::unique_ptr<QElapsedTimer> clock_;
};

class VirtualSetProvider final : public SourceProvider {
public:
    explicit VirtualSetProvider(const core::InputDescriptor& input)
        : input_(input)
        , backgroundPath_(param(input, "background"))
        , scale_(intParam(input, "scale", 72, 10, 200))
        , deviceId_(param(input, "device"))
    {
        if (backgroundPath_.isEmpty()) {
            error_ = QObject::tr("Choose a studio background image");
        }
        const auto devices = QMediaDevices::videoInputs();
        if (devices.isEmpty()) {
            cameraError_ = QObject::tr("No camera detected");
            return;
        }
        QCameraDevice device = devices.front();
        for (const auto& candidate : devices) {
            if (!deviceId_.isEmpty() && QString::fromUtf8(candidate.id()) == deviceId_) {
                device = candidate;
                break;
            }
        }
        sink_ = new QVideoSink;
        camera_ = new QCamera(device);
        session_ = new QMediaCaptureSession;
        session_->setCamera(camera_);
        session_->setVideoSink(sink_);
        QObject::connect(sink_, &QVideoSink::videoFrameChanged, sink_,
            [this](const QVideoFrame& frame) {
                if (frame.isValid()) {
                    const QImage image = frame.toImage();
                    if (!image.isNull()) {
                        latest_ = image;
                    }
                }
            });
        QObject::connect(camera_, &QCamera::errorOccurred, camera_,
            [this](QCamera::Error, const QString& message) { cameraError_ = message; });
        camera_->start();
    }

    ~VirtualSetProvider() override
    {
        if (camera_) {
            camera_->stop();
        }
        delete session_;
        delete camera_;
        delete sink_;
    }

    void setCanvasSize(QSize size) override
    {
        if (size.isValid() && !size.isEmpty()) {
            canvas_ = size;
        }
    }

    QImage frame() override
    {
        if (latest_.isNull()) {
            return placeholder(canvas_, cameraError_.isEmpty()
                    ? QObject::tr("Waiting for camera…")
                    : cameraError_);
        }
        if (background_.isNull() && !backgroundPath_.isEmpty()) {
            QImageReader reader(backgroundPath_);
            reader.setAutoTransform(true);
            background_ = reader.read();
        }
        const QSize target = canvas_.isValid() ? canvas_ : QSize(1920, 1080);
        QImage frame = background_.isNull() ? QImage(target, QImage::Format_RGB32)
                                            : coverImage(background_, target);
        if (frame.isNull()) {
            frame = QImage(target, QImage::Format_RGB32);
        }
        if (background_.isNull()) {
            frame.fill(QColor("#20242c"));
        }

        const ChromaKeySettings key = chromaKeySettings(input_);
        QImage presenter = key.enabled ? applyChromaKey(latest_, key) : latest_;
        const int width = std::max(1, target.width() * scale_ / 100);
        const int height = std::max(1, target.height() * scale_ / 100);
        const QSize fitted = presenter.size().scaled(QSize(width, height),
            Qt::KeepAspectRatio);
        const QRect destination(QPoint((target.width() - fitted.width()) / 2,
                                    target.height() - fitted.height()),
            fitted);
        QPainter painter(&frame);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(destination, presenter);
        return frame;
    }

    QString detail() const override
    {
        if (!cameraError_.isEmpty()) {
            return cameraError_;
        }
        if (!error_.isEmpty()) {
            return error_;
        }
        return QObject::tr("Virtual Set: %1%").arg(scale_);
    }

    bool ready() const override { return !latest_.isNull() && !background_.isNull(); }

    bool update(const core::InputDescriptor& input) override
    {
        input_ = input;
        const QString background = param(input, "background");
        if (background != backgroundPath_) {
            backgroundPath_ = background;
            background_ = QImage();
        }
        scale_ = intParam(input, "scale", 72, 10, 200);
        return true;
    }

private:
    core::InputDescriptor input_;
    QString backgroundPath_;
    int scale_ = 72;
    QString deviceId_;
    QSize canvas_;
    QImage background_;
    QImage latest_;
    QVideoSink* sink_ = nullptr;
    QCamera* camera_ = nullptr;
    QMediaCaptureSession* session_ = nullptr;
    QString error_;
    QString cameraError_;
};

#ifdef Q_OS_WIN
QSet<DWORD> processTree(DWORD root)
{
    QSet<DWORD> result;
    result.insert(root);
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE) {
        return result;
    }
    QHash<DWORD, DWORD> parents;
    PROCESSENTRY32 entry;
    entry.dwSize = sizeof(entry);
    if (Process32First(snapshot, &entry)) {
        do {
            parents.insert(entry.th32ProcessID, entry.th32ParentProcessID);
        } while (Process32Next(snapshot, &entry));
    }
    CloseHandle(snapshot);
    bool changed = true;
    while (changed) {
        changed = false;
        for (auto it = parents.constBegin(); it != parents.constEnd(); ++it) {
            if (!result.contains(it.key()) && result.contains(it.value())) {
                result.insert(it.key());
                changed = true;
            }
        }
    }
    return result;
}

struct WindowSearch {
    QSet<DWORD> pids;
    HWND best = nullptr;
    qint64 bestArea = 0;
};

BOOL CALLBACK findBrowserWindowProc(HWND window, LPARAM lparam)
{
    auto* search = reinterpret_cast<WindowSearch*>(lparam);
    DWORD pid = 0;
    GetWindowThreadProcessId(window, &pid);
    if (!search->pids.contains(pid) || !IsWindowVisible(window)) {
        return TRUE;
    }
    wchar_t className[128] = {};
    GetClassNameW(window, className, 128);
    if (QString::fromWCharArray(className) != QLatin1String("Chrome_WidgetWin_1")) {
        return TRUE;
    }
    RECT rect = {};
    GetWindowRect(window, &rect);
    const qint64 area = static_cast<qint64>(rect.right - rect.left)
        * static_cast<qint64>(rect.bottom - rect.top);
    if (area > search->bestArea) {
        search->bestArea = area;
        search->best = window;
    }
    return TRUE;
}

HWND browserWindowFor(DWORD root)
{
    WindowSearch search;
    search.pids = processTree(root);
    EnumWindows(findBrowserWindowProc, reinterpret_cast<LPARAM>(&search));
    return search.best;
}

QImage captureWindowClient(HWND window)
{
    RECT rect = {};
    if (!GetClientRect(window, &rect)) {
        return QImage();
    }
    const int width = rect.right - rect.left;
    const int height = rect.bottom - rect.top;
    if (width <= 0 || height <= 0) {
        return QImage();
    }
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HDC memory = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(memory, bitmap);
    const BOOL printed = PrintWindow(window, memory, 1 | 2);
    if (!printed) {
        HDC windowDc = GetDC(window);
        BitBlt(memory, 0, 0, width, height, windowDc, 0, 0, SRCCOPY);
        ReleaseDC(window, windowDc);
    }
    QImage image(static_cast<const uchar*>(bits), width, height, width * 4,
        QImage::Format_RGB32);
    QImage result = image.copy();
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    return result;
}
#endif

class BrowserProvider final : public SourceProvider {
public:
    explicit BrowserProvider(const core::InputDescriptor& input)
        : url_(param(input, "url"))
        , width_(intParam(input, "width", 1280, 320, 3840))
        , height_(intParam(input, "height", 720, 240, 2160))
        , findClock_(new QElapsedTimer)
    {
        if (url_.isEmpty()) {
            error_ = QObject::tr("Enter a web address");
            return;
        }
        if (!url_.contains("://")) {
            url_ = QStringLiteral("https://") + url_;
        }
        startBrowser();
        findClock_->start();
    }

    ~BrowserProvider() override
    {
        if (process_) {
            process_->kill();
            process_->waitForFinished(2000);
            delete process_;
        }
    }

    QImage frame() override
    {
        if (!error_.isEmpty()) {
            return placeholder(canvas_, error_);
        }
#ifdef Q_OS_WIN
        if (!window_ && findClock_->elapsed() > 1200 && process_
            && process_->state() != QProcess::NotRunning) {
            window_ = browserWindowFor(static_cast<DWORD>(process_->processId()));
            findClock_->restart();
        }
        if (!window_ || !IsWindow(window_)) {
            window_ = nullptr;
            if (process_ && process_->state() == QProcess::NotRunning) {
                error_ = QObject::tr("Browser window closed");
            }
            return placeholder(canvas_, QObject::tr("Opening browser page…"));
        }
        const QImage captured = captureWindowClient(window_);
        if (!captured.isNull()) {
            latest_ = captured;
        }
        return latest_;
#else
        return placeholder(canvas_, QObject::tr("Browser input requires Windows"));
#endif
    }

    QString detail() const override
    {
        if (!error_.isEmpty()) {
            return error_;
        }
        return QObject::tr("Web Browser: %1").arg(url_);
    }

    bool ready() const override { return !latest_.isNull(); }

    void restart() override
    {
        if (process_) {
            process_->kill();
            process_->waitForFinished(1000);
            delete process_;
            process_ = nullptr;
        }
        window_ = nullptr;
        latest_ = QImage();
        error_.clear();
        startBrowser();
        findClock_->restart();
    }

    void setCanvasSize(QSize size) override
    {
        if (size.isValid() && !size.isEmpty()) {
            canvas_ = size;
        }
    }

private:
    void startBrowser()
    {
        QString browser = QStandardPaths::findExecutable("msedge");
        if (browser.isEmpty()) {
            const QStringList candidates = {
                QStringLiteral("C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"),
                QStringLiteral("C:/Program Files/Microsoft/Edge/Application/msedge.exe"),
            };
            for (const QString& candidate : candidates) {
                if (QFileInfo::exists(candidate)) {
                    browser = candidate;
                    break;
                }
            }
        }
        if (browser.isEmpty()) {
            error_ = QObject::tr("Microsoft Edge was not found");
            return;
        }
        process_ = new QProcess;
        process_->setProgram(browser);
        process_->setArguments({QStringLiteral("--app=%1").arg(url_),
            QStringLiteral("--window-size=%1,%2").arg(width_).arg(height_),
            QStringLiteral("--window-position=80,80"),
            QStringLiteral("--user-data-dir=%1").arg(QDir::toNativeSeparators(
                temp_.filePath("profile"))),
            QStringLiteral("--no-first-run"), QStringLiteral("--no-default-browser-check"),
            QStringLiteral("--autoplay-policy=no-user-gesture-required"),
            QStringLiteral("--disable-background-timer-throttling"),
            QStringLiteral("--disable-renderer-backgrounding"),
            QStringLiteral("--disable-backgrounding-occluded-windows")});
        process_->setProcessChannelMode(QProcess::SeparateChannels);
        process_->start();
    }

    QString url_;
    int width_ = 1280;
    int height_ = 720;
    QTemporaryDir temp_;
    QProcess* process_ = nullptr;
#ifdef Q_OS_WIN
    HWND window_ = nullptr;
#else
    quintptr window_ = 0;
#endif
    QSize canvas_;
    QImage latest_;
    QString error_;
    std::unique_ptr<QElapsedTimer> findClock_;
};

class NdiProvider final : public SourceProvider {
public:
    explicit NdiProvider(const core::InputDescriptor& input)
        : receiver_(std::make_unique<NdiReceiver>())
        , sourceName_(param(input, "source"))
        , name_(QString::fromStdString(input.name))
    {
        open();
    }

    QImage frame() override
    {
        if (!opened_) {
            return placeholder(canvas_, error_);
        }
        const QImage image = receiver_->frame();
        if (!image.isNull()) {
            latest_ = image;
        }
        if (latest_.isNull()) {
            return placeholder(canvas_, error_.isEmpty()
                    ? QObject::tr("NDI: %1 · waiting for video").arg(sourceName_)
                    : error_);
        }
        return latest_;
    }

    QString detail() const override
    {
        if (!opened_) {
            return error_;
        }
        return receiver_->detail();
    }

    bool ready() const override { return !latest_.isNull(); }

    void restart() override { open(); }

    void setCanvasSize(QSize size) override
    {
        if (size.isValid() && !size.isEmpty()) {
            canvas_ = size;
        }
    }

private:
    void open()
    {
        latest_ = QImage();
        QString error;
        opened_ = receiver_->open(sourceName_, &error, name_);
        error_ = opened_ ? QString() : error;
        if (!opened_ && error_.isEmpty()) {
            error_ = QObject::tr("Could not open NDI source");
        }
    }

    std::unique_ptr<NdiReceiver> receiver_;
    QString sourceName_;
    QString name_;
    QSize canvas_;
    QImage latest_;
    QString error_;
    bool opened_ = false;
};

class ReplayProvider final : public SourceProvider {
public:
    explicit ReplayProvider(const core::InputDescriptor& input)
        : durationMs_(intParam(input, "replaySeconds", 10, 1, 30) * 1000)
        , speed_(intParam(input, "replaySpeed", 100, 10, 400))
        , loop_(boolParam(input, "loop", false))
        , clock_(new QElapsedTimer)
    {
        snapshot();
        clock_->start();
    }

    QImage frame() override
    {
        if (frames_.isEmpty()) {
            // The input may be added before the programme replay buffer has
            // any frames. Re-check every frame so playback starts on its own
            // once history exists instead of showing a placeholder forever.
            snapshot();
            if (!frames_.isEmpty()) {
                clock_->restart();
                lastIndex_ = -1;
                current_ = QImage();
            }
        }
        if (frames_.isEmpty()) {
            return placeholder(canvas_, QObject::tr("Instant Replay: no programme history yet"));
        }
        const qint64 now = clock_->elapsed();
        int index = static_cast<int>(now * speed_ / 100 / 100);
        if (index >= frames_.size()) {
            if (loop_) {
                index %= frames_.size();
                if (index == lastIndex_) {
                    return current_;
                }
            } else {
                index = frames_.size() - 1;
            }
        }
        if (index != lastIndex_ || current_.isNull()) {
            current_ = ReplayBuffer::decode(frames_.at(index));
            lastIndex_ = index;
        }
        return current_;
    }

    QString detail() const override
    {
        return QObject::tr("Instant Replay: %1 s · %2% · %3 frames")
            .arg(durationMs_ / 1000)
            .arg(speed_)
            .arg(frames_.size());
    }

    bool ready() const override { return !current_.isNull(); }

    void restart() override
    {
        snapshot();
        clock_->restart();
        lastIndex_ = -1;
        current_ = QImage();
    }

    bool update(const core::InputDescriptor& input) override
    {
        durationMs_ = intParam(input, "replaySeconds", 10, 1, 30) * 1000;
        speed_ = intParam(input, "replaySpeed", 100, 10, 400);
        loop_ = boolParam(input, "loop", false);
        snapshot();
        clock_->restart();
        lastIndex_ = -1;
        return true;
    }

    void setCanvasSize(QSize size) override
    {
        if (size.isValid() && !size.isEmpty()) {
            canvas_ = size;
        }
    }

private:
    void snapshot()
    {
        const QVector<ReplayFrame> all = programReplayBuffer().snapshot();
        frames_.clear();
        if (all.isEmpty()) {
            return;
        }
        const qint64 newest = all.last().timeMs;
        for (const ReplayFrame& frame : all) {
            if (newest - frame.timeMs <= durationMs_) {
                frames_.append(frame);
            }
        }
    }

    int durationMs_ = 10000;
    int speed_ = 100;
    bool loop_ = false;
    QSize canvas_;
    QVector<ReplayFrame> frames_;
    int lastIndex_ = -1;
    QImage current_;
    std::unique_ptr<QElapsedTimer> clock_;
};

} // namespace

bool isLiveProviderKind(core::InputKind kind)
{
    switch (kind) {
    case core::InputKind::Ndi:
    case core::InputKind::Stream:
    case core::InputKind::Dvd:
    case core::InputKind::PowerPoint:
    case core::InputKind::VirtualSet:
    case core::InputKind::Browser:
    case core::InputKind::Replay:
        return true;
    default:
        return false;
    }
}

std::unique_ptr<SourceProvider> createLiveProvider(const core::InputDescriptor& input)
{
    switch (input.kind) {
    case core::InputKind::Ndi:
        return std::make_unique<NdiProvider>(input);
    case core::InputKind::Stream:
        return std::make_unique<FfmpegVideoProvider>(input, false);
    case core::InputKind::Dvd:
        return std::make_unique<FfmpegVideoProvider>(input, true);
    case core::InputKind::PowerPoint:
        return std::make_unique<PowerPointProvider>(input);
    case core::InputKind::VirtualSet:
        return std::make_unique<VirtualSetProvider>(input);
    case core::InputKind::Browser:
        return std::make_unique<BrowserProvider>(input);
    case core::InputKind::Replay:
        return std::make_unique<ReplayProvider>(input);
    default:
        return nullptr;
    }
}

} // namespace mixvera::ui
