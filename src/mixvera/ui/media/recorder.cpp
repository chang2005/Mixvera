#include "mixvera/ui/media/recorder.hpp"

#include "mixvera/ui/media/encoder_probe.hpp"
#include "mixvera/ui/media/stream_output.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QStandardPaths>

#include <algorithm>

namespace mixvera::ui {

QString findFfmpeg()
{
    static const QString resolved = [] {
        const QString override = qEnvironmentVariable("MIXVERA_FFMPEG");
        if (!override.isEmpty() && QFileInfo(override).isExecutable()) {
            return override;
        }
        const QString appDir = QCoreApplication::applicationDirPath();
        const QStringList local = {
            appDir + "/ffmpeg.exe",
            appDir + "/ffmpeg/bin/ffmpeg.exe",
            appDir + "/bin/ffmpeg.exe",
        };
        for (const QString& candidate : local) {
            if (QFileInfo(candidate).isExecutable()) {
                return candidate;
            }
        }
        return QStandardPaths::findExecutable("ffmpeg");
    }();
    return resolved;
}

namespace {

/// Second input carrying the programme audio mix. stdin is already the raw
/// video pipe, so the mix arrives over a loopback TCP connection instead.
QStringList audioInputArguments(const RecordingOptions& options)
{
    if (options.audioPort == 0) {
        return {"-an"};
    }
    const int bitrate = std::clamp(options.audioBitrateKbps, 32, 512);
    return {
        "-f", "s16le",
        "-ar", "48000",
        "-ac", "2",
        "-i", QString("tcp://127.0.0.1:%1").arg(options.audioPort),
        "-c:a", options.audioCodec,
        "-b:a", QString("%1k").arg(bitrate),
    };
}

} // namespace

Recorder::Recorder(QObject* parent)
    : QObject(parent)
{
}

Recorder::~Recorder()
{
    stopRecording();
    stopStreaming();
}

QString Recorder::ffmpegPath()
{
    return findFfmpeg();
}

bool Recorder::available()
{
    return !ffmpegPath().isEmpty();
}

bool Recorder::launch(QProcess*& process, const QStringList& arguments, const QString& label,
    QString* error)
{
    const QString ffmpeg = ffmpegPath();
    if (ffmpeg.isEmpty()) {
        lastError_ = tr(
            "ffmpeg was not found. Put ffmpeg.exe beside Mixvera.exe, in "
            "ffmpeg\\bin, or set MIXVERA_FFMPEG.");
        if (error) {
            *error = lastError_;
        }
        return false;
    }

    process = new QProcess(this);
    process->setProgram(ffmpeg);
    process->setArguments(arguments);
    process->setProcessChannelMode(QProcess::SeparateChannels);
    process->start();
    if (!process->waitForStarted(4000)) {
        lastError_ = tr("%1: ffmpeg did not start").arg(label);
        if (error) {
            *error = lastError_;
        }
        delete process;
        process = nullptr;
        return false;
    }
    return true;
}

bool Recorder::startRecording(const QString& path, QSize size, int fps, QString* error)
{
    return startRecording(path, size, fps, RecordingOptions{}, error);
}

bool Recorder::startRecording(const QString& path, QSize size, int fps,
    const RecordingOptions& options, QString* error)
{
    if (recording()) {
        return true;
    }
    if (path.isEmpty()) {
        lastError_ = tr("No recording path configured");
        if (error) {
            *error = lastError_;
        }
        return false;
    }

    const QFileInfo info(path);
    if (!info.absoluteDir().exists()) {
        QDir().mkpath(info.absolutePath());
    }

    size_ = size;
    fps_ = std::clamp(fps, 1, 120);

    // Recording is a file, never a live feed, so it keeps the safest encoder
    // the machine can actually run. A hardware encoder that dies mid-recording
    // would leave a truncated file behind.
    const int bitrate = std::clamp(options.bitrateKbps, 500, 100000);
    const QString encoder = EncoderProbe::instance()->candidates("h264").value(0,
        QStringLiteral("libx264"));
    QStringList arguments = {
        "-hide_banner",
        "-loglevel", "error",
        "-f", "rawvideo",
        "-pix_fmt", "bgra",
        "-s", QString("%1x%2").arg(size_.width()).arg(size_.height()),
        "-r", QString::number(fps_),
        "-i", "pipe:0",
    };
    arguments << audioInputArguments(options);
    arguments << videoEncoderArguments(encoder, bitrate, fps_);
    if (options.container.compare("mkv", Qt::CaseInsensitive) == 0) {
        arguments << "-f" << "matroska";
    } else {
        arguments << "-movflags"
                  << (options.fragmented ? "+frag_keyframe+empty_moov+default_base_moof"
                                         : "+faststart");
    }
    arguments << "-y" << path;

    if (!launch(recordProcess_, arguments, tr("Recording"), error)) {
        return false;
    }
    recordingPath_ = path;
    recordClock_.restart();
    return true;
}

void Recorder::stopRecording()
{
    if (!recordingPath_.isEmpty()) {
        recordingPath_.clear();
    }
    shutdown(recordProcess_);
}

void Recorder::setStreamTargets(const std::vector<mixvera::core::ProjectStreamTarget>& targets)
{
    if (streaming()) {
        return;
    }
    streams_.clear();
    for (int i = 0; i < static_cast<int>(targets.size()); ++i) {
        auto output = std::make_unique<StreamOutput>(i, this);
        output->configure(targets[static_cast<size_t>(i)]);
        connect(output.get(), &StreamOutput::message, this, &Recorder::streamMessage);
        connect(output.get(), &StreamOutput::changed, this, &Recorder::streamHealthChanged);
        streams_.push_back(std::move(output));
    }
}

std::vector<mixvera::core::ProjectStreamTarget> Recorder::streamTargets() const
{
    std::vector<mixvera::core::ProjectStreamTarget> targets;
    targets.reserve(streams_.size());
    for (const auto& output : streams_) {
        targets.push_back(output->target());
    }
    return targets;
}

bool Recorder::startStreaming(QSize size, int fps, const AudioFeedResolver& resolveAudio,
    QString* error)
{
    if (streaming()) {
        return true;
    }
    if (streams_.empty()) {
        lastError_ = tr("No stream target is configured");
        if (error) {
            *error = lastError_;
        }
        return false;
    }

    size_ = size;
    fps_ = std::clamp(fps, 1, 120);

    EncoderProbe::instance()->start();

    QStringList failures;
    int started = 0;
    for (const auto& output : streams_) {
        const quint16 port = resolveAudio ? resolveAudio(output->target().audioBus) : 0;
        QString targetError;
        if (output->start(size_, fps_, port, &targetError)) {
            ++started;
        } else {
            failures.append(tr("%1: %2").arg(output->name(), targetError));
        }
    }

    if (started == 0) {
        lastError_ = failures.join(QLatin1Char('\n'));
        if (error) {
            *error = lastError_;
        }
        stopStreaming();
        return false;
    }

    if (!failures.isEmpty()) {
        // Some targets are live; the rest are named so the operator can fix
        // them without losing the working ones.
        emit streamMessage(failures.join(QLatin1Char('\n')));
    }

    streamClock_.restart();
    emit streamHealthChanged();
    return true;
}

void Recorder::stopStreaming()
{
    for (const auto& output : streams_) {
        output->stop();
    }
    streamClock_.invalidate();
    emit streamHealthChanged();
}

bool Recorder::streaming() const
{
    for (const auto& output : streams_) {
        if (output->running()) {
            return true;
        }
    }
    return false;
}

StreamHealth Recorder::streamHealth(int index) const
{
    if (index < 0 || index >= static_cast<int>(streams_.size())) {
        return StreamHealth{};
    }
    return streams_[static_cast<size_t>(index)]->health();
}

QStringList Recorder::streamStatus() const
{
    QStringList lines;
    for (const auto& output : streams_) {
        const StreamHealth health = output->health();
        QString line = output->name();
        if (!health.running) {
            line += QStringLiteral(": ") + (health.error.isEmpty() ? tr("stopped") : health.error);
        } else {
            line += QStringLiteral(": %1 %2 fps %3 kbps")
                        .arg(health.encoder.isEmpty() ? tr("starting") : health.encoder,
                            QString::number(health.writtenFps, 'f', 1),
                            QString::number(health.bitrateKbps));
            if (health.droppedFrames > 0) {
                line += QStringLiteral(", %1 dropped").arg(health.droppedFrames);
            }
            if (health.reconnects > 0) {
                line += QStringLiteral(", %1 reconnects").arg(health.reconnects);
            }
        }
        lines.append(line);
    }
    return lines;
}

void Recorder::writeFrame(QProcess* process, const QImage& canvas)
{
    if (!process || process->state() != QProcess::Running) {
        return;
    }

    QImage frame = canvas;
    if (frame.size() != size_) {
        frame = frame.scaled(size_, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (frame.format() != QImage::Format_ARGB32) {
        frame = frame.convertToFormat(QImage::Format_ARGB32);
    }

    const int lineBytes = size_.width() * 4;
    if (frame.bytesPerLine() == lineBytes) {
        process->write(reinterpret_cast<const char*>(frame.constBits()), lineBytes * size_.height());
        return;
    }

    QByteArray buffer;
    buffer.reserve(lineBytes * size_.height());
    for (int row = 0; row < size_.height(); ++row) {
        buffer.append(reinterpret_cast<const char*>(frame.constScanLine(row)), lineBytes);
    }
    process->write(buffer);
}

void Recorder::submit(const QImage& canvas)
{
    if (canvas.isNull()) {
        return;
    }
    writeFrame(recordProcess_, canvas);

    if (streams_.empty()) {
        return;
    }

    // Every target may run at a different size, so each one gets its own
    // converted buffer. Only targets that are actually running pay for it.
    QHash<QSize, QByteArray> converted;
    for (const auto& output : streams_) {
        if (!output->running()) {
            continue;
        }
        const QSize target = output->size();
        if (!converted.contains(target)) {
            QImage frame = canvas;
            if (frame.size() != target) {
                frame = frame.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
            }
            if (frame.format() != QImage::Format_ARGB32) {
                frame = frame.convertToFormat(QImage::Format_ARGB32);
            }
            const int lineBytes = target.width() * 4;
            QByteArray buffer;
            buffer.reserve(lineBytes * target.height());
            if (frame.bytesPerLine() == lineBytes) {
                buffer.append(reinterpret_cast<const char*>(frame.constBits()),
                    lineBytes * target.height());
            } else {
                for (int row = 0; row < target.height(); ++row) {
                    buffer.append(reinterpret_cast<const char*>(frame.constScanLine(row)),
                        lineBytes);
                }
            }
            converted.insert(target, buffer);
        }
        output->submit(converted.value(target));
    }
}

void Recorder::shutdown(QProcess*& process)
{
    if (!process) {
        return;
    }
    if (process->state() == QProcess::Running) {
        process->closeWriteChannel();
        if (!process->waitForFinished(4000)) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
    const QString errors = QString::fromUtf8(process->readAllStandardError()).trimmed();
    if (!errors.isEmpty()) {
        lastError_ = errors;
    }
    delete process;
    process = nullptr;
}

qint64 Recorder::recordingMillis() const
{
    return recordingPath_.isEmpty() ? 0 : recordClock_.elapsed();
}

qint64 Recorder::streamingMillis() const
{
    return streaming() && streamClock_.isValid() ? streamClock_.elapsed() : 0;
}

} // namespace mixvera::ui
