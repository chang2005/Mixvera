#include "mixvera/ui/media/audio_dsp.hpp"

#include <QtTest>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

using mixvera::ui::AudioBiquad;
using mixvera::ui::AudioCompressorParams;
using mixvera::ui::AudioDspChannel;
using mixvera::ui::AudioDspParams;
using mixvera::ui::AudioEqBand;
using mixvera::ui::AudioGateParams;
using mixvera::ui::AudioLimiter;

namespace {

constexpr double kRate = 48000.0;
constexpr double kPi = 3.14159265358979323846;

/// Fills an interleaved stereo buffer with a sine wave.
void fillSine(std::vector<float>& buffer, double frequencyHz, float amplitude,
    double sampleRate = kRate)
{
    for (size_t frame = 0; frame < buffer.size() / 2; ++frame) {
        const auto value = static_cast<float>(
            amplitude * std::sin(2.0 * kPi * frequencyHz * static_cast<double>(frame)
                / sampleRate));
        buffer[frame * 2] = value;
        buffer[frame * 2 + 1] = value;
    }
}

/// Peak of the second half of a buffer: the first half is discarded so the
/// measurement is taken after the filter and the envelope have settled.
float settledPeak(const std::vector<float>& buffer)
{
    float peak = 0.0F;
    for (size_t index = buffer.size() / 2; index < buffer.size(); ++index) {
        peak = std::max(peak, std::abs(buffer[index]));
    }
    return peak;
}

float toDb(float value)
{
    return 20.0F * std::log10(std::max(value, 1.0e-7F));
}

std::vector<float> makeBuffer(int frames, float value = 0.0F)
{
    return std::vector<float>(static_cast<size_t>(frames) * 2, value);
}

} // namespace

class AudioDspTest : public QObject {
    Q_OBJECT

private slots:
    void eqResponseMatchesCookbook();
    void filtersRollOffAtTheCorner();
    void gateClosesAndOpens();
    void compressorFollowsRatio();
    void limiterNeverExceedsCeiling();
    void limiterHasNoLookaheadLatency();
    void faderRampsWithoutSteps();
    void panTapersTheFarSide();
    void chainSurvivesBlockBoundaries();
    void bypassedChainIsTransparent();
};

void AudioDspTest::eqResponseMatchesCookbook()
{
    // A +9 dB peaking band at 1 kHz must reach its gain at the centre
    // frequency and be flat two octaves away.
    AudioEqBand band;
    band.enabled = true;
    band.frequencyHz = 1000.0F;
    band.gainDb = 9.0F;
    band.q = 1.4F;

    const double centre = mixvera::ui::audioEqMagnitudeDb(band, 1000.0, kRate);
    QVERIFY2(std::abs(centre - 9.0) < 0.5,
        qPrintable(QStringLiteral("centre gain %1 dB").arg(centre)));

    const double low = mixvera::ui::audioEqMagnitudeDb(band, 125.0, kRate);
    const double high = mixvera::ui::audioEqMagnitudeDb(band, 8000.0, kRate);
    QVERIFY2(std::abs(low) < 0.5, qPrintable(QStringLiteral("125 Hz %1 dB").arg(low)));
    QVERIFY2(std::abs(high) < 0.5, qPrintable(QStringLiteral("8 kHz %1 dB").arg(high)));
}

void AudioDspTest::filtersRollOffAtTheCorner()
{
    // Both filters are Butterworth (Q = 1/√2), so the corner sits at -3 dB.
    const double highPass = mixvera::ui::audioFilterMagnitudeDb(200.0F, true, 200.0, kRate);
    QVERIFY2(std::abs(highPass + 3.01) < 0.5,
        qPrintable(QStringLiteral("high-pass corner %1 dB").arg(highPass)));

    const double lowPass = mixvera::ui::audioFilterMagnitudeDb(8000.0F, false, 8000.0, kRate);
    QVERIFY2(std::abs(lowPass + 3.01) < 0.5,
        qPrintable(QStringLiteral("low-pass corner %1 dB").arg(lowPass)));

    // An octave below the high-pass corner is 12 dB down for a 2nd-order slope.
    const double octaveDown = mixvera::ui::audioFilterMagnitudeDb(200.0F, true, 100.0, kRate);
    QVERIFY2(octaveDown < -12.0 && octaveDown > -18.0,
        qPrintable(QStringLiteral("octave down %1 dB").arg(octaveDown)));
}

void AudioDspTest::gateClosesAndOpens()
{
    AudioDspParams params;
    params.enabled = true;
    params.gate.enabled = true;
    params.gate.thresholdDb = -30.0F;
    params.gate.rangeDb = 60.0F;
    params.gate.attackMs = 5.0F;
    params.gate.releaseMs = 20.0F;

    AudioDspChannel channel;
    channel.configure(params, kRate);

    // A loud tone passes; the gate opens.
    auto loud = makeBuffer(4800);
    fillSine(loud, 440.0, 0.5F);
    channel.process(loud.data(), 2400);
    QVERIFY(channel.gateOpen());
    QVERIFY(toDb(channel.outputPeak()) > -12.0F);

    // A tone 40 dB below the threshold is pulled down by the gate's range.
    auto quiet = makeBuffer(4800);
    fillSine(quiet, 440.0, 0.005F);
    for (int block = 0; block < 4; ++block) {
        channel.process(quiet.data(), 2400);
    }
    QVERIFY(!channel.gateOpen());
    QVERIFY2(toDb(channel.outputPeak()) < -50.0F,
        qPrintable(QStringLiteral("gated peak %1 dB").arg(toDb(channel.outputPeak()))));

    // Returning to the loud tone reopens it within a few blocks.
    channel.process(loud.data(), 2400);
    channel.process(loud.data(), 2400);
    QVERIFY(channel.gateOpen());
}

void AudioDspTest::compressorFollowsRatio()
{
    AudioDspParams params;
    params.enabled = true;
    params.compressor.enabled = true;
    params.compressor.thresholdDb = -30.0F;
    params.compressor.ratio = 4.0F;
    params.compressor.attackMs = 5.0F;
    params.compressor.releaseMs = 100.0F;

    AudioDspChannel channel;
    channel.configure(params, kRate);

    // -10 dBFS is 20 dB above the threshold: a 4:1 ratio leaves 5 dB of that,
    // so the output settles near -25 dBFS. Each block is regenerated because
    // process() works in place.
    for (int block = 0; block < 6; ++block) {
        auto loud = makeBuffer(4800);
        fillSine(loud, 500.0, 0.316F);
        channel.process(loud.data(), 2400);
    }
    auto loud = makeBuffer(4800);
    fillSine(loud, 500.0, 0.316F);
    channel.process(loud.data(), 2400);
    const float outputDb = toDb(channel.outputPeak());
    QVERIFY2(std::abs(outputDb + 25.0F) < 1.5F,
        qPrintable(QStringLiteral("compressed peak %1 dB").arg(outputDb)));
    QVERIFY(channel.compressorReductionDb() > 10.0F);
}

void AudioDspTest::limiterNeverExceedsCeiling()
{
    AudioLimiter limiter;
    limiter.configure(-0.5, kRate);

    // A 1.5× step is exactly the case a sample-peak limiter has to catch on the
    // first sample, with no overshoot and no lookahead.
    auto buffer = makeBuffer(1200, 1.5F);
    limiter.process(buffer.data(), 1200);
    float peak = 0.0F;
    for (float sample : buffer) {
        peak = std::max(peak, std::abs(sample));
    }
    QVERIFY2(peak <= 0.9441F, qPrintable(QStringLiteral("limiter peak %1").arg(peak)));
    QVERIFY(peak > 0.8F);

    // Release restores unity on a quieter passage. The first block still carries
    // some of the previous reduction, which is what a 50 ms release means, so
    // the check is on the tail rather than on the first sample.
    auto quiet = makeBuffer(1200, 0.3F);
    for (int block = 0; block < 12; ++block) {
        quiet = makeBuffer(1200, 0.3F);
        limiter.process(quiet.data(), 1200);
    }
    QVERIFY2(std::abs(quiet[1100] - 0.3F) < 0.005F,
        qPrintable(QStringLiteral("released sample %1").arg(quiet[1100])));
}

void AudioDspTest::limiterHasNoLookaheadLatency()
{
    // Silence followed by a step: the first loud sample must already be limited,
    // which proves the detector is in the feedback path rather than delayed.
    AudioLimiter limiter;
    limiter.configure(0.0, kRate);
    auto buffer = makeBuffer(1000, 0.0F);
    for (int frame = 500; frame < 1000; ++frame) {
        buffer[static_cast<size_t>(frame) * 2] = 1.0F;
        buffer[static_cast<size_t>(frame) * 2 + 1] = 1.0F;
    }
    limiter.process(buffer.data(), 1000);
    QVERIFY(buffer[static_cast<size_t>(500) * 2] <= 1.0F);
    QVERIFY(buffer[static_cast<size_t>(500) * 2] >= 0.99F);
}

void AudioDspTest::faderRampsWithoutSteps()
{
    AudioDspParams params;
    params.gainDb = -12.0F;
    AudioDspChannel channel;
    channel.configure(params, kRate);

    // Start at unity, then ask for -12 dB: the first block must ramp rather
    // than jump, so the first sample stays near unity.
    AudioDspParams quiet = params;
    quiet.gainDb = 0.0F;
    channel.configure(quiet, kRate);
    auto warm = makeBuffer(480, 0.5F);
    channel.process(warm.data(), 240);

    channel.configure(params, kRate);
    auto block = makeBuffer(960, 0.5F);
    channel.process(block.data(), 480);
    const float first = block[0];
    const float last = block[static_cast<size_t>(479) * 2];
    QVERIFY2(first > 0.49F, qPrintable(QStringLiteral("first sample %1").arg(first)));
    QVERIFY2(last < 0.16F, qPrintable(QStringLiteral("last sample %1").arg(last)));
}

void AudioDspTest::panTapersTheFarSide()
{
    float left = 0.0F;
    float right = 0.0F;

    mixvera::ui::audioPanGains(0.0F, left, right);
    QCOMPARE(left, 1.0F);
    QCOMPARE(right, 1.0F);

    // Hard right silences the left side and leaves the right at unity.
    mixvera::ui::audioPanGains(1.0F, left, right);
    QVERIFY(left < 0.001F);
    QCOMPARE(right, 1.0F);

    // Half right is a cosine taper, not a linear one.
    mixvera::ui::audioPanGains(0.5F, left, right);
    QVERIFY(std::abs(left - 0.7071F) < 0.01F);
    QCOMPARE(right, 1.0F);
}

void AudioDspTest::chainSurvivesBlockBoundaries()
{
    // The same tone through one long block and through many short blocks must
    // settle to the same level: state belongs to the channel, not the block.
    AudioDspParams params;
    params.enabled = true;
    params.highPassHz = 100.0F;
    params.lowPassHz = 12000.0F;
    params.bands[0] = {true, 200.0F, 6.0F, 1.0F};

    AudioDspChannel whole;
    whole.configure(params, kRate);
    auto longBuffer = makeBuffer(2400);
    fillSine(longBuffer, 200.0, 0.25F);
    whole.process(longBuffer.data(), 2400);

    AudioDspChannel chopped;
    chopped.configure(params, kRate);
    float choppedPeak = 0.0F;
    // The tone is generated with a running phase so a block boundary is a
    // genuine continuation, not a restart from zero.
    double phase = 0.0;
    for (int block = 0; block < 8; ++block) {
        auto piece = makeBuffer(600);
        for (size_t frame = 0; frame < piece.size() / 2; ++frame) {
            const auto value = static_cast<float>(0.25 * std::sin(phase));
            phase += 2.0 * kPi * 200.0 / kRate;
            piece[frame * 2] = value;
            piece[frame * 2 + 1] = value;
        }
        chopped.process(piece.data(), 600);
        if (block >= 4) {
            choppedPeak = std::max(choppedPeak, settledPeak(piece));
        }
    }

    const float wholePeak = settledPeak(longBuffer);
    QVERIFY2(std::abs(wholePeak - choppedPeak) < 0.02F,
        qPrintable(QStringLiteral("whole %1 chopped %2").arg(wholePeak).arg(choppedPeak)));
    // The +6 dB boost at 200 Hz must be audible, which also proves the EQ ran.
    QVERIFY(wholePeak > 0.35F);
}

void AudioDspTest::bypassedChainIsTransparent()
{
    AudioDspParams params;
    params.enabled = false;
    AudioDspChannel channel;
    channel.configure(params, kRate);

    std::vector<float> buffer(4800);
    std::mt19937 rng(1234);
    std::uniform_real_distribution<float> noise(-0.5F, 0.5F);
    for (auto& sample : buffer) {
        sample = noise(rng);
    }
    const std::vector<float> original = buffer;
    channel.process(buffer.data(), 2400);
    for (size_t index = 0; index < buffer.size(); ++index) {
        QVERIFY2(std::abs(buffer[index] - original[index]) < 1.0e-6F,
            qPrintable(QStringLiteral("sample %1 changed").arg(index)));
    }
}

QTEST_MAIN(AudioDspTest)
#include "test_audio_dsp.moc"
