#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>

class QProcess;

namespace mixvera::ui {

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

/// Streams composed canvas frames into ffmpeg: H.264 recording and RTMP push.
/// ffmpeg is the only external dependency and is looked up on PATH.
class Recorder final : public QObject {
    Q_OBJECT

public:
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

    bool startStreaming(const QString& url, QSize size, int fps, QString* error);
    bool startStreaming(const QString& url, QSize size, int fps,
        const RecordingOptions& options, QString* error);
    void stopStreaming();
    bool streaming() const { return streamProcess_ != nullptr; }

    void submit(const QImage& canvas);

    qint64 recordingMillis() const;
    qint64 streamingMillis() const;
    QString lastError() const { return lastError_; }

private:
    bool launch(QProcess*& process, const QStringList& arguments, const QString& label,
        QString* error);
    void writeFrame(QProcess* process, const QImage& canvas);
    void shutdown(QProcess*& process);

    QProcess* recordProcess_ = nullptr;
    QProcess* streamProcess_ = nullptr;
    QSize size_ = QSize(1920, 1080);
    int fps_ = 30;
    QString recordingPath_;
    QString lastError_;
    QElapsedTimer recordClock_;
    QElapsedTimer streamClock_;
};

} // namespace mixvera::ui