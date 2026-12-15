#include "mixvera/ui/media/stinger_transition.hpp"

#include "mixvera/ui/media/recorder.hpp"

#include <QProcess>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

namespace mixvera::ui {

namespace {

/// Distance in frames a requested position may be from a decoded frame before
/// the player keeps the last frame instead of jumping ahead.
constexpr qint64 kMaxFrameLag = 3;

} // namespace

QImage keyStingerOnBlack(const QImage& source, int threshold)
{
    if (source.isNull()) {
        return source;
    }
    QImage result = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int limit = std::clamp(threshold, 0, 255);
    // A soft ramp just above the threshold keeps antialiased edges from
    // turning into a hard, jagged cut-out.
    const int ramp = std::max(1, limit / 2);
    for (int y = 0; y < result.height(); ++y) {
        auto* line = reinterpret_cast<QRgb*>(result.scanLine(y));
        for (int x = 0; x < result.width(); ++x) {
            const QRgb pixel = line[x];
            const int alpha = qAlpha(pixel);
            if (alpha == 0) {
                continue;
            }
            // Pre-multiplied colour: undo it before measuring luminance.
            const int red = (qRed(pixel) * 255 + alpha / 2) / alpha;
            const int green = (qGreen(pixel) * 255 + alpha / 2) / alpha;
            const int blue = (qBlue(pixel) * 255 + alpha / 2) / alpha;
            const int luma = (red * 299 + green * 587 + blue * 114) / 1000;
            int newAlpha = alpha;
            if (luma <= limit) {
                newAlpha = 0;
            } else if (luma <= limit + ramp) {
                const int t = (luma - limit) * 255 / ramp;
                newAlpha = alpha * std::clamp(t, 0, 255) / 255;
            }
            if (newAlpha != alpha) {
                line[x] = qRgba(qRed(pixel) * newAlpha / std::max(1, alpha),
                    qGreen(pixel) * newAlpha / std::max(1, alpha),
                    qBlue(pixel) * newAlpha / std::max(1, alpha), newAlpha);
            }
        }
    }
    return result;
}

bool stingerCutReached(qint64 elapsedMs, int cutPointMs, int durationMs)
{
    const int length = std::max(1, durationMs);
    const int cut = cutPointMs > 0 ? std::min(cutPointMs, length) : length / 2;
    return elapsedMs >= cut;
}

int probeStingerDurationMs(const QString& path)
{
    const QString ffmpeg = findFfmpeg();
    if (ffmpeg.isEmpty() || path.isEmpty()) {
        return 0;
    }
    QProcess process;
    process.setProgram(ffmpeg);
    process.setArguments({"-hide_banner", "-nostdin", "-i", path});
    process.setProcessChannelMode(QProcess::SeparateChannels);
    process.start();
    if (!process.waitForStarted(2000)) {
        return 0;
    }
    // ffmpeg prints the stream table on stderr and then waits for stdin, which
    // -nostdin closes; it exits with an error and that is expected here.
    process.waitForFinished(3000);
    const QString output = QString::fromLocal8Bit(process.readAllStandardError());
    // Prefer the container duration, fall back to the video stream's own.
    static const QRegularExpression container(
        QStringLiteral("Duration:\\s*(\\d+):(\\d+):(\\d+(?:\\.\\d+)?)"));
    auto match = container.match(output);
    if (match.hasMatch()) {
        const qint64 hours = match.captured(1).toLongLong();
        const qint64 minutes = match.captured(2).toLongLong();
        const double seconds = match.captured(3).toDouble();
        return static_cast<int>((hours * 3600 + minutes * 60) * 1000 + seconds * 1000.0);
    }
    return 0;
}

StingerPlayer::StingerPlayer(QObject* parent)
    : QObject(parent)
{
}

StingerPlayer::~StingerPlayer()
{
    close();
}

bool StingerPlayer::open(const QString& path, QSize size, int fps, QString* error)
{
    close();
    if (path.isEmpty()) {
        if (error) {
            *error = tr("No stinger clip is selected.");
        }
        return false;
    }
    if (!size.isValid() || size.isEmpty()) {
        if (error) {
            *error = tr("The canvas size is not valid yet.");
        }
        return false;
    }
    path_ = path;
    size_ = size;
    fps_ = std::max(1, fps);
    startDecoder();
    if (audioMode_ == core::StingerAudioMode::Clip && audioSink_) {
        startAudio();
    }
    return true;
}

void StingerPlayer::close()
{
    for (QProcess** slot : {&process_, &audioProcess_}) {
        QProcess* process = *slot;
        if (!process) {
            continue;
        }
        if (process->state() != QProcess::NotRunning) {
            process->kill();
            process->waitForFinished(500);
        }
        delete process;
        *slot = nullptr;
    }
    path_.clear();
    pending_.clear();
    frames_.clear();
    firstIndex_ = 0;
    framesDecoded_ = 0;
    hasAlpha_ = false;
    alphaChecked_ = false;
    finished_ = false;
    warnedNoAlpha_ = false;
}

void StingerPlayer::setAudioSink(std::function<void(const QByteArray&)> sink)
{
    audioSink_ = std::move(sink);
}

void StingerPlayer::restart()
{
    frames_.clear();
    firstIndex_ = 0;
    framesDecoded_ = 0;
    finished_ = false;
    pending_.clear();
    if (path_.isEmpty()) {
        return;
    }
    startDecoder();
    if (audioMode_ == core::StingerAudioMode::Clip && audioSink_) {
        startAudio();
    }
}

void StingerPlayer::startDecoder()
{
    if (process_) {
        if (process_->state() != QProcess::NotRunning) {
            process_->kill();
            process_->waitForFinished(500);
        }
        delete process_;
        process_ = nullptr;
    }
    const QString ffmpeg = findFfmpeg();
    if (ffmpeg.isEmpty()) {
        emit message(tr("ffmpeg was not found, so the stinger clip cannot be decoded."));
        return;
    }

    QStringList arguments = {"-hide_banner", "-loglevel", "error", "-nostdin"};
    // -re paces the decode to real time, so frame N reaches the UI N/fps
    // seconds after restart and the transition clock never has to wait.
    arguments << "-re" << "-i" << path_;
    arguments << "-an" << "-sn";
    arguments << "-vf"
              << QString("scale=%1:%2:force_original_aspect_ratio=decrease,"
                         "pad=%1:%2:(ow-iw)/2:(oh-ih)/2:color=black@0,fps=%3")
                     .arg(size_.width())
                     .arg(size_.height())
                     .arg(fps_);
    // RGBA keeps the clip's alpha channel, which the other providers drop.
    arguments << "-f" << "rawvideo" << "-pix_fmt" << "rgba" << "pipe:1";

    process_ = new QProcess(this);
    process_->setProgram(ffmpeg);
    process_->setArguments(arguments);
    process_->setProcessChannelMode(QProcess::SeparateChannels);
    connect(process_, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        finished_ = true;
    });
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        finished_ = true;
    });
    connect(process_, &QProcess::readyReadStandardOutput, this, &StingerPlayer::drain);
    process_->start();
    pending_.clear();
}

void StingerPlayer::startAudio()
{
    if (audioProcess_) {
        if (audioProcess_->state() != QProcess::NotRunning) {
            audioProcess_->kill();
            audioProcess_->waitForFinished(500);
        }
        delete audioProcess_;
        audioProcess_ = nullptr;
    }
    const QString ffmpeg = findFfmpeg();
    if (ffmpeg.isEmpty()) {
        return;
    }
    QStringList arguments = {"-hide_banner", "-loglevel", "error", "-nostdin", "-re", "-i", path_};
    // The clip's audio joins the mixer at the programme rate, so no resampling
    // happens downstream.
    arguments << "-vn" << "-sn" << "-ac" << "2" << "-ar" << "48000";
    arguments << "-f" << "s16le" << "pipe:1";

    audioProcess_ = new QProcess(this);
    audioProcess_->setProgram(ffmpeg);
    audioProcess_->setArguments(arguments);
    audioProcess_->setProcessChannelMode(QProcess::SeparateChannels);
    connect(audioProcess_, &QProcess::readyReadStandardOutput, this, &StingerPlayer::drainAudio);
    audioProcess_->start();
}

void StingerPlayer::drain()
{
    if (!process_) {
        return;
    }
    pending_.append(process_->readAllStandardOutput());
    const qint64 frameBytes = static_cast<qint64>(size_.width()) * size_.height() * 4;
    if (frameBytes <= 0) {
        return;
    }
    while (pending_.size() >= frameBytes) {
        pushFrame(pending_.left(frameBytes), 0);
        pending_.remove(0, frameBytes);
    }
    // A stalled consumer must not grow the buffer without bound.
    const qint64 cap = frameBytes * (kMaxFrameLag * 4 + 4);
    if (pending_.size() > cap) {
        pending_.remove(0, pending_.size() - cap);
    }
}

void StingerPlayer::drainAudio()
{
    if (!audioProcess_ || !audioSink_) {
        return;
    }
    const QByteArray pcm = audioProcess_->readAllStandardOutput();
    if (!pcm.isEmpty()) {
        audioSink_(pcm);
    }
}

void StingerPlayer::feed(const QByteArray& rgba)
{
    const qint64 frameBytes = static_cast<qint64>(size_.width()) * size_.height() * 4;
    if (frameBytes <= 0) {
        return;
    }
    pending_.append(rgba);
    while (pending_.size() >= frameBytes) {
        pushFrame(pending_.left(frameBytes), 0);
        pending_.remove(0, frameBytes);
    }
}

void StingerPlayer::pushFrame(const QByteArray& rgba, qint64)
{
    QImage frame(reinterpret_cast<const uchar*>(rgba.constData()), size_.width(),
        size_.height(), size_.width() * 4, QImage::Format_RGBA8888);
    QImage copy = frame.copy();
    if (!alphaChecked_) {
        alphaChecked_ = true;
        // Sample the first frame for real transparency; a clip without alpha
        // is keyed on black so the programme still shows through.
        for (int y = 0; y < copy.height() && !hasAlpha_; y += 4) {
            const auto* line = reinterpret_cast<const QRgb*>(copy.constScanLine(y));
            for (int x = 0; x < copy.width(); ++x) {
                if (qAlpha(line[x]) < 250) {
                    hasAlpha_ = true;
                    break;
                }
            }
        }
        if (!hasAlpha_ && !warnedNoAlpha_) {
            warnedNoAlpha_ = true;
            emit message(tr("The stinger clip has no alpha channel; its black background "
                            "is keyed out instead."));
        }
    }
    if (!hasAlpha_) {
        copy = keyStingerOnBlack(copy);
    }
    frames_.push_back(copy.convertToFormat(QImage::Format_ARGB32_Premultiplied));
    ++framesDecoded_;
    // Keep a short window so a slow UI tick replays recent frames instead of
    // falling behind the clip.
    while (frames_.size() > static_cast<std::size_t>(kMaxFrameLag * 2 + 2)) {
        frames_.pop_front();
        ++firstIndex_;
    }
}

QImage StingerPlayer::frameForElapsed(qint64 elapsedMs)
{
    if (path_.isEmpty()) {
        return {};
    }
    drain();
    if (frames_.empty()) {
        return {};
    }
    const qint64 wanted = std::max<qint64>(0, elapsedMs) * fps_ / 1000;
    if (wanted < firstIndex_) {
        return frames_.front();
    }
    const qint64 offset = wanted - firstIndex_;
    if (offset >= static_cast<qint64>(frames_.size())) {
        return frames_.back();
    }
    return frames_[static_cast<std::size_t>(offset)];
}

} // namespace mixvera::ui
