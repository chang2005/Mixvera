#include "mixvera/ui/media/telestrator.hpp"

#include <QImage>
#include <QPainter>
#include <QtTest>

#include <algorithm>
#include <cstring>

using mixvera::ui::Telestrator;
using mixvera::ui::TelestratorTool;

namespace {

QImage greyFrame(int width = 320, int height = 180)
{
    QImage frame(width, height, QImage::Format_ARGB32_Premultiplied);
    frame.fill(QColor(40, 40, 40));
    return frame;
}

bool identical(const QImage& a, const QImage& b)
{
    if (a.size() != b.size() || a.format() != b.format()) {
        return false;
    }
    for (int y = 0; y < a.height(); ++y) {
        if (std::memcmp(a.constScanLine(y), b.constScanLine(y),
                static_cast<size_t>(a.width()) * 4)
            != 0) {
            return false;
        }
    }
    return true;
}

} // namespace

class TelestratorTest : public QObject {
    Q_OBJECT

private slots:
    void strokeStaysInNormalisedCoordinates();
    void composeDrawsAtTheMappedPixel();
    void clearRestoresTheFrameExactly();
    void aClickWithoutMovementLeavesNothing();
    void strokesFadeAndExpire();
    void mappingRejectsTheLetterboxBars();
    void textStrokeSurvivesAResize();
};

void TelestratorTest::strokeStaysInNormalisedCoordinates()
{
    Telestrator telestrator;
    telestrator.beginStroke(QPointF(0.25, 0.5), 0);
    telestrator.extendStroke(QPointF(0.5, 0.5));
    telestrator.extendStroke(QPointF(0.75, 0.5));
    telestrator.endStroke(0);
    QCOMPARE(telestrator.strokeCount(), 1);

    const auto& stroke = telestrator.strokes().front();
    // The points are fractions of the frame, not pixels, so the same stroke
    // draws in the right place at any canvas or monitor size.
    QCOMPARE(stroke.points.first(), QPointF(0.25, 0.5));
    QCOMPARE(stroke.points.last(), QPointF(0.75, 0.5));
}

void TelestratorTest::composeDrawsAtTheMappedPixel()
{
    Telestrator telestrator;
    telestrator.setColour(QColor(255, 0, 0));
    // The pen scales with the frame, so a small canvas needs a wide one to
    // produce a stroke more than a pixel thick.
    telestrator.setWidth(24);
    const QImage frame = greyFrame();
    telestrator.beginStroke(QPointF(0.1, 0.5), 0);
    for (int step = 1; step <= 8; ++step) {
        telestrator.extendStroke(QPointF(0.1 + step * 0.1, 0.5));
    }
    telestrator.endStroke(0);

    const QImage drawn = telestrator.compose(frame, 0);
    // Half way across the frame is on the stroke, and the top edge is not. The
    // pen is thin at this canvas size, so a few rows around the centre are
    // sampled instead of one exact pixel.
    int red = 0;
    for (int offset = -4; offset <= 4; ++offset) {
        red = std::max(red, drawn.pixelColor(frame.width() / 2,
                            frame.height() / 2 + offset)
                                .red());
    }
    QVERIFY2(red > 150, qPrintable(QString::number(red)));
    QCOMPARE(drawn.pixelColor(frame.width() / 2, 4), frame.pixelColor(frame.width() / 2, 4));
}

void TelestratorTest::clearRestoresTheFrameExactly()
{
    Telestrator telestrator;
    const QImage frame = greyFrame();
    telestrator.beginStroke(QPointF(0.2, 0.2), 0);
    telestrator.extendStroke(QPointF(0.8, 0.8));
    telestrator.endStroke(0);
    QVERIFY(!telestrator.empty());

    telestrator.clear();
    QVERIFY(telestrator.empty());
    QVERIFY(identical(telestrator.compose(frame, 0), frame));
}

void TelestratorTest::aClickWithoutMovementLeavesNothing()
{
    Telestrator telestrator;
    telestrator.setTool(TelestratorTool::Rectangle);
    telestrator.beginStroke(QPointF(0.4, 0.4), 0);
    telestrator.endStroke(0);
    QCOMPARE(telestrator.strokeCount(), 0);

    // A free line with one sample is also dropped.
    telestrator.setTool(TelestratorTool::Freehand);
    telestrator.beginStroke(QPointF(0.4, 0.4), 0);
    telestrator.endStroke(0);
    QCOMPARE(telestrator.strokeCount(), 0);
}

void TelestratorTest::strokesFadeAndExpire()
{
    Telestrator telestrator;
    telestrator.setFade(1000, 500);
    const QImage frame = greyFrame();
    telestrator.beginStroke(QPointF(0.1, 0.5), 0);
    telestrator.extendStroke(QPointF(0.9, 0.5));
    telestrator.endStroke(0);

    // Fully visible before the fade starts.
    const QColor early = telestrator.compose(frame, 200).pixelColor(frame.width() / 2,
        frame.height() / 2);
    // Half way through the fade it is dimmer but still there.
    const QColor middle = telestrator.compose(frame, 1250).pixelColor(frame.width() / 2,
        frame.height() / 2);
    QVERIFY(middle.red() < early.red());
    QVERIFY(middle.red() > frame.pixelColor(frame.width() / 2, frame.height() / 2).red());

    // Past the fade the stroke is gone and tick() removes it.
    QVERIFY(identical(telestrator.compose(frame, 2000), frame));
    telestrator.tick(2000);
    QVERIFY(telestrator.empty());
}

void TelestratorTest::mappingRejectsTheLetterboxBars()
{
    // A 16:9 picture inside a taller widget leaves bars top and bottom.
    const QRectF picture(0, 50, 320, 180);
    QPointF normalised;
    QVERIFY(Telestrator::mapToFrame(QPointF(160, 140), picture, &normalised));
    QCOMPARE(normalised, QPointF(0.5, 0.5));
    QVERIFY(!Telestrator::mapToFrame(QPointF(160, 20), picture, &normalised));
    QVERIFY(!Telestrator::mapToFrame(QPointF(400, 140), picture, &normalised));
}

void TelestratorTest::textStrokeSurvivesAResize()
{
    Telestrator telestrator;
    telestrator.addText(QPointF(0.5, 0.5), QStringLiteral("GOAL"), 0);
    QCOMPARE(telestrator.strokeCount(), 1);

    // The same normalised point lands on the same relative place at two sizes.
    for (QSize size : {QSize(320, 180), QSize(640, 360)}) {
        QImage frame(size, QImage::Format_ARGB32_Premultiplied);
        frame.fill(Qt::black);
        const QImage drawn = telestrator.compose(frame, 0);
        QVERIFY(!identical(drawn, frame));
    }
}

QTEST_MAIN(TelestratorTest)
#include "test_telestrator.moc"
