#include "mixvera/ui/media/input_effects.hpp"

#include <QPainter>
#include <QTransform>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>

namespace mixvera::ui {

namespace {

QString param(const core::InputDescriptor& input, const char* key)
{
    const auto it = input.params.find(key);
    return it == input.params.end() ? QString() : QString::fromStdString(it->second);
}

float floatParam(const core::InputDescriptor& input, const char* key, float fallback,
    float minimum, float maximum)
{
    bool ok = false;
    const float value = param(input, key).toFloat(&ok);
    return ok ? std::clamp(value, minimum, maximum) : fallback;
}

int intParam(const core::InputDescriptor& input, const char* key, int fallback, int minimum,
    int maximum)
{
    bool ok = false;
    const int value = param(input, key).toInt(&ok);
    return ok ? std::clamp(value, minimum, maximum) : fallback;
}

QColor colorParam(const core::InputDescriptor& input, const char* key, const QColor& fallback)
{
    const QColor value(param(input, key));
    return value.isValid() ? value : fallback;
}

bool sameFloat(float left, float right)
{
    return std::abs(left - right) < 0.01F;
}

QImage applyColour(const QImage& source, const InputEffectsSettings& settings)
{
    QImage image = source.convertToFormat(QImage::Format_ARGB32);
    if (image.isNull()) {
        return source;
    }

    std::array<int, 256> lut{};
    const double contrast = 1.0 + settings.contrast / 100.0;
    const double brightness = settings.brightness / 100.0 * 0.5;
    const double gamma = std::max(10, settings.gamma) / 100.0;
    for (int index = 0; index < 256; ++index) {
        double value = index / 255.0;
        value = (value - 0.5) * contrast + 0.5 + brightness;
        value = std::clamp(value, 0.0, 1.0);
        value = std::pow(value, 1.0 / gamma);
        lut[index] = static_cast<int>(std::lround(std::clamp(value, 0.0, 1.0) * 255.0));
    }

    const double saturation = 1.0 + settings.saturation / 100.0;
    const double angle = qDegreesToRadians(static_cast<double>(settings.hue));
    const double cosine = std::cos(angle);
    const double sine = std::sin(angle);
    constexpr double lumR = 0.213;
    constexpr double lumG = 0.715;
    constexpr double lumB = 0.072;

    // Saturation around luminance, then a standard hue rotation. Combining the
    // two matrices keeps the inner loop to nine multiplies per pixel.
    const double sat[3][3] = {
        {lumR + (1.0 - lumR) * saturation, lumG - lumG * saturation,
            lumB - lumB * saturation},
        {lumR - lumR * saturation, lumG + (1.0 - lumG) * saturation,
            lumB - lumB * saturation},
        {lumR - lumR * saturation, lumG - lumG * saturation,
            lumB + (1.0 - lumB) * saturation},
    };
    const double hue[3][3] = {
        {lumR + cosine * (1.0 - lumR) - sine * lumR,
            lumG - cosine * lumG - sine * lumG,
            lumB - cosine * lumB + sine * (1.0 - lumB)},
        {lumR - cosine * lumR + sine * 0.143,
            lumG + cosine * (1.0 - lumG) + sine * 0.140,
            lumB - cosine * lumB - sine * 0.283},
        {lumR - cosine * lumR - sine * (1.0 - lumR),
            lumG - cosine * lumG + sine * lumG,
            lumB + cosine * (1.0 - lumB) + sine * lumB},
    };
    double matrix[3][3] = {};
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            matrix[row][column] = hue[row][0] * sat[0][column]
                + hue[row][1] * sat[1][column] + hue[row][2] * sat[2][column];
        }
    }

    for (int y = 0; y < image.height(); ++y) {
        auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = row[x];
            const int alpha = qAlpha(pixel);
            if (alpha == 0) {
                continue;
            }
            const double red = lut[qRed(pixel)];
            const double green = lut[qGreen(pixel)];
            const double blue = lut[qBlue(pixel)];
            const int outRed = static_cast<int>(std::lround(std::clamp(
                matrix[0][0] * red + matrix[0][1] * green + matrix[0][2] * blue,
                0.0, 255.0)));
            const int outGreen = static_cast<int>(std::lround(std::clamp(
                matrix[1][0] * red + matrix[1][1] * green + matrix[1][2] * blue,
                0.0, 255.0)));
            const int outBlue = static_cast<int>(std::lround(std::clamp(
                matrix[2][0] * red + matrix[2][1] * green + matrix[2][2] * blue,
                0.0, 255.0)));
            row[x] = qRgba(outRed, outGreen, outBlue, alpha);
        }
    }
    return image;
}

QImage applySharpen(const QImage& source, int amount)
{
    if (amount <= 0 || source.width() < 3 || source.height() < 3) {
        return source;
    }
    QImage image = source.convertToFormat(QImage::Format_ARGB32);
    const QImage input = image;
    const double strength = std::clamp(amount, 0, 100) / 100.0 * 0.8;
    for (int y = 1; y < image.height() - 1; ++y) {
        auto* row = reinterpret_cast<QRgb*>(image.scanLine(y));
        const auto* up = reinterpret_cast<const QRgb*>(input.constScanLine(y - 1));
        const auto* down = reinterpret_cast<const QRgb*>(input.constScanLine(y + 1));
        const auto* current = reinterpret_cast<const QRgb*>(input.constScanLine(y));
        for (int x = 1; x < image.width() - 1; ++x) {
            const QRgb pixel = current[x];
            const int alpha = qAlpha(pixel);
            if (alpha == 0) {
                continue;
            }
            const auto channel = [&](int shift) {
                const int center = (pixel >> shift) & 0xFF;
                const int neighbours = ((up[x] >> shift) & 0xFF)
                    + ((down[x] >> shift) & 0xFF) + ((current[x - 1] >> shift) & 0xFF)
                    + ((current[x + 1] >> shift) & 0xFF);
                return std::clamp(static_cast<int>(std::lround(
                                      center * (1.0 + 4.0 * strength)
                                      - neighbours * strength)),
                    0, 255);
            };
            row[x] = qRgba(channel(16), channel(8), channel(0), alpha);
        }
    }
    return image;
}

} // namespace

bool InputEffectsSettings::transformActive() const
{
    return !sameFloat(panX, 0.0F) || !sameFloat(panY, 0.0F)
        || !sameFloat(zoomX, 100.0F) || !sameFloat(zoomY, 100.0F)
        || !sameFloat(rotate, 0.0F);
}

bool InputEffectsSettings::colourActive() const
{
    return brightness != 0 || contrast != 0 || saturation != 0 || hue != 0
        || gamma != 100 || sharpen > 0;
}

bool InputEffectsSettings::any() const
{
    return transformActive() || mirror || !sameFloat(cropLeft, 0.0F)
        || !sameFloat(cropTop, 0.0F) || !sameFloat(cropRight, 0.0F)
        || !sameFloat(cropBottom, 0.0F) || borderWidth > 0 || colourActive();
}

InputEffectsSettings inputEffectsSettings(const core::InputDescriptor& input)
{
    InputEffectsSettings settings;
    settings.panX = floatParam(input, "fxPanX", 0.0F, -100.0F, 100.0F);
    settings.panY = floatParam(input, "fxPanY", 0.0F, -100.0F, 100.0F);
    settings.zoomX = floatParam(input, "fxZoomX", 100.0F, 10.0F, 400.0F);
    settings.zoomY = floatParam(input, "fxZoomY", 100.0F, 10.0F, 400.0F);
    settings.rotate = floatParam(input, "fxRotate", 0.0F, -180.0F, 180.0F);
    settings.mirror = param(input, "fxMirror") == "1";
    settings.cropLeft = floatParam(input, "fxCropLeft", 0.0F, 0.0F, 45.0F);
    settings.cropTop = floatParam(input, "fxCropTop", 0.0F, 0.0F, 45.0F);
    settings.cropRight = floatParam(input, "fxCropRight", 0.0F, 0.0F, 45.0F);
    settings.cropBottom = floatParam(input, "fxCropBottom", 0.0F, 0.0F, 45.0F);
    settings.borderWidth = intParam(input, "fxBorderWidth", 0, 0, 200);
    settings.borderRadius = intParam(input, "fxBorderRadius", 0, 0, 400);
    settings.borderColor = colorParam(input, "fxBorderColor", QColor(255, 255, 255));
    settings.brightness = intParam(input, "fxBrightness", 0, -100, 100);
    settings.contrast = intParam(input, "fxContrast", 0, -100, 100);
    settings.saturation = intParam(input, "fxSaturation", 0, -100, 100);
    settings.hue = intParam(input, "fxHue", 0, -180, 180);
    settings.gamma = intParam(input, "fxGamma", 100, 10, 300);
    settings.sharpen = intParam(input, "fxSharpen", 0, 0, 100);
    settings.category = param(input, "category");
    return settings;
}

bool inputEffectParam(const std::string& key)
{
    return key.compare(0, 2, "fx") == 0 || key == "category";
}

QImage applyInputEffects(const QImage& frame, const InputEffectsSettings& settings)
{
    if (frame.isNull() || !settings.any()) {
        return frame;
    }

    QImage image = frame.convertToFormat(QImage::Format_ARGB32);
    if (image.isNull()) {
        return frame;
    }

    const int left = static_cast<int>(std::lround(image.width() * settings.cropLeft / 100.0));
    const int top = static_cast<int>(std::lround(image.height() * settings.cropTop / 100.0));
    const int right = static_cast<int>(std::lround(image.width() * settings.cropRight / 100.0));
    const int bottom = static_cast<int>(std::lround(image.height() * settings.cropBottom / 100.0));
    const QRect cropRect(left, top, std::max(1, image.width() - left - right),
        std::max(1, image.height() - top - bottom));
    if (cropRect != image.rect()) {
        image = image.copy(cropRect);
    }

    if (settings.mirror) {
        image = image.mirrored(true, false);
    }

    if (settings.colourActive()) {
        image = applyColour(image, settings);
        image = applySharpen(image, settings.sharpen);
    }

    if (settings.transformActive()) {
        QImage transformed(image.size(), QImage::Format_ARGB32_Premultiplied);
        transformed.fill(Qt::transparent);
        QPainter painter(&transformed);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        QTransform transform;
        transform.translate(image.width() / 2.0 + settings.panX / 100.0 * image.width(),
            image.height() / 2.0 + settings.panY / 100.0 * image.height());
        transform.rotate(settings.rotate);
        transform.scale(settings.zoomX / 100.0, settings.zoomY / 100.0);
        transform.translate(-image.width() / 2.0, -image.height() / 2.0);
        painter.setTransform(transform);
        painter.drawImage(0, 0, image);
        painter.end();
        image = transformed;
    }

    if (settings.borderWidth > 0) {
        QImage bordered = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&bordered);
        painter.setRenderHint(QPainter::Antialiasing, true);
        const qreal width = std::min(settings.borderWidth,
            std::min(bordered.width(), bordered.height()) / 2);
        QPen pen(settings.borderColor, width);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        const QRectF rect(width / 2.0, width / 2.0, bordered.width() - width,
            bordered.height() - width);
        const qreal radius = std::min(settings.borderRadius,
            static_cast<int>(std::min(rect.width(), rect.height()) / 2));
        if (radius > 0.0) {
            painter.drawRoundedRect(rect, radius, radius);
        } else {
            painter.drawRect(rect);
        }
        painter.end();
        image = bordered;
    }

    return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

} // namespace mixvera::ui
