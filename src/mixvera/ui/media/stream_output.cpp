#include "mixvera/ui/media/stream_output.hpp"

#include "mixvera/ui/media/encoder_probe.hpp"
#include "mixvera/ui/media/recorder.hpp"

#include <QElapsedTimer>
#include <QFileInfo>
#include <QMetaObject>
#include <QProcess>
#include <QThread>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

namespace mixvera::ui {

StreamProtocol streamProtocol(const QString& url)
{
    const QString scheme = QUrl(url).scheme().toLower();
    if (scheme == QLatin1String("rtmp") || scheme == QLatin1String("rtmps")) {
        return StreamProtocol::Rtmp;
    }
    if (scheme == QLatin1String("srt")) {
        return StreamProtocol::Srt;
    }
    if (scheme == QLatin1String("udp")) {
        return StreamProtocol::Udp;
    }
    if (scheme == QLatin1String("rtp")) {
        return StreamProtocol::Rtp;
    }
    if (scheme == QLatin1String("rtsp")) {
        return StreamProtocol::Rtsp;
    }
    return StreamProtocol::Other;
}

QString streamProtocolName(StreamProtocol protocol)
{
    switch (protocol) {
    case StreamProtocol::Rtmp:
        return QStringLiteral("RTMP");
    case StreamProtocol::Srt:
        return QStringLiteral("SRT");
    case StreamProtocol::Udp:
        return QStringLiteral("UDP");
    case StreamProtocol::Rtp:
        return QStringLiteral("RTP");
    case StreamProtocol::Rtsp:
        return QStringLiteral("RTSP");
    case StreamProtocol::Other:
        break;
    }
    return QStringLiteral("Unknown");
}

bool streamSupportsCodec(StreamProtocol protocol, const QString& codec, bool enhancedRtmp)
{
    const bool hevc = codec.compare(QLatin1String("hevc"), Qt::CaseInsensitive) == 0
        || codec.compare(QLatin1String("h265"), Qt::CaseInsensitive) == 0;
    if (!hevc) {
        // H.264 is accepted everywhere except plain UDP/RTP unicast, which
        // still works fine; keep it permissive.
        return true;
    }
    switch (protocol) {
    case StreamProtocol::Srt:
    case StreamProtocol::Udp:
    case StreamProtocol::Rtp:
        return true;
    case StreamProtocol::Rtmp:
        return enhancedRtmp;
    case StreamProtocol::Rtsp:
    case StreamProtocol::Other:
        return false;
    }
    return false;
}

QStringList streamFormatArguments(StreamProtocol protocol)
{
    switch (protocol) {
    case StreamProtocol::Rtmp:
        return {"-f", "flv"};
    case StreamProtocol::Srt:
    case StreamProtocol::Udp:
    case StreamProtocol::Rtp:
        return {"-f", "mpegts"};
    case StreamProtocol::Rtsp:
        return {"-f", "rtsp", "-rtsp_transport", "tcp"};
    case StreamProtocol::Other:
        break;
    }
    return {"-f", "flv"};
}

QString composeStreamUrl(QString url, const QString& key)
{
    if (key.isEmpty() || url.endsWith(key)) {
        return url;
    }
    const QString scheme = QUrl(url).scheme().toLower();
    if (scheme == "srt" || scheme == "rist") {
        if (!url.contains(QLatin1String("streamid="))) {
            url += url.contains('?') ? '&' : '?';
            url += QStringLiteral("streamid=") + QString::fromUtf8(QUrl::toPercentEncoding(key));
        }
        return url;
    }
    if (scheme == "udp" || scheme == "rtp") {
        return url;
    }
    if (!url.endsWith('/')) {
        url += '/';
    }
    url += key;
    return url;
}

FrameQueue::FrameQueue(int capacity)
    : capacity_(std::max(1, capacity))
{
}

bool FrameQueue::push(const QByteArray& frame)
{
    bool kept = true;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        while (static_cast<int>(frames_.size()) >= capacity_) {
            frames_.pop_front();
            ++dropped_;
            kept = false;
        }
        frames_.push_back(frame);
    }
    return kept;
}

QByteArray FrameQueue::pop(int timeoutMs)
{
    std::unique_lock<std::mutex> lock(mutex_);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (frames_.empty()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            return {};
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    QByteArray frame = frames_.front();
    frames_.pop_front();
    return frame;
}

void FrameQueue::clear()
{
    std::lock_guard<std::mutex> lock(mutex_);
    frames_.clear();
}

int FrameQueue::size() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return static_cast<int>(frames_.size());
}

qint64 FrameQueue::dropped() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    return dropped_;
}

void FrameQueue::setCapacity(int capacity)
{
    std::lock_guard<std::mutex> lock(mutex_);
    capacity_ = std::max(1, capacity);
    while (static_cast<int>(frames_.size()) > capacity_) {
        frames_.pop_front();
        ++dropped_;
    }
}

StreamWorker::StreamWorker(int index, QObject* parent)
    : QObject(parent)
    , index_(index)
{
    clock_ = new QElapsedTimer;
    retryTimer_ = new QTimer(this);
    retryTimer_->setSingleShot(true);
    connect(retryTimer_, &QTimer::timeout, this, [this] {
        if (!stopping_ && process_ == nullptr) {
            launch(encoders_.value(std::min<int>(encoderIndex_, int(encoders_.size()) - 1)));
        }
    });
}

StreamWorker::~StreamWorker()
{
    delete clock_;
}

void StreamWorker::enqueue(const QByteArray& frame)
{
    queue_.push(frame);
}

void StreamWorker::open(const mixvera::core::ProjectStreamTarget& target, const QString& url,
    QSize size, int fps, quint16 audioPort, const QStringList& encoders)
{
    teardown();
    stopping_ = false;
    target_ = target;
    url_ = url;
    size_ = size;
    fps_ = std::clamp(fps, 1, 120);
    audioPort_ = audioPort;
    encoders_ = encoders;
    encoderIndex_ = 0;
    reconnects_ = 0;
    bytesWritten_ = 0;
    queue_.clear();
    clock_->restart();
    lastClockMs_ = 0;
    lastFrames_ = 0;
    lastFps_ = 0.0;
    framesSinceSample_ = 0;

    if (encoders_.isEmpty()) {
        emit failed(tr("No encoder is available for %1").arg(encoderDisplayName(target_.codec.c_str())));
        return;
    }
    launch(encoders_.front());
}

bool StreamWorker::launch(const QString& encoder)
{
    if (stopping_ || url_.isEmpty()) {
        return false;
    }
    const QString ffmpeg = findFfmpeg();
    if (ffmpeg.isEmpty()) {
        emit failed(tr("ffmpeg was not found."));
        return false;
    }

    QStringList arguments = {
        "-hide_banner",
        "-loglevel", "error",
        "-f", "rawvideo",
        "-pix_fmt", "bgra",
        "-s", QString("%1x%2").arg(size_.width()).arg(size_.height()),
        "-r", QString::number(fps_),
        "-i", "pipe:0",
    };
    if (audioPort_ != 0) {
        arguments << "-f" << "s16le"
                  << "-ar" << "48000"
                  << "-ac" << "2"
                  << "-i" << QString("tcp://127.0.0.1:%1").arg(audioPort_)
                  << "-c:a" << "aac"
                  << "-b:a" << QString("%1k").arg(std::clamp(target_.bitrateKbps / 32, 64, 320));
    } else {
        arguments << "-an";
    }
    arguments << videoEncoderArguments(encoder, target_.bitrateKbps, fps_);
    arguments << streamFormatArguments(streamProtocol(url_));
    arguments << url_;

    process_ = new QProcess(this);
    process_->setProgram(ffmpeg);
    process_->setArguments(arguments);
    process_->setProcessChannelMode(QProcess::SeparateChannels);
    connect(process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (stopping_ || error == QProcess::FailedToStart) {
            emit failed(tr("ffmpeg could not start for %1").arg(url_));
        }
    });
    connect(process_, &QProcess::finished, this,
        [this, encoder](int exitCode, QProcess::ExitStatus status) {
            if (stopping_) {
                return;
            }
            const QString errors = QString::fromUtf8(process_->readAllStandardError()).trimmed();
            process_->deleteLater();
            process_ = nullptr;
            if (exitCode == 0 && status == QProcess::NormalExit) {
                return;
            }
            // A hardware encoder that is listed but cannot initialise fails
            // here, on the first frames. Drop to the next candidate instead of
            // giving up on the target.
            if (encoderIndex_ + 1 < encoders_.size()) {
                const QString next = encoders_.at(++encoderIndex_);
                emit message(tr("%1 unavailable, falling back to %2")
                        .arg(encoderDisplayName(encoder), encoderDisplayName(next)));
                emit opened(next, true);
                launch(next);
                return;
            }
            emit failed(errors.isEmpty() ? tr("ffmpeg exited with code %1").arg(exitCode)
                                         : errors);
            scheduleRetry();
        });
    connect(process_, &QProcess::started, this, [this, encoder] {
        emit opened(encoder, encoderIndex_ > 0);
    });

    process_->start();
    return true;
}

void StreamWorker::scheduleRetry()
{
    if (stopping_) {
        return;
    }
    // 1, 2, 4, 8, then 15 s, the ceiling the roadmap asked for.
    static const int delays[] = {1000, 2000, 4000, 8000, 15000};
    const int delay = delays[std::min(reconnects_, 4)];
    ++reconnects_;
    emit health(lastFps_, bytesWritten_, queue_.dropped(), reconnects_, false);
    emit message(tr("Reconnecting in %1 s").arg(delay / 1000));
    retryTimer_->start(delay);
}

void StreamWorker::close()
{
    stopping_ = true;
    retryTimer_->stop();
    teardown();
    queue_.clear();
}

void StreamWorker::teardown()
{
    if (!process_) {
        return;
    }
    QProcess* process = process_;
    process_ = nullptr;
    if (process->state() == QProcess::Running) {
        process->closeWriteChannel();
        if (!process->waitForFinished(4000)) {
            process->kill();
            process->waitForFinished(1000);
        }
    }
    process->deleteLater();
}

void StreamWorker::drain()
{
    if (draining_) {
        return;
    }
    draining_ = true;
    while (!stopping_ && process_ && process_->state() == QProcess::Running) {
        const QByteArray frame = queue_.pop(20);
        if (frame.isEmpty()) {
            break;
        }
        const qint64 written = process_->write(frame);
        if (written > 0) {
            bytesWritten_ += written;
            ++framesSinceSample_;
        }
        if (process_->bytesToWrite() > 0) {
            process_->waitForBytesWritten(20);
        }
        if (clock_->elapsed() - lastClockMs_ >= 1000) {
            const double seconds = (clock_->elapsed() - lastClockMs_) / 1000.0;
            lastFps_ = framesSinceSample_ / seconds;
            framesSinceSample_ = 0;
            lastClockMs_ = clock_->elapsed();
            emit health(lastFps_, bytesWritten_, queue_.dropped(), reconnects_,
                process_ && process_->state() == QProcess::Running);
        }
    }
    draining_ = false;
}

StreamOutput::StreamOutput(int index, QObject* parent)
    : QObject(parent)
    , index_(index)
{
}

StreamOutput::~StreamOutput()
{
    stop();
}

QString StreamOutput::name() const
{
    if (!target_.name.empty()) {
        return QString::fromStdString(target_.name);
    }
    const QString url = QString::fromStdString(target_.url);
    return url.isEmpty() ? tr("Stream %1").arg(index_ + 1) : url;
}

void StreamOutput::configure(const mixvera::core::ProjectStreamTarget& target)
{
    target_ = target;
}

QSize StreamOutput::outputSize(QSize canvasSize) const
{
    if (target_.scaleHeight <= 0 || canvasSize.height() <= 0) {
        return canvasSize;
    }
    const int height = target_.scaleHeight;
    const double aspect = static_cast<double>(canvasSize.width()) / canvasSize.height();
    int width = std::max(2, static_cast<int>(std::lround(height * aspect)));
    // Keep both sides even so yuv420p never has to pad.
    width -= width % 2;
    return QSize(width, height);
}

bool StreamOutput::start(QSize canvasSize, int canvasFps, quint16 audioPort, QString* error)
{
    const QString url = composeStreamUrl(QString::fromStdString(target_.url),
        QString::fromStdString(target_.key));
    if (url.isEmpty()) {
        if (error) {
            *error = tr("Stream %1 has no URL").arg(index_ + 1);
        }
        return false;
    }
    const StreamProtocol protocol = streamProtocol(url);
    if (!streamSupportsCodec(protocol, QString::fromStdString(target_.codec), target_.enhancedRtmp)) {
        if (error) {
            *error = tr("%1 does not carry %2; use SRT, UDP or RTP")
                         .arg(url.section(QLatin1Char(':'), 0, 0),
                             QString::fromStdString(target_.codec).toUpper());
        }
        return false;
    }

    size_ = outputSize(canvasSize);
    const int fps = target_.fps > 0 ? target_.fps : canvasFps;

    if (!thread_) {
        thread_ = new QThread(this);
        worker_ = new StreamWorker(index_);
        worker_->moveToThread(thread_);
        connect(thread_, &QThread::finished, worker_, &QObject::deleteLater);
        connect(worker_, &StreamWorker::opened, this, [this](const QString& encoder, bool degraded) {
            health_.encoder = encoder;
            health_.degraded = degraded;
            health_.running = true;
            health_.error.clear();
            emit changed();
        });
        connect(worker_, &StreamWorker::failed, this, [this](const QString& message) {
            health_.error = message;
            emit changed();
        });
        connect(worker_, &StreamWorker::message, this, &StreamOutput::message);
        connect(worker_, &StreamWorker::health, this,
            [this](double fps, qint64 bytes, qint64 dropped, int reconnects, bool running) {
                health_.writtenFps = fps;
                health_.bytesWritten = bytes;
                health_.droppedFrames = dropped;
                health_.reconnects = reconnects;
                health_.running = running;
            });
        thread_->start();
    }

    health_ = StreamHealth{};
    health_.bitrateKbps = target_.bitrateKbps;
    health_.requestedEncoder = QString::fromStdString(target_.encoder);

    const QStringList candidates = target_.encoder == "auto"
        ? EncoderProbe::instance()->candidates(QString::fromStdString(target_.codec))
        : QStringList {QString::fromStdString(target_.encoder)}
            + EncoderProbe::instance()->candidates(QString::fromStdString(target_.codec));

    QMetaObject::invokeMethod(worker_, [this, url, fps, audioPort, candidates] {
        worker_->open(target_, url, size_, fps, audioPort, candidates);
    }, Qt::QueuedConnection);
    running_ = true;
    return true;
}

void StreamOutput::stop()
{
    if (!thread_) {
        running_ = false;
        return;
    }
    if (worker_) {
        QMetaObject::invokeMethod(worker_, &StreamWorker::close, Qt::BlockingQueuedConnection);
    }
    thread_->quit();
    thread_->wait(6000);
    delete worker_;
    worker_ = nullptr;
    delete thread_;
    thread_ = nullptr;
    running_ = false;
    health_.running = false;
}

void StreamOutput::submit(const QByteArray& frame)
{
    if (!running_ || !worker_ || frame.isEmpty()) {
        return;
    }
    worker_->enqueue(frame);
    QMetaObject::invokeMethod(worker_, &StreamWorker::drain, Qt::QueuedConnection);
}

StreamHealth StreamOutput::health() const
{
    return health_;
}

void StreamOutput::noteDropped(qint64 count)
{
    health_.droppedFrames += count;
}

} // namespace mixvera::ui
