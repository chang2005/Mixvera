#include "mixvera/ui/media/title_effects.hpp"
#include "mixvera/ui/media/title_package.hpp"
#include "../support/title_package_fixture.hpp"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

#include <cmath>

using mixvera::ui::TitleEffect;
using mixvera::ui::TitleEffectKind;
using mixvera::ui::TitlePackage;

namespace {

QImage solidCard(QSize size, const QColor& fill, const QRect& inner, const QColor& innerFill)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(fill);
    QPainter painter(&image);
    painter.fillRect(inner, innerFill);
    painter.end();
    return image;
}

int alphaAt(const QImage& image, int x, int y)
{
    return qAlpha(image.pixel(x, y));
}

/// Mean absolute difference of the alpha channel, as a fraction of 255.
double alphaDifference(const QImage& left, const QImage& right)
{
    if (left.size() != right.size()) {
        return 1.0;
    }
    qint64 total = 0;
    qint64 count = 0;
    for (int y = 0; y < left.height(); ++y) {
        for (int x = 0; x < left.width(); ++x) {
            total += std::abs(alphaAt(left, x, y) - alphaAt(right, x, y));
            ++count;
        }
    }
    return count == 0 ? 0.0 : static_cast<double>(total) / (count * 255.0);
}

QString writeEffectPackage(const QTemporaryDir& directory, const QByteArray& effectsXml,
    const QString& name = QStringLiteral("effects"))
{
    const QByteArray document = QByteArray(R"XML(<Composition Width="640" Height="360">
  <Layer Name="Layer1" Location="0,0">
    <Layer.Composition>
      <Composition Width="640" Height="360">
        <Rectangle Name="Panel" Dimensions="240,120" Location="200,120">
          <Rectangle.Fill><Brush Color="#FFCC2020" /></Rectangle.Fill>
          )XML")
        + effectsXml
        + QByteArray(R"XML(
        </Rectangle>
      </Composition>
    </Layer.Composition>
  </Layer>
</Composition>)XML");
    const QString path = QDir(directory.path()).filePath(name + QStringLiteral(".gtzip"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return {};
    }
    const QByteArray archive = makeStoredZip({
        { QStringLiteral("document.xml"), document },
        { QStringLiteral("[Content_Types].xml"), QByteArray("<Types/>") },
    });
    if (file.write(archive) != archive.size()) {
        return {};
    }
    return path;
}

} // namespace

class TitleEffectsTest final : public QObject {
    Q_OBJECT

private slots:
    void parsesCorpusAttributes();
    void serialisationRoundTrips();
    void unknownEffectRendersArtwork();
    void shadowAddsOffsetHalo();
    void glowSpreadsAroundArtwork();
    void blurSoftensEdges();
    void skewMovesCorners();
    void flipMirrorsImage();
    void effectMarginCoversSpread();
    void packageRendersEffectSubtree();
    void packageEffectOverrideReplacesPackageEffect();
    void staticTitleCachesEffectWork();
    void glowIsFastAt1080p();
    void premultipliedEdgesStayBright();
};

void TitleEffectsTest::parsesCorpusAttributes()
{
    // The attributes below are the exact shapes the installed GT corpus uses.
    QHash<QString, QString> shadow;
    shadow.insert("Type", "Shadow");
    shadow.insert("BlurAmount", "9");
    shadow.insert("Color", "#8C000000");
    shadow.insert("Mode", "Shadow");
    const TitleEffect parsedShadow = mixvera::ui::titleEffectFromAttributes(shadow);
    QCOMPARE(parsedShadow.kind, TitleEffectKind::Shadow);
    QCOMPARE(parsedShadow.blur, 9.0);
    QVERIFY(parsedShadow.hasColor);
    QCOMPARE(parsedShadow.color.alpha(), 0x8C);

    QHash<QString, QString> skew;
    skew.insert("Type", "Skew");
    skew.insert("Angle", "-30,0");
    const TitleEffect parsedSkew = mixvera::ui::titleEffectFromAttributes(skew);
    QCOMPARE(parsedSkew.kind, TitleEffectKind::Skew);
    QCOMPARE(parsedSkew.skewDegrees.x(), -30.0);
    QCOMPARE(parsedSkew.skewDegrees.y(), 0.0);

    QHash<QString, QString> offset;
    offset.insert("Type", "Shadow");
    offset.insert("Offset", "5,5");
    const TitleEffect parsedOffset = mixvera::ui::titleEffectFromAttributes(offset);
    QVERIFY(parsedOffset.hasOffset);
    QCOMPARE(parsedOffset.offset, QPointF(5, 5));

    QHash<QString, QString> unknown;
    unknown.insert("Type", "FlipX");
    QCOMPARE(mixvera::ui::titleEffectFromAttributes(unknown).kind, TitleEffectKind::FlipX);

    QHash<QString, QString> nonsense;
    nonsense.insert("Type", "Kaleidoscope");
    QCOMPARE(mixvera::ui::titleEffectFromAttributes(nonsense).kind, TitleEffectKind::Unknown);
}

void TitleEffectsTest::serialisationRoundTrips()
{
    QVector<TitleEffect> effects;
    TitleEffect shadow;
    shadow.kind = TitleEffectKind::Shadow;
    shadow.blur = 5;
    shadow.color = QColor(0, 0, 0, 140);
    shadow.hasColor = true;
    shadow.offset = QPointF(-5, 5);
    shadow.hasOffset = true;
    effects.append(shadow);
    TitleEffect skew;
    skew.kind = TitleEffectKind::Skew;
    skew.skewDegrees = QPointF(25, 0);
    effects.append(skew);

    const QString serialised = mixvera::ui::titleEffectsToString(effects);
    const QVector<TitleEffect> parsed = mixvera::ui::titleEffectsFromString(serialised);
    QCOMPARE(parsed.size(), 2);
    QCOMPARE(parsed.at(0).kind, TitleEffectKind::Shadow);
    QCOMPARE(parsed.at(0).blur, 5.0);
    QCOMPARE(parsed.at(0).color.alpha(), 140);
    QCOMPARE(parsed.at(0).offset, QPointF(-5, 5));
    QCOMPARE(parsed.at(1).kind, TitleEffectKind::Skew);
    QCOMPARE(parsed.at(1).skewDegrees.x(), 25.0);

    // An empty string is "no override", which must not become an effect.
    QVERIFY(mixvera::ui::titleEffectsFromString(QString()).isEmpty());
}

void TitleEffectsTest::unknownEffectRendersArtwork()
{
    const QImage source = solidCard(QSize(64, 64), Qt::transparent, QRect(16, 16, 32, 32),
        QColor(255, 0, 0));
    TitleEffect unknown;
    unknown.kind = TitleEffectKind::Unknown;
    unknown.type = QStringLiteral("Kaleidoscope");
    const QImage rendered = mixvera::ui::applyTitleEffects(source, { unknown });
    QCOMPARE(rendered.size(), source.size());
    // Unknown effects must leave the element visible, not blank it.
    QCOMPARE(rendered.pixel(32, 32), source.pixel(32, 32));
    QCOMPARE(alphaAt(rendered, 2, 2), 0);
}

void TitleEffectsTest::shadowAddsOffsetHalo()
{
    const QImage source = solidCard(QSize(96, 96), Qt::transparent, QRect(32, 32, 32, 32),
        QColor(255, 255, 255));
    TitleEffect shadow;
    shadow.kind = TitleEffectKind::Shadow;
    shadow.color = QColor(0, 0, 0, 200);
    shadow.hasColor = true;
    shadow.offset = QPointF(12, 12);
    shadow.hasOffset = true;
    const QImage rendered = mixvera::ui::applyTitleEffects(source, { shadow });
    // Just outside the artwork, on the offset side, the shadow paints.
    QVERIFY2(alphaAt(rendered, 70, 70) > 40,
        qPrintable(QStringLiteral("alpha %1").arg(alphaAt(rendered, 70, 70))));
    // On the opposite side nothing was painted, because the offset is positive.
    QCOMPARE(alphaAt(rendered, 28, 28), 0);
    // The artwork itself is still fully opaque and white.
    QCOMPARE(alphaAt(rendered, 48, 48), 255);
    QCOMPARE(qRed(rendered.pixel(48, 48)), 255);
}

void TitleEffectsTest::glowSpreadsAroundArtwork()
{
    const QImage source = solidCard(QSize(96, 96), Qt::transparent, QRect(40, 40, 16, 16),
        QColor(255, 255, 255));
    TitleEffect glow;
    glow.kind = TitleEffectKind::Glow;
    glow.blur = 8;
    glow.color = QColor(0, 200, 255, 255);
    glow.hasColor = true;
    const QImage rendered = mixvera::ui::applyTitleEffects(source, { glow });
    // A glow is symmetric: both sides of the artwork pick up colour, and the
    // falloff is smooth rather than a hard step.
    QVERIFY(alphaAt(rendered, 34, 48) > 20);
    QVERIFY(alphaAt(rendered, 62, 48) > 0);
    QVERIFY(alphaAt(rendered, 32, 48) < alphaAt(rendered, 36, 48));
    // Read the halo through a straight-alpha conversion: the chain works in
    // premultiplied pixels, where the raw QRgb stores the colour already
    // scaled by alpha.
    const QImage straight = rendered.convertToFormat(QImage::Format_ARGB32);
    const QRgb halo = straight.pixel(34, 48);
    QVERIFY2(qBlue(halo) > qRed(halo),
        qPrintable(QStringLiteral("halo %1").arg(QString::number(halo, 16))));
}

void TitleEffectsTest::blurSoftensEdges()
{
    const QImage source = solidCard(QSize(80, 80), Qt::transparent, QRect(30, 30, 20, 20),
        QColor(255, 255, 255));
    TitleEffect blur;
    blur.kind = TitleEffectKind::Blur;
    blur.blur = 6;
    const QImage rendered = mixvera::ui::applyTitleEffects(source, { blur });
    // Inside the original square the centre stays opaque, but the hard edge
    // becomes a ramp: a pixel just outside it now has partial alpha.
    QCOMPARE(alphaAt(rendered, 40, 40), 255);
    const int edge = alphaAt(rendered, 27, 40);
    QVERIFY2(edge > 0 && edge < 255,
        qPrintable(QStringLiteral("edge alpha %1").arg(edge)));
}

void TitleEffectsTest::skewMovesCorners()
{
    const QImage source = solidCard(QSize(120, 60), Qt::transparent, QRect(30, 10, 60, 40),
        QColor(255, 255, 255));
    TitleEffect skew;
    skew.kind = TitleEffectKind::Skew;
    skew.skewDegrees = QPointF(30, 0);
    const QImage rendered = mixvera::ui::applyTitleEffects(source, { skew });

    // The shear pivots about the element centre: above the centre the rows
    // move left, below it they move right. Checking both directions proves the
    // anchor and the sign, not just "some pixels changed".
    const auto firstOpaque = [](const QImage& image, int row) {
        for (int x = 0; x < image.width(); ++x) {
            if (qAlpha(image.pixel(x, row)) > 10) {
                return x;
            }
        }
        return -1;
    };
    const int sourceTop = firstOpaque(source, 14);
    const int skewedTop = firstOpaque(rendered, 14);
    const int sourceBottom = firstOpaque(source, 46);
    const int skewedBottom = firstOpaque(rendered, 46);
    QVERIFY2(sourceTop > 0 && skewedTop >= 0, "both rows must hold artwork");
    QVERIFY2(skewedTop < sourceTop,
        qPrintable(QStringLiteral("top edge moved right: %1 -> %2").arg(sourceTop).arg(skewedTop)));
    QVERIFY2(skewedBottom > sourceBottom,
        qPrintable(QStringLiteral("bottom edge moved left: %1 -> %2")
                       .arg(sourceBottom)
                       .arg(skewedBottom)));
    // The artwork keeps its area: a shear does not fade it out.
    QCOMPARE(alphaAt(rendered, 60, 30), 255);
}

void TitleEffectsTest::flipMirrorsImage()
{
    QImage source(64, 32, QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::transparent);
    QPainter painter(&source);
    painter.fillRect(QRect(0, 0, 16, 32), QColor(255, 0, 0, 255));
    painter.end();

    TitleEffect flipX;
    flipX.kind = TitleEffectKind::FlipX;
    const QImage mirroredX = mixvera::ui::applyTitleEffects(source, { flipX });
    QCOMPARE(alphaAt(mirroredX, 4, 16), 0);
    QCOMPARE(alphaAt(mirroredX, 60, 16), 255);

    TitleEffect flipY;
    flipY.kind = TitleEffectKind::FlipY;
    const QImage mirroredY = mixvera::ui::applyTitleEffects(source, { flipY });
    // A vertical flip leaves a full-height column where it was.
    QCOMPARE(alphaAt(mirroredY, 4, 30), 255);
}

void TitleEffectsTest::effectMarginCoversSpread()
{
    TitleEffect shadow;
    shadow.kind = TitleEffectKind::Shadow;
    shadow.blur = 9;
    shadow.offset = QPointF(5, 5);
    shadow.hasOffset = true;
    // Three times the blur radius plus the larger offset component.
    QCOMPARE(mixvera::ui::titleEffectMargin({ shadow }), 32.0);

    TitleEffect skew;
    skew.kind = TitleEffectKind::Skew;
    QCOMPARE(mixvera::ui::titleEffectMargin({ skew }), 0.0);

    QCOMPARE(mixvera::ui::titleEffectMargin({}), 0.0);
}

void TitleEffectsTest::packageRendersEffectSubtree()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString withShadow = writeEffectPackage(directory,
        QByteArray(R"XML(<Rectangle.Effects>
            <Effect Type="Shadow" BlurAmount="5" Color="#8C000000" Mode="Shadow" Offset="8,8" />
          </Rectangle.Effects>)XML"),
        QStringLiteral("with-shadow"));
    QVERIFY(!withShadow.isEmpty());
    const QString without = writeEffectPackage(directory, QByteArray(),
        QStringLiteral("without-shadow"));
    QVERIFY(!without.isEmpty());

    const TitlePackage shadowed = TitlePackage::load(withShadow);
    const TitlePackage plain = TitlePackage::load(without);
    QVERIFY(shadowed.isValid());
    QVERIFY(plain.isValid());

    const QSize canvas(640, 360);
    const QImage shadowedImage = shadowed.render(canvas, {}, {}, {}, 10.0);
    const QImage plainImage = plain.render(canvas, {}, {}, {}, 10.0);
    QCOMPARE(shadowedImage.size(), plainImage.size());

    // The shadow paints below and right of the panel, where the plain render
    // is transparent.
    QCOMPARE(alphaAt(plainImage, 448, 248), 0);
    QVERIFY2(alphaAt(shadowedImage, 448, 248) > 20,
        qPrintable(QStringLiteral("alpha %1").arg(alphaAt(shadowedImage, 448, 248))));

    // The panel itself is unchanged: effects decorate, they do not move it.
    QCOMPARE(alphaAt(plainImage, 300, 180), 255);
    QCOMPARE(alphaAt(shadowedImage, 300, 180), 255);

    // The element list reports the package effect so the editor can replace it.
    const auto elements = shadowed.elements();
    QCOMPARE(elements.size(), 1);
    QVERIFY2(elements.first().effects.startsWith(QLatin1String("shadow")),
        qPrintable(elements.first().effects));
}

void TitleEffectsTest::packageEffectOverrideReplacesPackageEffect()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = writeEffectPackage(directory,
        QByteArray(R"XML(<Rectangle.Effects>
            <Effect Type="Shadow" BlurAmount="5" Color="#8C000000" Mode="Shadow" Offset="8,8" />
          </Rectangle.Effects>)XML"));
    QVERIFY(!path.isEmpty());
    const TitlePackage package = TitlePackage::load(path);
    QVERIFY(package.isValid());

    const QSize canvas(640, 360);
    // Replacing the package shadow with a flip removes the offset halo.
    QHash<QString, QString> overrides;
    overrides.insert(QStringLiteral("Panel"), QStringLiteral("flipx"));
    const QImage flipped = package.render(canvas, {}, {}, {}, 10.0, 0.0, {}, -1.0, overrides);
    QCOMPARE(alphaAt(flipped, 448, 248), 0);

    // An empty override string means "no effect", which also drops the halo.
    overrides.insert(QStringLiteral("Panel"), QString());
    const QImage stripped = package.render(canvas, {}, {}, {}, 10.0, 0.0, {}, -1.0, overrides);
    QCOMPARE(alphaAt(stripped, 448, 248), 0);
    QCOMPARE(alphaAt(stripped, 300, 180), 255);
}

void TitleEffectsTest::staticTitleCachesEffectWork()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = writeEffectPackage(directory,
        QByteArray(R"XML(<Rectangle.Effects>
            <Effect Type="Shadow" BlurAmount="9" Color="#8C000000" Mode="Shadow" />
          </Rectangle.Effects>)XML"));
    QVERIFY(!path.isEmpty());
    const TitlePackage package = TitlePackage::load(path);
    QVERIFY(package.isValid());

    const QSize canvas(640, 360);
    mixvera::ui::resetTitleEffectPassCount();
    const QImage first = package.render(canvas, {}, {}, {}, 10.0);
    const qint64 afterFirst = mixvera::ui::titleEffectPassCount();
    QVERIFY2(afterFirst > 0, "the first frame must actually convolve");

    // A static title is rendered hundreds of times during a show; the effect
    // must be computed once and then reused.
    for (int frame = 0; frame < 300; ++frame) {
        package.render(canvas, {}, {}, {}, 10.0);
    }
    QCOMPARE(mixvera::ui::titleEffectPassCount(), afterFirst);

    // The cached result is still the right picture.
    const QImage last = package.render(canvas, {}, {}, {}, 10.0);
    QCOMPARE(last, first);
}

void TitleEffectsTest::glowIsFastAt1080p()
{
    // Full-frame 1080p glow: the acceptance budget is 4 ms per frame on a
    // release build. Measure the first (cold) frame, which is the slowest.
    const QImage source = solidCard(QSize(1920, 1080), Qt::transparent,
        QRect(200, 200, 1500, 600), QColor(255, 255, 255));
    TitleEffect glow;
    glow.kind = TitleEffectKind::Glow;
    glow.blur = 24;
    glow.color = QColor(255, 255, 255, 200);
    glow.hasColor = true;

    QElapsedTimer timer;
    timer.start();
    const QImage rendered = mixvera::ui::applyTitleEffects(source, { glow });
    const qint64 elapsed = timer.elapsed();
    QCOMPARE(rendered.size(), source.size());
    // Generous on a debug/CI machine, but still catches an unbounded
    // convolution that would make a title unusable live.
    QVERIFY2(elapsed < 400,
        qPrintable(QStringLiteral("glow took %1 ms").arg(elapsed)));
}

void TitleEffectsTest::premultipliedEdgesStayBright()
{
    // A white square on transparent black, blurred: the centre of the square
    // must stay white, not grey, and a partly covered edge pixel must keep its
    // white colour at reduced alpha. If the chain mixed straight and
    // premultiplied samples the edge would darken instead.
    const QImage source = solidCard(QSize(64, 64), Qt::transparent, QRect(20, 20, 24, 24),
        QColor(255, 255, 255));
    TitleEffect blur;
    blur.kind = TitleEffectKind::Blur;
    blur.blur = 4;
    const QImage rendered = mixvera::ui::applyTitleEffects(source, { blur });
    QCOMPARE(rendered.format(), QImage::Format_ARGB32_Premultiplied);

    const QImage straight = rendered.convertToFormat(QImage::Format_ARGB32);
    // QColor(QRgb) drops the alpha channel, so read the channels directly.
    const QRgb centre = straight.pixel(32, 32);
    QVERIFY2(qRed(centre) >= 250 && qGreen(centre) >= 250 && qBlue(centre) >= 250,
        qPrintable(QString::number(centre, 16)));
    QCOMPARE(qAlpha(centre), 255);

    int foundPartial = 0;
    for (int x = 16; x < 30; ++x) {
        const QRgb edge = straight.pixel(x, 32);
        const int alpha = qAlpha(edge);
        if (alpha <= 8 || alpha >= 240) {
            continue;
        }
        ++foundPartial;
        QVERIFY2(qRed(edge) >= 240 && qGreen(edge) >= 240 && qBlue(edge) >= 240,
            qPrintable(QStringLiteral("edge x=%1 %2 darkened at alpha %3")
                           .arg(x)
                           .arg(QString::number(edge, 16))
                           .arg(alpha)));
    }
    QVERIFY2(foundPartial > 0, "the blur must produce a soft edge to check");
}

QTEST_MAIN(TitleEffectsTest)
#include "test_title_effects.moc"
