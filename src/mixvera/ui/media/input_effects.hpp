#pragma once

#include "mixvera/core/domain_types.hpp"

#include <QColor>
#include <QImage>
#include <QString>

namespace mixvera::ui {

/// Per-input position and colour settings, mirroring the useful subset of
/// switcher "Input Settings" tabs. They are applied after the provider produces a
/// frame and after chroma keying, so editing them never restarts a camera or a
/// file playback.
struct InputEffectsSettings {
    float panX = 0.0F; ///< percent of the source width, -100..100
    float panY = 0.0F;
    float zoomX = 100.0F; ///< percent, 10..400
    float zoomY = 100.0F;
    float rotate = 0.0F; ///< degrees, -180..180
    bool mirror = false;

    float cropLeft = 0.0F; ///< percent of the source, 0..45
    float cropTop = 0.0F;
    float cropRight = 0.0F;
    float cropBottom = 0.0F;

    int borderWidth = 0; ///< pixels at source resolution
    int borderRadius = 0;
    QColor borderColor = QColor(255, 255, 255);

    int brightness = 0; ///< -100..100
    int contrast = 0;
    int saturation = 0;
    int hue = 0; ///< degrees, -180..180
    int gamma = 100; ///< percent, 10..300
    int sharpen = 0; ///< 0..100

    QString category;

    bool transformActive() const;
    bool colourActive() const;
    bool any() const;
};

/// Reads fx* and category params from an input descriptor. Missing values fall
/// back to the neutral defaults above.
InputEffectsSettings inputEffectsSettings(const core::InputDescriptor& input);

/// True for params that the compositor applies itself. They are excluded from
/// provider rebuild checks so tuning an effect never reopens a capture source.
bool inputEffectParam(const std::string& key);

/// Applies crop, mirror, colour correction, sharpen, pan / zoom / rotate and a
/// border. Returns a premultiplied image. A neutral setting returns the input
/// image unchanged.
QImage applyInputEffects(const QImage& frame, const InputEffectsSettings& settings);

} // namespace mixvera::ui
