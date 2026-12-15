#pragma once

#include "mixvera/core/project.hpp"

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>
#include <vector>

class QProcess;

namespace mixvera::ui {

class StreamOutput;
struct StreamHealth;

/// Locates the ffmpeg executable without relying on the machine's PATH.
///
/// A portable package has to work on a machine where nothing was installed, so
/// the search order is: the MIXVERA_FFMPEG override, ffmpeg.exe next to
/// Mixvera.exe, then ffmpeg\bin and bin below it, and only then PATH.
QString findFfmpeg();

struct RecordingOptions {
    int bitrateKbps = 6000;
    bool fragmented = false; ///< fragmented MP4 survives an unclean shutdown
    QString container = "mp4"; ///< "mp4" or "mkv"

    /// Local TCP port that carries the programme audio mix as raw PCM. 0
    /// records video only.
    quint16 audioPort = 0;
    int audioBitrateKbps = 192;
    QString audioCodec = "aac";
};

/// Records the programme canvas to a file and pushes it to every configured
/// stream target. Each target owns its own ffmpeg process on its own worker
/// thread, so one unreachable destination never stalls the programme output.
class Recorder final : public QObject {
    Q_OBJECT

public:
    /// Opens (or reuses) the loopback audio feed for one bus and returns its
    /// port, or 0 when the target should stream without audio.
    using AudioFeedResolver = std::function<quint16(mixvera::core::AudioBus)>;

    explicit Recorder(QObject* parent = nullptr);
    ~Recorder() override;

    static QString ffmpegPath();
    static bool available();

    bool startRecording(const QString& path, QSize size, int fps, QString* error);
    bool startRecording(const QString& path, QSize size, int fps,
        const RecordingOptions& options, QString* error);
    void stopRecording();
    bool recording() const { return recordProcess_ != nullptr; }
    QString recordingPath() const { return recordingPath_; }

    /// Replaces the destination list. Only meaningful while not streaming.
    void setStreamTargets(const std::vector<mixvera::core::ProjectStreamTarget>& targets);
    std::vector<mixvera::core::ProjectStreamTarget> streamTargets() const;

    /// Starts every enabled target. A target that cannot start is reported
    /// through streamHealth() and does not abort the remaining ones; the call
    /// itself only fails when no target at all could be started.
    bool startStreaming(QSize size, int fps, const AudioFeedResolver& resolveAudio,
        QString* error);
    void stopStreaming();
    bool streaming() const;
    /// Number of targets that were asked to start.
    int streamCount() const { return static_cast<int>(streams_.size()); }
    StreamHealth streamHealth(int index) const;
    QStringList streamStatus() const;

    void submit(const QImage& canvas);

    qint64 recordingMillis() const;
    qint64 streamingMillis() const;
    QString lastError() const { return lastError_; }

signals:
    /// Encoder fallback notices, reconnect notices and stream errors.
    void streamMessage(const QString& text);
    /// Health counters changed; the UI refreshes its readout from streamStatus().
    void streamHealthChanged();

private:
    bool launch(QProcess*& process, const QStringList& arguments, const QString& label,
        QString* error);
    void writeFrame(QProcess* process, const QImage& canvas);
    void shutdown(QProcess*& process);

    QProcess* recordProcess_ = nullptr;
    QSize size_ = QSize(1920, 1080);
    int fps_ = 30;
    QString recordingPath_;
    QString lastError_;
    QElapsedTimer recordClock_;
    QElapsedTimer streamClock_;
    std::vector<std::unique_ptr<StreamOutput>> streams_;
};

} // namespace mixvera::ui
