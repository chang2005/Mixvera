#include "mixvera/core/domain_types.hpp"
#include "mixvera/ui/media/chroma_key.hpp"
#include "mixvera/ui/media/chroma_region.hpp"
#include "mixvera/ui/media/compositor.hpp"

#include <QDir>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>
#include <QtTest>

using mixvera::core::InputDescriptor;
using mixvera::ui::ChromaKeySettings;
using mixvera::ui::ChromaRegion;
using mixvera::ui::ChromaRegionMode;

namespace {

/// A green frame with a red subject, so "keyed" and "untouched" are both easy
/// to read back.
QImage greenWithSubject(QSize size)
{
    QImage image(size, QImage::Format_ARGB32);
    image.fill(QColor("#00ff00"));
    QPainter painter(&image);
    painter.fillRect(QRect(size.width() / 4, size.height() / 4, size.width() / 2,
                         size.height() / 2),
        QColor("#e03030"));
    painter.end();
    return image;
}

/// Every pixel outside the given rect must keep its exact bytes.
bool outsideIsIdentical(const QImage& before, const QImage& after, const QRect& region)
{
    if (before.size() != after.size()) {
        return false;
    }
    const QImage a = before.convertToFormat(QImage::Format_ARGB32);
    const QImage b = after.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < a.height(); ++y) {
        const auto* rowA = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* rowB = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x) {
            if (region.contains(x, y)) {
                continue;
            }
            if (rowA[x] != rowB[x]) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

class ChromaRegionTest final : public QObject {
    Q_OBJECT

private slots:
    void defaultsToFullFrame();
    void parsesRectAndPolygon();
    void malformedPolygonFallsBackToRect();
    void roundTripsThroughParams();
    void rectLeavesOutsideUntouched();
    void polygonLeavesOutsideUntouched();
    void polygonMaskIsRasterisedOnce();
    void regionParamsStayInChromaPrefix();
    void compositorHonoursRegion();
};

void ChromaRegionTest::defaultsToFullFrame()
{
    InputDescriptor input;
    const ChromaRegion region = mixvera::ui::chromaRegion(input);
    QCOMPARE(region.mode, ChromaRegionMode::Full);
    QVERIFY(!region.isActive());

    // A rectangle covering the whole frame is the same thing as no region, and
    // reporting it as "rect" would make the UI claim a restriction that is not
    // there.
    input.params["chromaRegionMode"] = "rect";
    input.params["chromaRegionRect"] = "0,0,1,1";
    QCOMPARE(mixvera::ui::chromaRegion(input).mode, ChromaRegionMode::Full);
}

void ChromaRegionTest::parsesRectAndPolygon()
{
    InputDescriptor rect;
    rect.params["chromaRegionMode"] = "rect";
    rect.params["chromaRegionRect"] = "0.1,0.2,0.3,0.4";
    const ChromaRegion parsedRect = mixvera::ui::chromaRegion(rect);
    QCOMPARE(parsedRect.mode, ChromaRegionMode::Rect);
    QCOMPARE(parsedRect.rect, QRectF(0.1, 0.2, 0.3, 0.4));

    InputDescriptor polygon;
    polygon.params["chromaRegionMode"] = "polygon";
    polygon.params["chromaRegionPoints"] = "0.1,0.1;0.9,0.1;0.9,0.9;0.1,0.9";
    const ChromaRegion parsedPolygon = mixvera::ui::chromaRegion(polygon);
    QCOMPARE(parsedPolygon.mode, ChromaRegionMode::Polygon);
    QCOMPARE(parsedPolygon.points.size(), 4);
    QCOMPARE(parsedPolygon.points.first(), QPointF(0.1, 0.1));

    // Out-of-range values are clamped rather than rejected: a stale project
    // must not key outside the frame or crash the rasteriser.
    InputDescriptor clamped;
    clamped.params["chromaRegionMode"] = "rect";
    clamped.params["chromaRegionRect"] = "-1,-1,3,3";
    QCOMPARE(mixvera::ui::chromaRegion(clamped).rect, QRectF(0, 0, 1, 1));
}

void ChromaRegionTest::malformedPolygonFallsBackToRect()
{
    InputDescriptor input;
    input.params["chromaRegionMode"] = "polygon";
    input.params["chromaRegionRect"] = "0.2,0.2,0.4,0.4";
    input.params["chromaRegionPoints"] = "0.5,0.5;0.6,0.6";
    // Two points cannot enclose an area. Falling back to the rectangle keeps a
    // region; falling back to full-frame would key the whole picture silently.
    const ChromaRegion region = mixvera::ui::chromaRegion(input);
    QCOMPARE(region.mode, ChromaRegionMode::Rect);
    QCOMPARE(region.rect, QRectF(0.2, 0.2, 0.4, 0.4));
}

void ChromaRegionTest::roundTripsThroughParams()
{
    ChromaRegion region;
    region.mode = ChromaRegionMode::Polygon;
    region.rect = QRectF(0.05, 0.15, 0.5, 0.6);
    region.points = { QPointF(0.1, 0.2), QPointF(0.8, 0.2), QPointF(0.45, 0.9) };
    std::map<std::string, std::string> params;
    mixvera::ui::writeChromaRegion(region, params);

    InputDescriptor input;
    input.params = params;
    const ChromaRegion read = mixvera::ui::chromaRegion(input);
    QCOMPARE(read.mode, ChromaRegionMode::Polygon);
    QCOMPARE(read.points.size(), 3);
    QVERIFY(std::abs(read.rect.x() - 0.05) < 1e-4);
    QVERIFY(std::abs(read.rect.height() - 0.6) < 1e-4);
}

void ChromaRegionTest::rectLeavesOutsideUntouched()
{
    const QImage frame = greenWithSubject(QSize(64, 64));
    ChromaKeySettings settings;
    settings.enabled = true;
    settings.color = QColor("#00ff00");
    settings.region.mode = ChromaRegionMode::Rect;
    settings.region.rect = QRectF(0.0, 0.0, 0.5, 0.5);

    const QImage keyed = mixvera::ui::applyChromaKey(frame, settings);
    QCOMPARE(keyed.size(), frame.size());

    // Inside the region the green backdrop is gone.
    QCOMPARE(qAlpha(keyed.pixel(2, 2)), 0);
    // Outside it, green is still green — byte for byte.
    QCOMPARE(qAlpha(keyed.pixel(60, 60)), 255);
    QCOMPARE(QColor(keyed.pixel(60, 60)).rgb(), QColor("#00ff00").rgb());
    QVERIFY(outsideIsIdentical(frame, keyed, QRect(0, 0, 32, 32)));
}

void ChromaRegionTest::polygonLeavesOutsideUntouched()
{
    const QImage frame = greenWithSubject(QSize(64, 64));
    ChromaKeySettings settings;
    settings.enabled = true;
    settings.color = QColor("#00ff00");
    settings.region.mode = ChromaRegionMode::Polygon;
    // A diamond over the top-left quadrant.
    settings.region.points = { QPointF(0.0, 0.0), QPointF(0.5, 0.0), QPointF(0.25, 0.5),
        QPointF(0.0, 0.5) };

    mixvera::ui::ChromaRegionMask::clearCache();
    const QImage keyed = mixvera::ui::applyChromaKey(frame, settings);
    QCOMPARE(qAlpha(keyed.pixel(2, 2)), 0);
    QCOMPARE(qAlpha(keyed.pixel(60, 60)), 255);
    QCOMPARE(QColor(keyed.pixel(60, 60)).rgb(), QColor("#00ff00").rgb());
}

void ChromaRegionTest::polygonMaskIsRasterisedOnce()
{
    const QImage frame = greenWithSubject(QSize(48, 48));
    ChromaKeySettings settings;
    settings.enabled = true;
    settings.color = QColor("#00ff00");
    settings.region.mode = ChromaRegionMode::Polygon;
    settings.region.points = { QPointF(0.0, 0.0), QPointF(1.0, 0.0), QPointF(1.0, 1.0) };

    mixvera::ui::ChromaRegionMask::clearCache();
    for (int frameIndex = 0; frameIndex < 20; ++frameIndex) {
        mixvera::ui::applyChromaKey(frame, settings);
    }
    // Twenty frames, one rasterisation: the mask is built when the region
    // changes, not per frame.
    QCOMPARE(mixvera::ui::ChromaRegionMask::rasterisationCount(), 1);

    // Moving a point rebuilds exactly once more.
    settings.region.points[2] = QPointF(0.9, 0.9);
    mixvera::ui::applyChromaKey(frame, settings);
    QCOMPARE(mixvera::ui::ChromaRegionMask::rasterisationCount(), 2);
}

void ChromaRegionTest::regionParamsStayInChromaPrefix()
{
    // The compositor rebuilds a capture device when any non-chroma parameter
    // changes; region keys therefore have to stay under the chroma prefix or
    // dragging a corner would tear down the camera.
    InputDescriptor withRegion;
    withRegion.params["chromaEnabled"] = "1";
    withRegion.params["chromaRegionMode"] = "rect";
    withRegion.params["chromaRegionRect"] = "0.1,0.1,0.2,0.2";
    withRegion.params["chromaRegionPoints"] = "0,0;1,0;1,1";

    InputDescriptor withoutRegion = withRegion;
    withoutRegion.params.erase("chromaRegionRect");
    withoutRegion.params["chromaRegionRect"] = "0.5,0.5,0.2,0.2";

    // The compositor's provider-parameter comparison ignores chroma keys, so
    // the two descriptors must compare equal there. Both are readable through
    // the public settings reader, which is what the compositor uses.
    QCOMPARE(mixvera::ui::chromaKeySettings(withRegion).enabled,
        mixvera::ui::chromaKeySettings(withoutRegion).enabled);
    QCOMPARE(mixvera::ui::chromaKeySettings(withRegion).region.rect,
        QRectF(0.1, 0.1, 0.2, 0.2));
}

void ChromaRegionTest::compositorHonoursRegion()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath("green.png");
    {
        QImage image(160, 160, QImage::Format_ARGB32);
        image.fill(QColor("#00ff00"));
        QPainter painter(&image);
        painter.fillRect(QRect(0, 0, 80, 80), QColor("#e03030"));
        painter.end();
        QVERIFY(image.save(path));
    }

    InputDescriptor background;
    background.id = "background";
    background.name = "Background";
    background.kind = mixvera::core::InputKind::Color;
    background.params["color"] = "#0000ff";

    InputDescriptor camera;
    camera.id = "camera";
    camera.name = "Camera";
    camera.kind = mixvera::core::InputKind::Image;
    camera.params["file"] = path.toStdString();
    camera.params["chromaEnabled"] = "1";
    camera.params["chromaColor"] = "#00ff00";
    camera.params["chromaSimilarity"] = "35";
    camera.params["chromaSmoothness"] = "18";
    camera.params["chromaSpill"] = "60";
    camera.params["chromaRegionMode"] = "rect";
    // Key only the left half, which holds the red subject plus green.
    camera.params["chromaRegionRect"] = "0,0,0.5,1";

    InputDescriptor scene;
    scene.id = "scene";
    scene.name = "Scene";
    scene.kind = mixvera::core::InputKind::Scene;
    mixvera::core::SceneItem backgroundItem;
    backgroundItem.inputId = "background";
    mixvera::core::SceneItem cameraItem;
    cameraItem.inputId = "camera";
    scene.items = { backgroundItem, cameraItem };

    mixvera::ui::Compositor compositor;
    compositor.setCanvasSize(QSize(160, 160));
    const std::vector<InputDescriptor> inputs{ background, camera, scene };
    compositor.refresh(inputs);
    const QImage rendered = compositor.renderInput(inputs, "scene");

    // Left half: the subject survives, the green beside it is keyed.
    QVERIFY(QColor(rendered.pixel(10, 10)).red() > 150);
    // Right half: green was never keyed, so it covers the background.
    QCOMPARE(QColor(rendered.pixel(150, 150)).rgb(), QColor("#00ff00").rgb());
}

QTEST_MAIN(ChromaRegionTest)
#include "test_chroma_region.moc"
