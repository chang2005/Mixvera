#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/ui/media/audio_dsp.hpp"

#include <QAudioFormat>
#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>
#include <QString>

#include <array>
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

/// Meter values for one input. The pre-fader figure tells the operator whether
/// the source is alive; the post-fader figure is what actually reaches the bus.
struct AudioChannelMeters {
    float inputDb = -60.0F;
    float outputDb = -60.0F;
    float rmsDb = -60.0F;
    /// Compressor gain reduction, in dB (positive).
    float reductionDb = 0.0F;
};

/// The programme audio mixer.
///
/// Providers hand over decoded PCM through submit(); the engine resamples every
/// channel to 48 kHz stereo, runs the input's DSP chain (high / low pass, four
/// EQ bands, noise gate, compressor, pan, fader), sums the result into the six
/// buses selected by AudioChannelState::mixerMask and publishes each bus in two
/// places:
///
///  * the master bus also reaches a QAudioSink, so the operator can monitor it;
///  * every bus has its own loopback TCP server, which ffmpeg connects to for
///    recording and streaming. A second pipe is not possible because stdin
///    already carries raw video, so the mix travels over localhost instead.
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
    /// Master gain, mute and the five AUX send levels.
    void setMasterGain(float gainDb);
    void setMasterMuted(bool muted);
    void setBusStates(std::array<core::AudioBusState, core::kAudioBusCount> buses);

    /// Opens the monitoring sink on the given output device; an empty id uses
    /// the system default. Safe to call while running.
    bool setMonitorDevice(const QString& deviceId, bool enabled, QString* error = nullptr);

    /// Starts the mix timer and the bus TCP servers. Idempotent.
    bool start(QString* error = nullptr);
    void stop();
    bool running() const { return timer_ != nullptr; }

    /// Opens a dedicated feed for one bus and returns its port, or 0 on error.
    /// Each recorder / streamer gets its own feed so stopping one consumer does
    /// not interrupt another.
    quint16 openBusFeed(core::AudioBus bus);
    /// Master bus feed. Kept as the historical entry point.
    quint16 openProgramFeed() { return openBusFeed(core::AudioBus::Master); }
    /// Closes one feed and sends EOF to its consumer, which lets ffmpeg finish
    /// the file instead of being killed.
    void closeProgramFeed(quint16 port);

    /// Appends PCM decoded by one input since the last call.
    void submit(const std::string& inputId, const QAudioFormat& format, const QByteArray& data);

    /// Drops buffered PCM for inputs that no longer exist.
    void retain(const std::vector<std::string>& inputIds);

    /// Master bus peak, in dBFS. Same value as busLevelDb(AudioBus::Master).
    float masterLevelDb() const { return busLevelDb(core::AudioBus::Master); }
    /// Peak level per input, in dBFS, for the channel meters.
    std::map<std::string, float> channelLevels() const { return channelDb_; }
    /// Full per-input metering, including pre-fader level and gain reduction.
    std::map<std::string, AudioChannelMeters> channelMeters() const { return meters_; }
    /// Peak level of one bus, in dBFS.
    float busLevelDb(core::AudioBus bus) const;
    /// Gain reduction applied by the bus limiter, in dB (positive).
    float busLimiterReductionDb(core::AudioBus bus) const;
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
        /// Filter and envelope state. Lives here, not in the block, so a
        /// varying frame count never breaks continuity.
        AudioDspChannel dsp;
    };

    struct Bus {
        AudioLimiter limiter;
        float levelDb = -60.0F;
        qint64 holdUntilMs = 0;
        float reductionDb = 0.0F;
        /// Send-level ramp, carried across blocks so a move never steps.
        float gainPrevious = 1.0F;
        float gainTarget = 1.0F;
        /// False until the bus has produced a block. The first block snaps to
        /// the target instead of gliding up from unity, so a bus that starts
        /// already trimmed never blips at full level for one block.
        bool primed = false;
    };

    struct Feed {
        QTcpServer* server = nullptr;
        std::vector<QTcpSocket*> sockets;
        core::AudioBus bus = core::AudioBus::Master;
    };

    /// Meter ballistics: hold a peak briefly, then fall at a readable rate.
    float meterLevel(float instantDb, float& heldDb, qint64& holdUntilMs, qint64 nowMs) const;

    void mix();
    void appendConverted(Channel& channel, const QByteArray& data);
    void resample(Channel& channel);

    void publish(const std::array<std::vector<qint16>, core::kAudioBusCount>& pcm,
        const std::array<bool, core::kAudioBusCount>& produced);
    void openSink();
    void closeSink();

    std::map<std::string, Channel> channels_;
    std::vector<core::AudioChannelState> state_;
    std::map<std::string, float> channelDb_;
    std::map<std::string, AudioChannelMeters> meters_;
    std::array<Bus, core::kAudioBusCount> buses_ {};

    /// Scratch buffer reused every tick so mixing never allocates per channel.
    std::vector<float> block_;

    float masterGainDb_ = 0.0F;
    bool masterMuted_ = false;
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
