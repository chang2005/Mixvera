#pragma once

#include "mixvera/core/domain_types.hpp"

#include <QAudioFormat>
#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QString>

#include <map>
#include <memory>
#include <string>
#include <vector>

class QAudioSink;
class QIODevice;
class QTcpServer;
class QTcpSocket;
class QTimer;

namespace mixvera::ui {

/// One block of PCM produced by an input provider.
struct AudioChunk {
    QAudioFormat format;
    QByteArray data;
};

/// The programme audio mixer.
///
/// Providers hand over decoded PCM through submit(); the engine resamples every
/// channel to 48 kHz stereo, applies gain / mute / solo / routing, sums the
/// result into one programme bus and publishes it in two places:
///
///  * a QAudioSink, so the operator can monitor the mix on an output device;
///  * a loopback TCP server, which ffmpeg connects to for recording and
///    streaming. A second pipe is not possible because stdin already carries
///    raw video, so the mix travels over localhost instead.
///
/// The engine always emits a continuous stream, silence included, so the
/// ffmpeg audio track keeps the same duration as the video track.
class AudioEngine final : public QObject {
    Q_OBJECT

public:
    explicit AudioEngine(QObject* parent = nullptr);
    ~AudioEngine() override;

    /// Gain, mute, solo and routing per input. Called whenever the mixer or the
    /// project changes.
    void setChannels(std::vector<core::AudioChannelState> channels);
    void setMasterGain(float gainDb);
    void setMasterMuted(bool muted);

    /// Opens the monitoring sink on the given output device; an empty id uses
    /// the system default. Safe to call while running.
    bool setMonitorDevice(const QString& deviceId, bool enabled, QString* error = nullptr);

    /// Starts the mix timer and the programme TCP server. Idempotent.
    bool start(QString* error = nullptr);
    void stop();
    bool running() const { return timer_ != nullptr; }

    /// Opens a dedicated programme feed and returns its port, or 0 on error.
    /// Each recorder / streamer gets its own feed so stopping one consumer
    /// does not interrupt another.
    quint16 openProgramFeed();
    /// Closes one feed and sends EOF to its consumer, which lets ffmpeg finish
    /// the file instead of being killed.
    void closeProgramFeed(quint16 port);

    /// Appends PCM decoded by one input since the last call.
    void submit(const std::string& inputId, const QAudioFormat& format, const QByteArray& data);

    /// Drops buffered PCM for inputs that no longer exist.
    void retain(const std::vector<std::string>& inputIds);

    float masterLevelDb() const { return masterDb_; }
    /// Peak level per input, in dBFS, for the channel meters.
    std::map<std::string, float> channelLevels() const { return channelDb_; }
    QString detail() const { return detail_; }
    QString lastError() const { return lastError_; }

    static constexpr int kSampleRate = 48000;
    static constexpr int kChannels = 2;

private:
    struct Channel {
        QAudioFormat format;
        std::vector<float> native; ///< interleaved stereo at the source rate
        std::vector<float> ready; ///< interleaved stereo at 48 kHz
        double position = 0.0; ///< read position in native frames
        float peak = 0.0F;
        qint64 holdUntilMs = 0; ///< meter peak hold deadline
    };

    /// Meter ballistics: hold a peak briefly, then fall at a readable rate.
    float meterLevel(float instantDb, float& heldDb, qint64& holdUntilMs, qint64 nowMs) const;

    void mix();
    void appendConverted(Channel& channel, const QByteArray& data);
    void resample(Channel& channel);
    struct Feed {
        QTcpServer* server = nullptr;
        std::vector<QTcpSocket*> sockets;
    };

    void publish(const std::vector<qint16>& frames);
    void openSink();
    void closeSink();

    std::map<std::string, Channel> channels_;
    std::vector<core::AudioChannelState> state_;
    std::map<std::string, float> channelDb_;
    float masterGainDb_ = 0.0F;
    bool masterMuted_ = false;
    float masterDb_ = -60.0F;
    qint64 masterHoldUntilMs_ = 0;
    QElapsedTimer* clock_ = nullptr;

    QTimer* timer_ = nullptr;
    std::map<quint16, Feed> feeds_;
    QAudioSink* sink_ = nullptr;
    QIODevice* sinkDevice_ = nullptr;
    QString monitorDeviceId_;
    bool monitorEnabled_ = false;
    QString detail_;
    QString lastError_;
};

/// Process-wide mix bus. Providers submit decoded PCM into it; the workspace
/// owns its lifecycle (start / stop / monitor device).
AudioEngine& programAudioEngine();

} // namespace mixvera::ui
