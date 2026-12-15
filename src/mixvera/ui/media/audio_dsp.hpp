#pragma once

#include "mixvera/core/domain_types.hpp"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace mixvera::ui {

/// One parametric EQ band. A gain of 0 dB is a bypass: it costs nothing and
/// sounds identical, which is what an unused band should do.
struct AudioEqBand {
    bool enabled = false;
    float frequencyHz = 1000.0F;
    float gainDb = 0.0F;
    float q = 0.7F;
};

/// Downward expander used as a noise gate.
struct AudioGateParams {
    bool enabled = false;
    float thresholdDb = -45.0F;
    /// How far the signal is pulled down when the gate is closed, in dB.
    float rangeDb = 40.0F;
    float attackMs = 5.0F;
    float releaseMs = 120.0F;
};

/// Feed-forward compressor with a soft knee of 6 dB.
struct AudioCompressorParams {
    bool enabled = false;
    float thresholdDb = -18.0F;
    float ratio = 3.0F;
    float attackMs = 10.0F;
    float releaseMs = 150.0F;
    float makeupDb = 0.0F;
};

/// The fixed processing order for one input:
/// high-pass → low-pass → four EQ bands → gate → compressor → pan.
struct AudioDspParams {
    bool enabled = true;
    float highPassHz = 0.0F; ///< 0 disables the high-pass
    float lowPassHz = 0.0F; ///< 0 or above Nyquist disables the low-pass
    std::array<AudioEqBand, 4> bands;
    AudioGateParams gate;
    AudioCompressorParams compressor;
    /// -1 fully left, 0 centre, +1 fully right. Consumed from
    /// AudioChannelState::pan when the engine builds the processor.
    float pan = 0.0F;
    /// Fader gain, applied with a per-block ramp so moves do not click.
    float gainDb = 0.0F;

    bool processesAudio() const;
};

/// Magnitude response of one EQ band at a frequency, in dB, computed from the
/// same coefficients the processor runs. Tests compare it against the analog
/// prototype, and the UI could draw it without duplicating the maths.
double audioEqMagnitudeDb(const AudioEqBand& band, double frequencyHz, double sampleRate);

/// Response of the high-pass or low-pass stage at a frequency, in dB.
double audioFilterMagnitudeDb(float cutoffHz, bool highPass, double frequencyHz,
    double sampleRate);

/// Biquad in direct form II transposed. Coefficients are the RBJ cookbook
/// designs, normalised so a0 = 1.
struct AudioBiquad {
    double b0 = 1.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double a1 = 0.0;
    double a2 = 0.0;
    double z1 = 0.0;
    double z2 = 0.0;

    void setLowPass(double frequencyHz, double q, double sampleRate);
    void setHighPass(double frequencyHz, double q, double sampleRate);
    void setPeaking(double frequencyHz, double gainDb, double q, double sampleRate);
    void reset() { z1 = z2 = 0.0; }

    double process(double sample)
    {
        const double output = b0 * sample + z1;
        z1 = b1 * sample - a1 * output + z2;
        z2 = b2 * sample - a2 * output;
        return output;
    }
};

/// Per-channel processing chain. State lives here and survives block
/// boundaries: only a sample-rate or channel-layout change resets it, so a
/// varying frame count never breaks a filter's continuity.
class AudioDspChannel {
public:
    /// Rebuilds coefficients from \a params. Called once per block; parameter
    /// changes are therefore applied at 20 ms granularity, which is smooth
    /// enough to be inaudible and cheap enough to stay on the UI thread.
    void configure(const AudioDspParams& params, double sampleRate);
    void reset();

    /// Processes interleaved stereo in place.
    void process(float* interleaved, int frames);

    float inputPeak() const { return inputPeak_; }
    float outputPeak() const { return outputPeak_; }
    /// Pre-fader and post-fader RMS over the last block, for the meters.
    float inputRms() const { return inputRms_; }
    float outputRms() const { return outputRms_; }
    /// Gain reduction currently applied by the compressor, in dB (positive).
    float compressorReductionDb() const { return compressorReductionDb_; }
    bool gateOpen() const { return gateOpen_; }

private:
    AudioDspParams params_;
    double sampleRate_ = 48000.0;
    bool configured_ = false;

    AudioBiquad highPass_[2];
    AudioBiquad lowPass_[2];
    std::array<AudioBiquad, 4> bands_[2];

    // Gate and compressor envelopes, in linear and dB domains respectively.
    double gateEnvelope_ = 0.0;
    double gateGain_ = 1.0;
    /// Linear peak envelope for the compressor's detector.
    double compressorEnvelope_ = 0.0;
    double compressorGain_ = 1.0;

    // Fader ramp: previous gain carried across blocks so a move is a ramp, not
    // a step.
    float previousGain_ = 1.0F;
    float targetGain_ = 1.0F;

    float inputPeak_ = 0.0F;
    float outputPeak_ = 0.0F;
    float inputRms_ = 0.0F;
    float outputRms_ = 0.0F;
    float compressorReductionDb_ = 0.0F;
    bool gateOpen_ = true;
};

/// Zero-latency peak limiter used on every bus. The detector runs in the
/// feedback path with an instantaneous attack, so the output never exceeds the
/// ceiling even for a step input. No lookahead means no added latency, which
/// keeps audio locked to video.
class AudioLimiter {
public:
    void configure(double ceilingDb, double sampleRate);
    void reset();
    /// Processes interleaved stereo in place and returns the peak reduction in
    /// dB (positive) that was applied at the loudest sample.
    double process(float* interleaved, int frames);

private:
    double ceiling_ = 1.0;
    double gain_ = 1.0;
    double releaseStep_ = 0.001;
};

/// Equal-power balance law for a stereo channel: centre leaves both sides
/// untouched and a hard pan silences the far side with a cosine taper.
/// Equal-power panning proper would drop every centred channel by 3 dB, which
/// is wrong for material that is already stereo.
void audioPanGains(float pan, float& leftGain, float& rightGain);

/// Converts the project's persisted DSP block into processor parameters. Kept
/// separate so the engine never has to know the storage layout, and so the
/// settings dialog can preview a chain without touching the engine.
AudioDspParams audioDspParams(const core::AudioChannelDspState& state, float pan,
    float gainDb);

} // namespace mixvera::ui
