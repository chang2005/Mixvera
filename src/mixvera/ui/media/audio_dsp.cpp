#include "mixvera/ui/media/audio_dsp.hpp"

#include <algorithm>
#include <cmath>

namespace mixvera::ui {

namespace {

constexpr double kPi = 3.14159265358979323846;

/// Below this a level is treated as silence, which keeps logarithms finite.
constexpr double kFloor = 1.0e-6;

double toDb(double linear)
{
    return 20.0 * std::log10(std::max(linear, kFloor));
}

double toLinear(double db)
{
    return std::pow(10.0, db / 20.0);
}

/// One-pole coefficient for a time constant in milliseconds. Used for every
/// envelope and for the parameter ramps, so a block boundary never clicks.
double onePole(double milliseconds, double sampleRate)
{
    if (milliseconds <= 0.0) {
        return 1.0;
    }
    return 1.0 - std::exp(-1.0 / (milliseconds * 0.001 * sampleRate));
}

/// |H(e^jw)| of a biquad in dB, from the same coefficients the processor runs.
/// Used by the response tests and available to the UI for a curve display.
double biquadMagnitudeDb(const AudioBiquad& filter, double frequencyHz, double sampleRate)
{
    if (sampleRate <= 0.0) {
        return 0.0;
    }
    const double w = 2.0 * kPi * frequencyHz / sampleRate;
    const double c1 = std::cos(w);
    const double s1 = std::sin(w);
    const double c2 = std::cos(2.0 * w);
    const double s2 = std::sin(2.0 * w);
    const double numeratorReal = filter.b0 + filter.b1 * c1 + filter.b2 * c2;
    const double numeratorImag = -(filter.b1 * s1 + filter.b2 * s2);
    const double denominatorReal = 1.0 + filter.a1 * c1 + filter.a2 * c2;
    const double denominatorImag = -(filter.a1 * s1 + filter.a2 * s2);
    const double numerator = std::hypot(numeratorReal, numeratorImag);
    const double denominator = std::hypot(denominatorReal, denominatorImag);
    if (denominator <= kFloor) {
        return 0.0;
    }
    return 20.0 * std::log10(std::max(numerator / denominator, 1.0e-9));
}

/// Clamps a cutoff below Nyquist so a mis-typed value cannot produce an
/// unstable filter.
double clampCutoff(double frequencyHz, double sampleRate)
{
    return std::clamp(frequencyHz, 10.0, sampleRate * 0.49);
}

} // namespace

bool AudioDspParams::processesAudio() const
{
    if (!enabled) {
        return false;
    }
    if (highPassHz > 0.0F || lowPassHz > 0.0F) {
        return true;
    }
    if (gate.enabled || compressor.enabled) {
        return true;
    }
    for (const auto& band : bands) {
        if (band.enabled && std::abs(band.gainDb) > 0.01F) {
            return true;
        }
    }
    return false;
}

void AudioBiquad::setLowPass(double frequencyHz, double q, double sampleRate)
{
    const double w0 = 2.0 * kPi * clampCutoff(frequencyHz, sampleRate) / sampleRate;
    const double cosW = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * std::max(q, 0.05));
    const double a0 = 1.0 + alpha;
    b0 = (1.0 - cosW) / 2.0 / a0;
    b1 = (1.0 - cosW) / a0;
    b2 = (1.0 - cosW) / 2.0 / a0;
    a1 = -2.0 * cosW / a0;
    a2 = (1.0 - alpha) / a0;
}

void AudioBiquad::setHighPass(double frequencyHz, double q, double sampleRate)
{
    const double w0 = 2.0 * kPi * clampCutoff(frequencyHz, sampleRate) / sampleRate;
    const double cosW = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * std::max(q, 0.05));
    const double a0 = 1.0 + alpha;
    b0 = (1.0 + cosW) / 2.0 / a0;
    b1 = -(1.0 + cosW) / a0;
    b2 = (1.0 + cosW) / 2.0 / a0;
    a1 = -2.0 * cosW / a0;
    a2 = (1.0 - alpha) / a0;
}

void AudioBiquad::setPeaking(double frequencyHz, double gainDb, double q, double sampleRate)
{
    const double w0 = 2.0 * kPi * clampCutoff(frequencyHz, sampleRate) / sampleRate;
    const double cosW = std::cos(w0);
    const double alpha = std::sin(w0) / (2.0 * std::max(q, 0.05));
    const double a = std::pow(10.0, gainDb / 40.0);
    const double a0 = 1.0 + alpha / a;
    b0 = (1.0 + alpha * a) / a0;
    b1 = -2.0 * cosW / a0;
    b2 = (1.0 - alpha * a) / a0;
    a1 = -2.0 * cosW / a0;
    a2 = (1.0 - alpha / a) / a0;
}

double audioEqMagnitudeDb(const AudioEqBand& band, double frequencyHz, double sampleRate)
{
    if (!band.enabled || sampleRate <= 0.0) {
        return 0.0;
    }
    AudioBiquad filter;
    filter.setPeaking(band.frequencyHz, band.gainDb, band.q, sampleRate);
    return biquadMagnitudeDb(filter, frequencyHz, sampleRate);
}

double audioFilterMagnitudeDb(float cutoffHz, bool highPass, double frequencyHz,
    double sampleRate)
{
    if (cutoffHz <= 0.0F || sampleRate <= 0.0) {
        return 0.0;
    }
    AudioBiquad filter;
    if (highPass) {
        filter.setHighPass(cutoffHz, 0.7071, sampleRate);
    } else {
        filter.setLowPass(cutoffHz, 0.7071, sampleRate);
    }
    return biquadMagnitudeDb(filter, frequencyHz, sampleRate);
}

void AudioDspChannel::configure(const AudioDspParams& params, double sampleRate)
{
    const bool rateChanged = !configured_ || std::abs(sampleRate - sampleRate_) > 0.5;
    params_ = params;
    if (rateChanged) {
        sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    }

    // Tone shaping is only rebuilt when it is actually in use, so a bypassed
    // chain costs nothing beyond the level meters.
    const bool tone = params_.enabled;
    for (int side = 0; side < 2; ++side) {
        if (tone && params_.highPassHz > 0.0F) {
            highPass_[side].setHighPass(params_.highPassHz, 0.7071, sampleRate_);
        } else {
            highPass_[side] = AudioBiquad {};
        }
        if (tone && params_.lowPassHz > 0.0F) {
            lowPass_[side].setLowPass(params_.lowPassHz, 0.7071, sampleRate_);
        } else {
            lowPass_[side] = AudioBiquad {};
        }
        for (size_t index = 0; index < bands_[side].size(); ++index) {
            const auto& band = params_.bands[index];
            if (tone && band.enabled && std::abs(band.gainDb) > 0.01F) {
                bands_[side][index].setPeaking(band.frequencyHz, band.gainDb, band.q,
                    sampleRate_);
            } else {
                bands_[side][index] = AudioBiquad {};
            }
        }
        if (rateChanged) {
            // A new sample rate invalidates the delay line, not the parameters.
            highPass_[side].reset();
            lowPass_[side].reset();
            for (auto& filter : bands_[side]) {
                filter.reset();
            }
        }
    }

    targetGain_ = static_cast<float>(toLinear(params_.gainDb));
    if (!configured_) {
        previousGain_ = targetGain_;
        configured_ = true;
    }
}

void AudioDspChannel::reset()
{
    for (int side = 0; side < 2; ++side) {
        highPass_[side].reset();
        lowPass_[side].reset();
        for (auto& filter : bands_[side]) {
            filter.reset();
        }
    }
    gateEnvelope_ = 0.0;
    gateGain_ = 1.0;
    compressorEnvelope_ = 0.0;
    compressorGain_ = 1.0;
    previousGain_ = targetGain_;
    inputPeak_ = outputPeak_ = 0.0F;
    inputRms_ = outputRms_ = 0.0F;
    compressorReductionDb_ = 0.0F;
    gateOpen_ = true;
}

void AudioDspChannel::process(float* interleaved, int frames)
{
    inputPeak_ = outputPeak_ = 0.0F;
    inputRms_ = outputRms_ = 0.0F;
    compressorReductionDb_ = 0.0F;
    if (frames <= 0 || interleaved == nullptr) {
        return;
    }

    float leftGain = 1.0F;
    float rightGain = 1.0F;
    audioPanGains(params_.pan, leftGain, rightGain);

    const bool tone = params_.enabled;
    const bool gateOn = tone && params_.gate.enabled;
    const bool compOn = tone && params_.compressor.enabled;

    const double gateAttack = onePole(params_.gate.attackMs, sampleRate_);
    const double gateRelease = onePole(params_.gate.releaseMs, sampleRate_);
    const double gateOpenGain = 1.0;
    const double gateClosedGain = toLinear(-std::max(params_.gate.rangeDb, 0.0F));

    const double compAttack = onePole(params_.compressor.attackMs, sampleRate_);
    const double compRelease = onePole(params_.compressor.releaseMs, sampleRate_);
    const double ratioSlope = 1.0 - 1.0 / std::max(params_.compressor.ratio, 1.0F);
    constexpr double kKneeDb = 6.0;
    const double makeup = toLinear(params_.compressor.makeupDb);

    double inputSum = 0.0;
    double outputSum = 0.0;

    for (int frame = 0; frame < frames; ++frame) {
        // Linear fader ramp across the block: a 20 ms glide, so a move never
        // steps and never clicks.
        const float t = static_cast<float>(frame) / static_cast<float>(frames);
        const double fader = previousGain_ + (targetGain_ - previousGain_) * t;

        float* sample = interleaved + static_cast<size_t>(frame) * 2;
        for (int side = 0; side < 2; ++side) {
            double value = sample[side];
            const double magnitude = std::abs(value);
            inputPeak_ = std::max(inputPeak_, static_cast<float>(magnitude));
            inputSum += magnitude * magnitude;

            if (tone) {
                value = highPass_[side].process(value);
                value = lowPass_[side].process(value);
                for (auto& filter : bands_[side]) {
                    if (filter.b0 != 1.0 || filter.b1 != 0.0) {
                        value = filter.process(value);
                    }
                }
            }

            if (gateOn) {
                const double envelope = onePole(
                    std::abs(value) > gateEnvelope_ ? params_.gate.attackMs
                                                    : params_.gate.releaseMs,
                    sampleRate_);
                gateEnvelope_ += (std::abs(value) - gateEnvelope_) * envelope;
                const bool open = toDb(gateEnvelope_) >= params_.gate.thresholdDb;
                const double target = open ? gateOpenGain : gateClosedGain;
                gateGain_ += (target - gateGain_)
                    * (target > gateGain_ ? gateAttack : gateRelease);
                value *= gateGain_;
                gateOpen_ = open;
            }

            if (compOn) {
                // Peak detector in the linear domain, then the static curve in
                // dB. Detecting on the raw sample's dB value instead would
                // follow every zero crossing of the waveform and pull the gain
                // down far more than the ratio asks for.
                const double magnitude = std::abs(value);
                const double envelope = magnitude > compressorEnvelope_
                    ? compAttack
                    : compRelease;
                compressorEnvelope_ += (magnitude - compressorEnvelope_) * envelope;
                const double over = toDb(compressorEnvelope_) - params_.compressor.thresholdDb;
                double reduction = 0.0;
                if (over >= kKneeDb / 2.0) {
                    reduction = over * ratioSlope;
                } else if (over > -kKneeDb / 2.0) {
                    const double kneePosition = over + kKneeDb / 2.0;
                    reduction = ratioSlope * kneePosition * kneePosition / (2.0 * kKneeDb);
                }
                compressorGain_ = toLinear(params_.compressor.makeupDb - reduction);
                compressorReductionDb_ = std::max(compressorReductionDb_,
                    static_cast<float>(reduction));
                value *= compressorGain_;
            }

            value *= fader;
            value *= side == 0 ? leftGain : rightGain;
            value = std::clamp(value, -1.0, 1.0);
            sample[side] = static_cast<float>(value);
            outputPeak_ = std::max(outputPeak_, static_cast<float>(std::abs(value)));
            outputSum += value * value;
        }
    }

    previousGain_ = targetGain_;
    inputRms_ = static_cast<float>(std::sqrt(inputSum / (2.0 * frames)));
    outputRms_ = static_cast<float>(std::sqrt(outputSum / (2.0 * frames)));
}

void AudioLimiter::configure(double ceilingDb, double sampleRate)
{
    ceiling_ = std::min(toLinear(ceilingDb), 1.0);
    const double rate = sampleRate > 0.0 ? sampleRate : 48000.0;
    releaseStep_ = onePole(50.0, rate);
    gain_ = 1.0;
}

void AudioLimiter::reset()
{
    gain_ = 1.0;
}

double AudioLimiter::process(float* interleaved, int frames)
{
    if (frames <= 0 || interleaved == nullptr) {
        return 0.0;
    }
    double worstReduction = 0.0;
    for (int frame = 0; frame < frames; ++frame) {
        float* sample = interleaved + static_cast<size_t>(frame) * 2;
        const double peak = std::max(std::abs(sample[0]), std::abs(sample[1]));
        // The tolerance matters: without it, a sample sitting exactly at the
        // ceiling (gain * peak == ceiling) counts as "below" and the release
        // ramp lifts the next sample back over the ceiling.
        if (peak * gain_ >= ceiling_ * (1.0 - 1.0e-9)) {
            // Instantaneous attack in the feedback path: the gain that brings
            // this sample to the ceiling is applied to this sample, so there is
            // no overshoot and no lookahead latency.
            gain_ = ceiling_ / std::max(peak, kFloor);
        } else {
            gain_ += (1.0 - gain_) * releaseStep_;
        }
        const double applied = gain_ < 1.0 ? -toDb(gain_) : 0.0;
        worstReduction = std::max(worstReduction, applied);
        sample[0] = static_cast<float>(std::clamp(sample[0] * gain_, -1.0, 1.0));
        sample[1] = static_cast<float>(std::clamp(sample[1] * gain_, -1.0, 1.0));
    }
    return worstReduction;
}

AudioDspParams audioDspParams(const core::AudioChannelDspState& state, float pan,
    float gainDb)
{
    AudioDspParams params;
    params.enabled = state.enabled;
    params.highPassHz = std::max(0.0F, state.highPassHz);
    params.lowPassHz = std::max(0.0F, state.lowPassHz);
    for (size_t index = 0; index < params.bands.size(); ++index) {
        const auto& band = state.bands[index];
        params.bands[index].enabled = band.enabled;
        params.bands[index].frequencyHz = std::clamp(band.frequencyHz, 20.0F, 20000.0F);
        params.bands[index].gainDb = std::clamp(band.gainDb, -18.0F, 18.0F);
        params.bands[index].q = std::clamp(band.q, 0.2F, 8.0F);
    }
    params.gate.enabled = state.gateEnabled;
    params.gate.thresholdDb = std::clamp(state.gateThresholdDb, -80.0F, 0.0F);
    params.gate.rangeDb = std::clamp(state.gateRangeDb, 0.0F, 80.0F);
    params.compressor.enabled = state.compressorEnabled;
    params.compressor.thresholdDb = std::clamp(state.compressorThresholdDb, -60.0F, 0.0F);
    params.compressor.ratio = std::clamp(state.compressorRatio, 1.0F, 20.0F);
    params.compressor.makeupDb = std::clamp(state.compressorMakeupDb, 0.0F, 24.0F);
    params.pan = std::clamp(pan, -1.0F, 1.0F);
    params.gainDb = std::clamp(gainDb, -60.0F, 12.0F);
    return params;
}

void audioPanGains(float pan, float& leftGain, float& rightGain)
{
    const float position = std::clamp(pan, -1.0F, 1.0F);
    if (position > 0.0F) {
        // Cosine taper on the far side: equal-power attenuation of the side
        // being panned away from, with the near side left at unity so a centred
        // stereo source is not quietly lost by 3 dB.
        leftGain = static_cast<float>(std::cos(position * kPi / 2.0));
        rightGain = 1.0F;
    } else if (position < 0.0F) {
        leftGain = 1.0F;
        rightGain = static_cast<float>(std::cos(-position * kPi / 2.0));
    } else {
        leftGain = 1.0F;
        rightGain = 1.0F;
    }
}

} // namespace mixvera::ui
