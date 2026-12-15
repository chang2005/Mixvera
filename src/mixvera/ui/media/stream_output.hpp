#pragma once

#include "mixvera/core/project.hpp"

#include <QByteArray>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>
#include <QStringList>

#include <deque>
#include <mutex>

class QProcess;
class QThread;
class QTimer;
class QElapsedTimer;

namespace mixvera::ui {

/// Protocol implied by a stream URL. The encoder matrix is built on this.
enum class StreamProtocol { Rtmp, Srt, Udp, Rtp, Rtsp, Other };

StreamProtocol streamProtocol(const QString& url);

/// Short protocol label for the UI: "RTMP", "SRT", … "Unknown".
QString streamProtocolName(StreamProtocol protocol);

/// True when the protocol accepts the codec family ("h264" or "hevc").
/// HEVC over plain RTMP is refused; it is only offered when the target asks
/// for enhanced RTMP, which the UI labels as best effort.
bool streamSupportsCodec(StreamProtocol protocol, const QString& codec, bool enhancedRtmp);

/// ffmpeg output format arguments for a stream URL.
QStringList streamFormatArguments(StreamProtocol protocol);

/// One target's runtime state, polled by the UI once per tick.
struct StreamHealth {
    bool running = false;
    bool degraded = false; ///< running on a fallback encoder
    QString encoder; ///< encoder actually in use
    QString requestedEncoder; ///< what the target asked for
    QString error; ///< last failure, cleared on a successful restart
    double writtenFps = 0.0;
    int bitrateKbps = 0; ///< configured target bitrate
    qint64 droppedFrames = 0;
    int reconnects = 0;
    qint64 bytesWritten = 0;
};

/// A bounded FIFO of encoded-ready frames between the UI thread and one
/// target's writer thread. Pushing to a full queue discards the oldest frame
/// and counts it, so a slow socket never grows without bound.
class FrameQueue {
public:
    explicit FrameQueue(int capacity = 6);

    /// Returns false when a frame had to be dropped to make room.
    bool push(const QByteArray& frame);
    /// Waits up to `timeoutMs` for a frame. Returns an empty array on timeout.
    QByteArray pop(int timeoutMs);
    void clear();
    int size() const;
    qint64 dropped() const;
    void setCapacity(int capacity);

private:
    mutable std::mutex mutex_;
    std::deque<QByteArray> frames_;
    int capacity_;
    qint64 dropped_ = 0;
};

/// The writing half of one target. Lives on its own QThread; every method is
/// a queued invocation, so the UI thread never waits on ffmpeg.
class StreamWorker final : public QObject {
    Q_OBJECT

public:
    explicit StreamWorker(int index, QObject* parent = nullptr);
    ~StreamWorker() override;

    /// Pushes a frame from the UI thread. Cheap: no signal, no allocation of
    /// the payload (QByteArray is implicitly shared) and never blocks.
    void enqueue(const QByteArray& frame);

public slots:
    void open(const mixvera::core::ProjectStreamTarget& target, const QString& url, QSize size,
        int fps, quint16 audioPort, const QStringList& encoders);
    void close();
    void drain();

signals:
    void opened(QString encoder, bool degraded);
    void failed(QString message);
    void health(double fps, qint64 bytes, qint64 dropped, int reconnects, bool running);
    void message(QString text);

private:
    bool launch(const QString& encoder);
    void scheduleRetry();
    void teardown();

    int index_;
    mixvera::core::ProjectStreamTarget target_;
    QString url_;
    QSize size_;
    int fps_ = 30;
    quint16 audioPort_ = 0;
    QStringList encoders_;
    int encoderIndex_ = 0;

    QProcess* process_ = nullptr;
    FrameQueue queue_;
    bool draining_ = false;
    bool stopping_ = false;
    int reconnects_ = 0;
    qint64 bytesWritten_ = 0;
    QElapsedTimer* clock_ = nullptr;
    QTimer* retryTimer_ = nullptr;
    double lastFps_ = 0.0;
    qint64 lastFrames_ = 0;
    qint64 lastClockMs_ = 0;
    qint64 framesSinceSample_ = 0;
};

/// One enabled stream destination: its target settings, its worker thread and
/// the health the UI shows.
class StreamOutput final : public QObject {
    Q_OBJECT

public:
    explicit StreamOutput(int index, QObject* parent = nullptr);
    ~StreamOutput() override;

    void configure(const mixvera::core::ProjectStreamTarget& target);
    const mixvera::core::ProjectStreamTarget& target() const { return target_; }
    QString name() const;

    /// Resolves the destination URL (scheme + key) and starts the worker.
    /// Returns false only for a configuration problem; encoder selection and
    /// connection failures are reported asynchronously.
    bool start(QSize canvasSize, int canvasFps, quint16 audioPort, QString* error);
    void stop();
    bool running() const { return running_; }

    /// Output pixel size after applying the target's scale.
    QSize outputSize(QSize canvasSize) const;
    QSize size() const { return size_; }

    void submit(const QByteArray& frame);

    StreamHealth health() const;
    void noteDropped(qint64 count);

signals:
    void changed();
    /// Operator facing notice, e.g. "NVENC 不可用，已降级为 x264".
    void message(QString text);

private:
    int index_;
    mixvera::core::ProjectStreamTarget target_;
    QThread* thread_ = nullptr;
    StreamWorker* worker_ = nullptr;
    QSize size_;
    bool running_ = false;
    StreamHealth health_;
};

/// Builds the destination URL from the target's URL and key, appending the
/// key the way each protocol expects it.
QString composeStreamUrl(QString url, const QString& key);

} // namespace mixvera::ui
