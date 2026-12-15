#include "mixvera/core/domain_types.hpp"
#include "mixvera/core/project.hpp"
#include "mixvera/services/audio_service.hpp"
#include "mixvera/ui/media/audio_engine.hpp"

#include <QAudioFormat>
#include <QElapsedTimer>
#include <QTcpSocket>
#include <QtTest>

#include <algorithm>
#include <functional>
#include <vector>

using mixvera::core::AudioBus;
using mixvera::core::AudioBusState;
using mixvera::core::AudioChannelState;
using mixvera::ui::AudioEngine;

namespace {

QByteArray pcm16(int frames, float amplitude, int channels = 2)
{
    QByteArray data(static_cast<qsizetype>(frames * channels * 2), '\0');
    auto* samples = reinterpret_cast<qint16*>(data.data());
    for (int frame = 0; frame < frames; ++frame) {
        const auto value = static_cast<qint16>(amplitude * 32767.0F);
        for (int side = 0; side < channels; ++side) {
            samples[frame * channels + side] = value;
        }
    }
    return data;
}

QAudioFormat pcmFormat(int rate = AudioEngine::kSampleRate, int channels = 2)
{
    QAudioFormat format;
    format.setSampleRate(rate);
    format.setChannelCount(channels);
    format.setSampleFormat(QAudioFormat::Int16);
    return format;
}

/// Peak absolute sample in a raw s16le payload.
float peakOf(const QByteArray& data)
{
    const auto* samples = reinterpret_cast<const qint16*>(data.constData());
    const qsizetype count = data.size() / 2;
    float peak = 0.0F;
    for (qsizetype index = 0; index < count; ++index) {
        peak = std::max(peak, std::abs(samples[index] / 32768.0F));
    }
    return peak;
}

/// The engine always emits, silence included, so a level read after the source
/// runs dry says nothing about the audio. Every measurement therefore happens
/// while blocks are still being submitted, and takes the highest value seen.
struct Drive {
    std::vector<float> masterLevels;
    std::vector<float> busLevels[3];
};

/// Submits \a blocks blocks of audio while sampling the given buses, and
/// optionally collects everything a loopback feed delivers. Fader moves ramp
/// over one block, so \a warmup blocks are submitted before sampling starts.
void drive(AudioEngine& engine, int blocks, const std::vector<std::string>& ids,
    float amplitude, std::function<void()> eachBlock = {}, int warmup = 3)
{
    for (int block = 0; block < blocks + warmup; ++block) {
        for (const auto& id : ids) {
            engine.submit(id, pcmFormat(), pcm16(2400, amplitude));
        }
        QTest::qWait(20);
        if (eachBlock && block >= warmup) {
            eachBlock();
        }
    }
}

float maxLevel(const std::vector<float>& values)
{
    return values.empty() ? -60.0F : *std::max_element(values.begin(), values.end());
}

} // namespace

class AudioBusTest : public QObject {
    Q_OBJECT

private slots:
    void auxFeedCarriesOnlyRoutedInputs();
    void masterFeedIgnoresAuxOnlyInputs();
    void busFaderScalesItsOwnFeed();
    void limiterCapsTheBus();
    void channelMetersReportPreAndPostFader();
    void projectRoundTripsMixState();
    void audioServiceStoresDspAndRouting();
};

void AudioBusTest::auxFeedCarriesOnlyRoutedInputs()
{
    AudioEngine engine;
    QString error;
    QVERIFY2(engine.start(&error), qPrintable(error));
    const quint16 aux2 = engine.openBusFeed(AudioBus::Aux2);
    QVERIFY(aux2 != 0);

    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, aux2);
    QVERIFY(socket.waitForConnected(3000));

    // "aux" is routed to AUX 2 only; "pgm" goes to the master bus only.
    std::vector<AudioChannelState> channels;
    AudioChannelState aux;
    aux.inputId = "aux";
    aux.mixerMask = 1U << 2;
    AudioChannelState pgm;
    pgm.inputId = "pgm";
    pgm.mixerMask = 1U;
    channels.push_back(aux);
    channels.push_back(pgm);
    engine.setChannels(channels);

    QByteArray payload;
    float masterPeak = -60.0F;
    float aux1Peak = -60.0F;
    drive(engine, 20, {"aux", "pgm"}, 0.4F, [&] {
        payload += socket.readAll();
        masterPeak = std::max(masterPeak, engine.busLevelDb(AudioBus::Master));
        aux1Peak = std::max(aux1Peak, engine.busLevelDb(AudioBus::Aux1));
    });

    QVERIFY2(payload.size() > 4096, "AUX 2 feed produced no audio");
    // One 0.4 channel is about -8 dBFS. AUX 2 must not have picked up the
    // master-only input, so it stays near that single-channel level.
    QVERIFY2(peakOf(payload) > 0.35F && peakOf(payload) < 0.5F,
        qPrintable(QStringLiteral("AUX 2 peak %1").arg(peakOf(payload))));
    QVERIFY2(masterPeak > -12.0F,
        qPrintable(QStringLiteral("master %1 dB").arg(masterPeak)));
    // Nothing was routed to AUX 1.
    QVERIFY2(aux1Peak <= -59.0F,
        qPrintable(QStringLiteral("AUX 1 %1 dB").arg(aux1Peak)));

    engine.stop();
}

void AudioBusTest::masterFeedIgnoresAuxOnlyInputs()
{
    AudioEngine engine;
    QString error;
    QVERIFY2(engine.start(&error), qPrintable(error));

    std::vector<AudioChannelState> channels;
    AudioChannelState auxOnly;
    auxOnly.inputId = "aux";
    auxOnly.mixerMask = 1U << 3; // AUX 3, no master bit
    channels.push_back(auxOnly);
    engine.setChannels(channels);

    float masterPeak = -60.0F;
    float aux3Peak = -60.0F;
    drive(engine, 20, {"aux"}, 0.6F, [&] {
        masterPeak = std::max(masterPeak, engine.busLevelDb(AudioBus::Master));
        aux3Peak = std::max(aux3Peak, engine.busLevelDb(AudioBus::Aux3));
    });

    QVERIFY2(masterPeak <= -59.0F,
        qPrintable(QStringLiteral("master %1 dB").arg(masterPeak)));
    QVERIFY2(aux3Peak > -12.0F,
        qPrintable(QStringLiteral("AUX 3 %1 dB").arg(aux3Peak)));
    engine.stop();
}

void AudioBusTest::busFaderScalesItsOwnFeed()
{
    AudioEngine engine;
    QString error;
    QVERIFY2(engine.start(&error), qPrintable(error));
    const quint16 masterFeed = engine.openBusFeed(AudioBus::Master);
    const quint16 auxFeed = engine.openBusFeed(AudioBus::Aux1);
    QVERIFY(masterFeed != 0);
    QVERIFY(auxFeed != 0);

    QTcpSocket masterSocket;
    masterSocket.connectToHost(QHostAddress::LocalHost, masterFeed);
    QVERIFY(masterSocket.waitForConnected(3000));
    QTcpSocket auxSocket;
    auxSocket.connectToHost(QHostAddress::LocalHost, auxFeed);
    QVERIFY(auxSocket.waitForConnected(3000));

    std::vector<AudioChannelState> channels;
    AudioChannelState channel;
    channel.inputId = "a";
    channel.mixerMask = 1U | (1U << 1); // master and AUX 1
    channels.push_back(channel);
    engine.setChannels(channels);

    // Measured on the feeds rather than on the meters: the meters hold their
    // peak for 150 ms, which would hide a fader move for the whole test.
    QByteArray masterPayload;
    QByteArray auxPayload;
    drive(engine, 20, {"a"}, 0.5F, [&] {
        masterPayload += masterSocket.readAll();
        auxPayload += auxSocket.readAll();
    });

    // Before the fader move both feeds carry the same audio.
    QVERIFY2(peakOf(masterPayload) > 0.4F,
        qPrintable(QStringLiteral("master peak %1").arg(peakOf(masterPayload))));

    std::array<AudioBusState, mixvera::core::kAudioBusCount> buses {};
    buses[1].gainDb = -20.0F;
    engine.setBusStates(buses);

    // The fader glides across one block rather than stepping, so the first
    // block after the move still carries audio on its way down to the new
    // level. Let the glide finish and drain whatever the feeds buffered before
    // the measured window starts, otherwise that one block dominates the peak.
    drive(engine, 4, {"a"}, 0.5F);
    masterSocket.readAll();
    auxSocket.readAll();

    masterPayload.clear();
    auxPayload.clear();
    drive(engine, 20, {"a"}, 0.5F, [&] {
        masterPayload += masterSocket.readAll();
        auxPayload += auxSocket.readAll();
    });

    const float masterPeak = peakOf(masterPayload);
    const float auxPeak = peakOf(auxPayload);
    QVERIFY2(masterPeak > 0.4F, qPrintable(QStringLiteral("master %1").arg(masterPeak)));
    QVERIFY2(auxPeak > 0.03F && auxPeak < 0.08F,
        qPrintable(QStringLiteral("AUX 1 %1 for -20 dB").arg(auxPeak)));
    engine.stop();
}

void AudioBusTest::limiterCapsTheBus()
{
    AudioEngine engine;
    QString error;
    QVERIFY2(engine.start(&error), qPrintable(error));

    // Four near-full-scale inputs sum well past 0 dBFS; the bus limiter must
    // hold the output at or below its ceiling.
    std::vector<AudioChannelState> channels;
    for (const char* id : {"a", "b", "c", "d"}) {
        AudioChannelState channel;
        channel.inputId = id;
        channels.push_back(channel);
    }
    engine.setChannels(channels);

    float masterPeak = -60.0F;
    float reduction = 0.0F;
    drive(engine, 24, {"a", "b", "c", "d"}, 0.9F, [&] {
        masterPeak = std::max(masterPeak, engine.busLevelDb(AudioBus::Master));
        reduction = std::max(reduction, engine.busLimiterReductionDb(AudioBus::Master));
    });

    QVERIFY2(masterPeak <= -0.4F,
        qPrintable(QStringLiteral("master peak %1 dB").arg(masterPeak)));
    QVERIFY2(reduction > 6.0F,
        qPrintable(QStringLiteral("reduction %1 dB").arg(reduction)));
    engine.stop();
}

void AudioBusTest::channelMetersReportPreAndPostFader()
{
    AudioEngine engine;
    QString error;
    QVERIFY2(engine.start(&error), qPrintable(error));

    std::vector<AudioChannelState> channels;
    AudioChannelState channel;
    channel.inputId = "a";
    channel.gainDb = -20.0F;
    channels.push_back(channel);
    engine.setChannels(channels);

    float preDb = -60.0F;
    float postDb = -60.0F;
    drive(engine, 16, {"a"}, 0.5F, [&] {
        const auto meters = engine.channelMeters();
        if (meters.count("a") == 0) {
            return;
        }
        preDb = std::max(preDb, meters.at("a").inputDb);
        postDb = std::max(postDb, meters.at("a").outputDb);
    });

    // -6 dBFS into the chain, -26 dBFS out of the fader.
    QVERIFY2(std::abs(preDb + 6.0F) < 2.0F,
        qPrintable(QStringLiteral("pre-fader %1 dB").arg(preDb)));
    QVERIFY2(std::abs(postDb + 26.0F) < 3.0F,
        qPrintable(QStringLiteral("post-fader %1 dB").arg(postDb)));
    QVERIFY(postDb < preDb - 10.0F);
    engine.stop();
}

void AudioBusTest::projectRoundTripsMixState()
{
    auto project = mixvera::core::makeDefaultProject();
    QVERIFY(!project.audioMix.empty());

    auto& mix = project.audioMix.front();
    mix.pan = -0.4F;
    mix.mixerMask = 1U | (1U << 4);
    mix.dsp.enabled = true;
    mix.dsp.highPassHz = 90.0F;
    mix.dsp.bands[1].enabled = true;
    mix.dsp.bands[1].frequencyHz = 2500.0F;
    mix.dsp.bands[1].gainDb = -6.0F;
    mix.dsp.gateEnabled = true;
    mix.dsp.gateThresholdDb = -38.0F;
    mix.dsp.compressorEnabled = true;
    mix.dsp.compressorRatio = 4.5F;

    project.audioBuses[2].gainDb = -9.0F;
    project.audioBuses[2].muted = true;
    project.recordingBus = AudioBus::Aux2;

    const auto json = mixvera::core::projectToJson(project);
    const auto restored = mixvera::core::projectFromJson(json);

    QCOMPARE(restored.audioMix.size(), project.audioMix.size());
    const auto& back = restored.audioMix.front();
    QCOMPARE(back.inputId, mix.inputId);
    QVERIFY(std::abs(back.pan + 0.4F) < 0.001F);
    QCOMPARE(back.mixerMask, mix.mixerMask);
    QVERIFY(back.dsp.enabled);
    QVERIFY(std::abs(back.dsp.highPassHz - 90.0F) < 0.01F);
    QVERIFY(back.dsp.bands[1].enabled);
    QVERIFY(std::abs(back.dsp.bands[1].gainDb + 6.0F) < 0.01F);
    QVERIFY(back.dsp.gateEnabled);
    QVERIFY(std::abs(back.dsp.gateThresholdDb + 38.0F) < 0.01F);
    QVERIFY(back.dsp.compressorEnabled);
    QVERIFY(std::abs(back.dsp.compressorRatio - 4.5F) < 0.01F);

    QVERIFY(std::abs(restored.audioBuses[2].gainDb + 9.0F) < 0.01F);
    QVERIFY(restored.audioBuses[2].muted);
    QCOMPARE(restored.recordingBus, AudioBus::Aux2);
}

void AudioBusTest::audioServiceStoresDspAndRouting()
{
    mixvera::core::EventBus bus;
    mixvera::services::AudioService service(bus);
    service.addChannel("cam");

    QVERIFY(service.setPan("cam", 0.25F));
    QVERIFY(service.setMixerMask("cam", 0x3F));
    QVERIFY(service.setMixerMask("cam", 0xFF));

    const auto& channel = service.channels().front();
    QVERIFY(std::abs(channel.pan - 0.25F) < 0.001F);
    QCOMPARE(channel.mixerMask, 0x3FU);

    mixvera::core::AudioChannelDspState dsp;
    dsp.enabled = true;
    dsp.lowPassHz = 12000.0F;
    QVERIFY(service.setDsp("cam", dsp));
    const auto* stored = service.dsp("cam");
    QVERIFY(stored != nullptr);
    QVERIFY(stored->enabled);
    QVERIFY(std::abs(stored->lowPassHz - 12000.0F) < 0.01F);

    // The master bus is driven by the master fader, so index 0 is refused here.
    QVERIFY(!service.setBusGain(AudioBus::Master, -3.0F));
    QVERIFY(service.setBusGain(AudioBus::Aux3, -7.5F));
    QVERIFY(service.setBusMuted(AudioBus::Aux3, true));
    QVERIFY(std::abs(service.buses()[3].gainDb + 7.5F) < 0.01F);
    QVERIFY(service.buses()[3].muted);
}

QTEST_MAIN(AudioBusTest)
#include "test_audio_bus.moc"
