#include "mixvera/ui/media/title_effects.hpp"

#include <QCoreApplication>
#include <QPainter>
#include <QTransform>
#include <QtGlobal>

#include <algorithm>
#include <cmath>

namespace mixvera::ui {

namespace {

constexpr qreal kPi = 3.14159265358979323846;

qint64 gEffectPasses = 0;

/// A GT `<Effect>` sits inside `<Element>.Effects` and describes what the
/// design does to one element. Only Type is mandatory.
TitleEffectKind kindForType(const QString& type)
{
    const QString lowered = type.trimmed().toLower();
    if (lowered == QLatin1String("shadow")) {
        return TitleEffectKind::Shadow;
    }
    if (lowered == QLatin1String("glow")) {
        return TitleEffectKind::Glow;
    }
    if (lowered == QLatin1String("blur")) {
        return TitleEffectKind::Blur;
    }
    if (lowered == QLatin1String("skew")) {
        return TitleEffectKind::Skew;
    }
    if (lowered == QLatin1String("flipx")) {
        return TitleEffectKind::FlipX;
    }
    if (lowered == QLatin1String("flipy")) {
        return TitleEffectKind::FlipY;
    }
    return TitleEffectKind::Unknown;
}

QString tokenForKind(TitleEffectKind kind)
{
    switch (kind) {
    case TitleEffectKind::Shadow:
        return QStringLiteral("shadow");
    case TitleEffectKind::Glow:
        return QStringLiteral("glow");
    case TitleEffectKind::Blur:
        return QStringLiteral("blur");
    case TitleEffectKind::Skew:
        return QStringLiteral("skew");
    case TitleEffectKind::FlipX:
        return QStringLiteral("flipx");
    case TitleEffectKind::FlipY:
        return QStringLiteral("flipy");
    case TitleEffectKind::Unknown:
        break;
    }
    return QStringLiteral("unknown");
}

QPointF pairValue(const QString& value)
{
    const QStringList parts = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (parts.size() < 2) {
        bool ok = false;
        const qreal single = parts.isEmpty() ? 0.0 : parts.first().trimmed().toDouble(&ok);
        return QPointF(ok ? single : 0.0, 0.0);
    }
    bool xOk = false;
    bool yOk = false;
    const qreal x = parts.at(0).trimmed().toDouble(&xOk);
    const qreal y = parts.at(1).trimmed().toDouble(&yOk);
    return QPointF(xOk ? x : 0.0, yOk ? y : 0.0);
}

/// Premultiplied silhouette of an image in one colour: the source alpha scaled
/// by the colour's alpha, with the colour premultiplied into it. Convolving
/// premultiplied samples is what keeps a blurred edge from darkening, so the
/// whole effect chain stays in that format rather than dividing by alpha.
QImage silhouette(const QImage& source, const QColor& color)
{
    QImage out(source.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    const int red = color.red();
    const int green = color.green();
    const int blue = color.blue();
    const int colourAlpha = color.alpha();
    if (colourAlpha == 0) {
        return out;
    }
    for (int y = 0; y < source.height(); ++y) {
        const auto* in = reinterpret_cast<const QRgb*>(source.constScanLine(y));
        auto* row = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < source.width(); ++x) {
            const int alpha = qAlpha(in[x]) * colourAlpha / 255;
            if (alpha == 0) {
                continue;
            }
            row[x] = qRgba(red * alpha / 255, green * alpha / 255, blue * alpha / 255, alpha);
        }
    }
    return out;
}

/// One box-blur pass with a sliding window, so the cost does not grow with the
/// radius. Three passes approximate a Gaussian closely enough for a title.
void boxBlurHorizontal(const QImage& source, QImage& target, int radius)
{
    const int width = source.width();
    const int height = source.height();
    const int span = radius * 2 + 1;
    for (int y = 0; y < height; ++y) {
        const auto* row = reinterpret_cast<const QRgb*>(source.constScanLine(y));
        auto* out = reinterpret_cast<QRgb*>(target.scanLine(y));
        int sumAlpha = 0;
        int sumRed = 0;
        int sumGreen = 0;
        int sumBlue = 0;
        for (int offset = -radius; offset <= radius; ++offset) {
            const QRgb pixel = row[std::clamp(offset, 0, width - 1)];
            sumAlpha += qAlpha(pixel);
            sumRed += qRed(pixel);
            sumGreen += qGreen(pixel);
            sumBlue += qBlue(pixel);
        }
        for (int x = 0; x < width; ++x) {
            out[x] = qRgba(sumRed / span, sumGreen / span, sumBlue / span, sumAlpha / span);
            const QRgb leaving = row[std::clamp(x - radius, 0, width - 1)];
            const QRgb entering = row[std::clamp(x + radius + 1, 0, width - 1)];
            sumAlpha += qAlpha(entering) - qAlpha(leaving);
            sumRed += qRed(entering) - qRed(leaving);
            sumGreen += qGreen(entering) - qGreen(leaving);
            sumBlue += qBlue(entering) - qBlue(leaving);
        }
    }
}

void boxBlurVertical(const QImage& source, QImage& target, int radius)
{
    const int width = source.width();
    const int height = source.height();
    const int span = radius * 2 + 1;
    for (int x = 0; x < width; ++x) {
        int sumAlpha = 0;
        int sumRed = 0;
        int sumGreen = 0;
        int sumBlue = 0;
        for (int offset = -radius; offset <= radius; ++offset) {
            const QRgb pixel = reinterpret_cast<const QRgb*>(
                source.constScanLine(std::clamp(offset, 0, height - 1)))[x];
            sumAlpha += qAlpha(pixel);
            sumRed += qRed(pixel);
            sumGreen += qGreen(pixel);
            sumBlue += qBlue(pixel);
        }
        for (int y = 0; y < height; ++y) {
            reinterpret_cast<QRgb*>(target.scanLine(y))[x]
                = qRgba(sumRed / span, sumGreen / span, sumBlue / span, sumAlpha / span);
            const QRgb leaving = reinterpret_cast<const QRgb*>(
                source.constScanLine(std::clamp(y - radius, 0, height - 1)))[x];
            const QRgb entering = reinterpret_cast<const QRgb*>(
                source.constScanLine(std::clamp(y + radius + 1, 0, height - 1)))[x];
            sumAlpha += qAlpha(entering) - qAlpha(leaving);
            sumRed += qRed(entering) - qRed(leaving);
            sumGreen += qGreen(entering) - qGreen(leaving);
            sumBlue += qBlue(entering) - qBlue(leaving);
        }
    }
}

/// Large radii run at half (or quarter) resolution: the result is a soft edge,
/// so the loss is invisible and the cost stays bounded on a 1080p title.
QImage blurImage(const QImage& source, qreal radiusPixels)
{
    const int radius = std::clamp(qRound(radiusPixels), 0, 512);
    if (radius <= 0 || source.isNull()) {
        return source;
    }
    QImage image = source;
    int factor = 1;
    while (radius / factor > 12) {
        factor *= 2;
    }
    if (factor > 1) {
        image = image.scaled(std::max(1, image.width() / factor),
            std::max(1, image.height() / factor), Qt::IgnoreAspectRatio,
            Qt::SmoothTransformation);
    }
    const int scaledRadius = std::max(1, qRound(static_cast<qreal>(radius) / factor / 2.0));
    QImage ping = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QImage pong(ping.size(), QImage::Format_ARGB32_Premultiplied);
    for (int pass = 0; pass < 3; ++pass) {
        boxBlurHorizontal(ping, pong, scaledRadius);
        boxBlurVertical(pong, ping, scaledRadius);
        ++gEffectPasses;
    }
    if (factor > 1) {
        ping = ping.scaled(source.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return ping;
}

QImage mirrored(const QImage& source, bool horizontal)
{
    return source.mirrored(horizontal, !horizontal);
}

QImage sheared(const QImage& source, const QPointF& degrees)
{
    if (qFuzzyIsNull(degrees.x()) && qFuzzyIsNull(degrees.y())) {
        return source;
    }
    QImage out(source.size(), QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    // GT skews about the element centre, the same anchor WPF uses for a
    // SkewTransform with no RenderTransformOrigin override.
    const QPointF centre(source.width() / 2.0, source.height() / 2.0);
    QTransform transform;
    transform.translate(centre.x(), centre.y());
    transform.shear(std::tan(degrees.x() * kPi / 180.0),
        std::tan(degrees.y() * kPi / 180.0));
    transform.translate(-centre.x(), -centre.y());
    painter.setTransform(transform);
    painter.drawImage(QPointF(0, 0), source);
    painter.end();
    ++gEffectPasses;
    return out;
}

} // namespace

TitleEffect titleEffectFromAttributes(const QHash<QString, QString>& attributes)
{
    TitleEffect effect;
    effect.type = attributes.value(QStringLiteral("Type")).trimmed();
    effect.kind = kindForType(effect.type);
    if (attributes.contains(QStringLiteral("BlurAmount"))) {
        bool ok = false;
        const qreal value = attributes.value(QStringLiteral("BlurAmount")).toDouble(&ok);
        if (ok) {
            effect.blur = std::clamp(value, 0.0, 512.0);
        }
    }
    const QString color = attributes.value(QStringLiteral("Color")).trimmed();
    if (!color.isEmpty()) {
        const QColor parsed(color);
        if (parsed.isValid()) {
            effect.color = parsed;
            effect.hasColor = true;
        }
    }
    const QString offset = attributes.value(QStringLiteral("Offset")).trimmed();
    if (!offset.isEmpty()) {
        effect.offset = pairValue(offset);
        effect.hasOffset = true;
    }
    const QString angle = attributes.value(QStringLiteral("Angle")).trimmed();
    if (!angle.isEmpty()) {
        effect.skewDegrees = pairValue(angle);
    }
    return effect;
}

QVector<TitleEffect> titleEffectsFromString(const QString& value)
{
    QVector<TitleEffect> effects;
    const QStringList entries = value.split(QLatin1Char('|'), Qt::SkipEmptyParts);
    for (const QString& entry : entries) {
        const QStringList fields = entry.split(QLatin1Char(':'), Qt::KeepEmptyParts);
        if (fields.isEmpty()) {
            continue;
        }
        TitleEffect effect;
        effect.type = fields.at(0).trimmed();
        effect.kind = kindForType(effect.type);
        if (fields.size() > 1 && !fields.at(1).trimmed().isEmpty()) {
            bool ok = false;
            const qreal blur = fields.at(1).trimmed().toDouble(&ok);
            if (ok) {
                effect.blur = std::clamp(blur, 0.0, 512.0);
            }
        }
        if (fields.size() > 2 && !fields.at(2).trimmed().isEmpty()) {
            const QColor color(fields.at(2).trimmed());
            if (color.isValid()) {
                effect.color = color;
                effect.hasColor = true;
            }
        }
        if (fields.size() > 3 && !fields.at(3).trimmed().isEmpty()) {
            effect.offset = pairValue(fields.at(3));
            effect.hasOffset = true;
        }
        if (fields.size() > 4 && !fields.at(4).trimmed().isEmpty()) {
            effect.skewDegrees = pairValue(fields.at(4));
        }
        effects.append(effect);
    }
    return effects;
}

QString titleEffectsToString(const QVector<TitleEffect>& effects)
{
    QStringList entries;
    for (const TitleEffect& effect : effects) {
        QStringList fields;
        fields << (effect.kind == TitleEffectKind::Unknown ? effect.type : tokenForKind(effect.kind));
        fields << (qFuzzyIsNull(effect.blur) ? QString()
                                            : QString::number(effect.blur, 'g', 6));
        fields << (effect.hasColor ? effect.color.name(QColor::HexArgb) : QString());
        fields << (effect.hasOffset
                ? QStringLiteral("%1,%2")
                      .arg(effect.offset.x(), 0, 'g', 6)
                      .arg(effect.offset.y(), 0, 'g', 6)
                : QString());
        fields << (qFuzzyIsNull(effect.skewDegrees.x()) && qFuzzyIsNull(effect.skewDegrees.y())
                ? QString()
                : QStringLiteral("%1,%2")
                      .arg(effect.skewDegrees.x(), 0, 'g', 6)
                      .arg(effect.skewDegrees.y(), 0, 'g', 6));
        entries << fields.join(QLatin1Char(':'));
    }
    return entries.join(QLatin1Char('|'));
}

QString titleEffectSignature(const QVector<TitleEffect>& effects)
{
    return titleEffectsToString(effects);
}

QString titleEffectLabel(const TitleEffect& effect)
{
    switch (effect.kind) {
    case TitleEffectKind::Shadow:
        return QCoreApplication::translate("TitleEffect", "Shadow");
    case TitleEffectKind::Glow:
        return QCoreApplication::translate("TitleEffect", "Glow");
    case TitleEffectKind::Blur:
        return QCoreApplication::translate("TitleEffect", "Blur");
    case TitleEffectKind::Skew:
        return QCoreApplication::translate("TitleEffect", "Skew");
    case TitleEffectKind::FlipX:
        return QCoreApplication::translate("TitleEffect", "Flip horizontally");
    case TitleEffectKind::FlipY:
        return QCoreApplication::translate("TitleEffect", "Flip vertically");
    case TitleEffectKind::Unknown:
        break;
    }
    return effect.type.isEmpty()
        ? QCoreApplication::translate("TitleEffect", "Unknown effect")
        : effect.type;
}

qreal titleEffectMargin(const QVector<TitleEffect>& effects)
{
    qreal margin = 0.0;
    for (const TitleEffect& effect : effects) {
        switch (effect.kind) {
        case TitleEffectKind::Shadow:
        case TitleEffectKind::Glow:
        case TitleEffectKind::Blur: {
            const qreal blur = effect.blur > 0 ? effect.blur : 0.0;
            const qreal spread = blur * 3.0;
            margin = std::max(margin, spread + (effect.hasOffset
                                          ? std::max(std::abs(effect.offset.x()),
                                                std::abs(effect.offset.y()))
                                          : 0.0));
            break;
        }
        default:
            break;
        }
    }
    return margin;
}

QImage applyTitleEffects(const QImage& source, const QVector<TitleEffect>& effects,
    qreal scale)
{
    if (source.isNull() || effects.isEmpty()) {
        return source;
    }
    const qreal deviceScale = scale > 0 ? scale : 1.0;
    QImage image = source.format() == QImage::Format_ARGB32_Premultiplied
        ? source
        : source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    for (const TitleEffect& effect : effects) {
        switch (effect.kind) {
        case TitleEffectKind::Blur:
            image = blurImage(image, effect.blur * deviceScale);
            break;
        case TitleEffectKind::Shadow: {
            const QColor color = effect.hasColor ? effect.color : QColor(0, 0, 0, 160);
            QImage shadow = silhouette(image, color);
            if (effect.blur > 0) {
                shadow = blurImage(shadow, effect.blur * deviceScale);
            }
            const QPointF offset = effect.hasOffset ? effect.offset : QPointF(5, 5);
            QImage result(image.size(), QImage::Format_ARGB32_Premultiplied);
            result.fill(Qt::transparent);
            QPainter painter(&result);
            painter.drawImage(offset * deviceScale, shadow);
            painter.drawImage(0, 0, image);
            painter.end();
            image = result;
            break;
        }
        case TitleEffectKind::Glow: {
            const QColor color = effect.hasColor ? effect.color : QColor(255, 255, 255, 170);
            QImage glow = silhouette(image, color);
            // A glow with no radius is a halo request; give it a usable default
            // rather than an effect that changes nothing.
            glow = blurImage(glow, (effect.blur > 0 ? effect.blur : 12.0) * deviceScale);
            QImage result(image.size(), QImage::Format_ARGB32_Premultiplied);
            result.fill(Qt::transparent);
            QPainter painter(&result);
            painter.drawImage(0, 0, glow);
            painter.drawImage(0, 0, image);
            painter.end();
            image = result;
            break;
        }
        case TitleEffectKind::Skew:
            image = sheared(image, effect.skewDegrees);
            break;
        case TitleEffectKind::FlipX:
            image = mirrored(image, true);
            break;
        case TitleEffectKind::FlipY:
            image = mirrored(image, false);
            break;
        case TitleEffectKind::Unknown:
            // The element keeps rendering as if the effect were absent. The
            // package loader logs the type once; repeating it per frame would
            // flood the log on a static title.
            break;
        }
    }
    return image;
}

qint64 titleEffectPassCount() { return gEffectPasses; }

void resetTitleEffectPassCount() { gEffectPasses = 0; }

} // namespace mixvera::ui
