#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QPointF>
#include <QString>
#include <QVector>

namespace mixvera::ui {

/// The effect kinds a GT package can attach to a visual element through its
/// `<Element>.Effects` block. Shadow and Skew are what the installed GT corpus
/// actually uses; Blur and Glow are offered because a director expects them,
/// and unknown kinds render their subtree unchanged rather than blanking it.
enum class TitleEffectKind {
    Shadow,
    Glow,
    Blur,
    Skew,
    FlipX,
    FlipY,
    Unknown,
};

struct TitleEffect {
    TitleEffectKind kind = TitleEffectKind::Unknown;
    QString type;               ///< the raw Type attribute, for labels and logs
    qreal blur = 0.0;           ///< BlurAmount in design units
    QColor color = QColor(0, 0, 0, 160);
    bool hasColor = false;
    QPointF offset;             ///< Shadow Offset in design units
    bool hasOffset = false;
    QPointF skewDegrees;        ///< Skew Angle, "x,y" degrees
};

/// Parses one `<Effect …/>` element from its attribute map. Attribute names are
/// case sensitive and match the GT schema: Type, BlurAmount, Color, Offset,
/// Angle, Mode.
TitleEffect titleEffectFromAttributes(const QHash<QString, QString>& attributes);

/// Parses a serialised effect list such as "Shadow:3:#8C000000:5,5;Skew:25,0".
/// Used for per-element overrides stored in input parameters.
QVector<TitleEffect> titleEffectsFromString(const QString& value);

/// Serialises an effect list back to the form above, so overrides survive a
/// project round trip.
QString titleEffectsToString(const QVector<TitleEffect>& effects);

/// Stable cache key for a list of effects.
QString titleEffectSignature(const QVector<TitleEffect>& effects);

/// Translated label for the effect editor, e.g. "Shadow".
QString titleEffectLabel(const TitleEffect& effect);

/// How far an effect can paint outside the element's own bounds, in design
/// units. Skew is excluded because it depends on the element height.
qreal titleEffectMargin(const QVector<TitleEffect>& effects);

/// Applies effects in list order to a premultiplied image and returns an image
/// of the same size. `scale` is the canvas-to-design ratio, so blur radii stay
/// proportional when a 1920-wide design is rendered into a 960-wide tile.
QImage applyTitleEffects(const QImage& source, const QVector<TitleEffect>& effects,
    qreal scale = 1.0);

/// Number of convolution / shear passes executed since the last reset. Tests
/// use it to prove that a static title computes its effects once.
qint64 titleEffectPassCount();
void resetTitleEffectPassCount();

} // namespace mixvera::ui
