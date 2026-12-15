#include "mixvera/core/domain_types.hpp"
#include "mixvera/core/event_bus.hpp"
#include "mixvera/services/input_service.hpp"
#include "mixvera/services/switcher_service.hpp"
#include "mixvera/services/transition_service.hpp"
#include "mixvera/ui/media/stinger_transition.hpp"

#include <QImage>
#include <QPainter>
#include <QtTest>

#include <cmath>
#include <vector>

using mixvera::core::StingerAudioMode;
using mixvera::core::StingerSlot;
using mixvera::ui::StingerPlayer;
using mixvera::ui::keyStingerOnBlack;
using mixvera::ui::stingerCutReached;

namespace {

/// One RGBA frame: an opaque white field whose alpha ramps across the width,
/// so a binarised or dropped alpha channel is obvious.
QByteArray alphaRampFrame(int width, int height)
{
    QByteArray data(static_cast<qsizetype>(width) * height * 4, '\0');
    auto* pixels = reinterpret_cast<uchar*>(data.data());
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const qsizetype offset = (static_cast<qsizetype>(y) * width + x) * 4;
            const int value = 40 + (x * 215) / std::max(1, width - 1);
            pixels[offset + 0] = 255;
            pixels[offset + 1] = 255;
            pixels[offset + 2] = 255;
            pixels[offset + 3] = static_cast<uchar>(value);
        }
    }
    return data;
}

} // namespace

class StingerTransitionTest : public QObject {
    Q_OBJECT

private slots:
    void cutPointOfZeroMeansHalfWay();
    void cutPointClampsToTheClip();
    void blackBackgroundBecomesTransparent();
    void keyingKeepsASoftEdge();
    void playerReturnsFramesByIndex();
    void playerKeepsAlphaInsteadOfBinarising();
    void cutLandsWithinOneFrameAtEveryRate();
    void audioModeKeysRoundTrip();
};

void StingerTransitionTest::cutPointOfZeroMeansHalfWay()
{
    QVERIFY(!stingerCutReached(499, 0, 1000));
    QVERIFY(stingerCutReached(500, 0, 1000));
    QVERIFY(stingerCutReached(1500, 0, 1000));
}

void StingerTransitionTest::cutPointClampsToTheClip()
{
    QVERIFY(!stingerCutReached(199, 200, 1000));
    QVERIFY(stingerCutReached(200, 200, 1000));
    // A cut point past the end fires at the end, never later.
    QVERIFY(!stingerCutReached(999, 5000, 1000));
    QVERIFY(stingerCutReached(1000, 5000, 1000));
}

void StingerTransitionTest::blackBackgroundBecomesTransparent()
{
    QImage frame(16, 16, QImage::Format_ARGB32);
    frame.fill(QColor(0, 0, 0));
    QPainter painter(&frame);
    painter.fillRect(QRect(4, 4, 8, 8), QColor(240, 240, 240));
    painter.end();

    const QImage keyed = keyStingerOnBlack(frame);
    QCOMPARE(keyed.pixelColor(0, 0).alpha(), 0);
    QCOMPARE(keyed.pixelColor(8, 8).alpha(), 255);
}

void StingerTransitionTest::keyingKeepsASoftEdge()
{
    // A mid grey is above the black threshold but inside the ramp, so it must
    // come out partially transparent rather than binary.
    QImage frame(8, 8, QImage::Format_ARGB32);
    frame.fill(QColor(32, 32, 32));
    const QImage keyed = keyStingerOnBlack(frame);
    const int alpha = keyed.pixelColor(4, 4).alpha();
    QVERIFY(alpha > 0);
    QVERIFY(alpha < 255);
}

void StingerTransitionTest::playerReturnsFramesByIndex()
{
    // open() sets the frame size before the decoder produces anything, so a
    // missing file still gives a player that accepts fed frames.
    StingerPlayer player;
    player.setAudioMode(StingerAudioMode::Mute);
    QString error;
    QVERIFY(player.open(QStringLiteral("missing-stinger.mov"), QSize(8, 8), 30, &error));
    QVERIFY(player.isOpen());

    // A 30 fps player: frame 0 at 0 ms, frame 1 at 33 ms, frame 2 at 67 ms.
    const int width = 8;
    const int height = 8;
    for (int index = 0; index < 6; ++index) {
        QByteArray frame(static_cast<qsizetype>(width) * height * 4, '\0');
        auto* pixels = reinterpret_cast<uchar*>(frame.data());
        for (qsizetype offset = 0; offset < frame.size(); offset += 4) {
            // Bright and distinct, so the black key does not remove them.
            pixels[offset + 0] = static_cast<uchar>(80 + index * 25);
            pixels[offset + 1] = static_cast<uchar>(255);
            pixels[offset + 2] = static_cast<uchar>(80 + index * 25);
            pixels[offset + 3] = 255;
        }
        player.feed(frame);
    }
    QCOMPARE(player.framesDecoded(), 6);

    // 0 ms and 34 ms are the first two frames; far past the end holds the last.
    const QImage first = player.frameForElapsed(0);
    const QImage second = player.frameForElapsed(34);
    QVERIFY(!first.isNull());
    QVERIFY(!second.isNull());
    QVERIFY(first.pixelColor(4, 4) != second.pixelColor(4, 4));
    QCOMPARE(player.frameForElapsed(10000).pixelColor(4, 4), player.frameForElapsed(200).pixelColor(4, 4));
    player.close();
}

void StingerTransitionTest::playerKeepsAlphaInsteadOfBinarising()
{
    StingerPlayer player;
    QString error;
    const int width = 32;
    const int height = 8;
    QVERIFY(player.open(QStringLiteral("missing-stinger.mov"), QSize(width, height), 30, &error));

    // The frame carries a real alpha ramp, so the player must detect the alpha
    // channel and leave the ramp alone instead of keying or binarising it.
    player.feed(alphaRampFrame(width, height));
    QCOMPARE(player.framesDecoded(), 1);
    QVERIFY(player.hasAlpha());
    const QImage frame = player.frameForElapsed(0);
    QVERIFY(!frame.isNull());
    QCOMPARE(frame.format(), QImage::Format_ARGB32_Premultiplied);

    // Neither end of the ramp may collapse to 0 or 255.
    const int low = frame.pixelColor(0, 0).alpha();
    const int high = frame.pixelColor(width - 1, 0).alpha();
    QVERIFY2(low > 20 && low < 80, qPrintable(QString::number(low)));
    QVERIFY2(high > 230, qPrintable(QString::number(high)));
    // And a mid point stays strictly between the two.
    const int middle = frame.pixelColor(width / 2, 0).alpha();
    QVERIFY(middle > low && middle < high);
    player.close();
}

void StingerTransitionTest::cutLandsWithinOneFrameAtEveryRate()
{
    // The acceptance figure: at 25, 30, 50 and 60 fps the take lands on the
    // frame at or just after the clip's cut point, never earlier and never
    // more than one frame late.
    for (int fps : {25, 30, 50, 60}) {
        mixvera::core::EventBus bus;
        mixvera::services::InputService inputs(bus);
        mixvera::services::SwitcherService switcher(bus, &inputs);
        mixvera::services::TransitionService transition(bus, &switcher);

        StingerSlot slot;
        slot.path = "stinger.mov";
        slot.cutPointMs = 500;
        slot.durationMs = 1000;
        transition.setStinger(slot);
        transition.setKind(mixvera::core::TransitionKind::Stinger);
        transition.beginTransition();

        const int frameMs = 1000 / fps;
        const int expectedFrame = std::lround(500.0 / frameMs);
        int cutFrame = -1;
        for (int frame = 0; frame <= fps + 2; ++frame) {
            const float position = static_cast<float>(frame * frameMs) / 1000.0F;
            transition.setPosition(std::min(position, 1.0F));
            if (transition.takeCut()) {
                cutFrame = frame;
                break;
            }
        }
        QVERIFY2(cutFrame >= 0, qPrintable(QString("no cut at %1 fps").arg(fps)));
        QVERIFY2(std::abs(cutFrame - expectedFrame) <= 1,
            qPrintable(QString("cut at frame %1, expected %2 at %3 fps")
                           .arg(cutFrame)
                           .arg(expectedFrame)
                           .arg(fps)));
    }
}

void StingerTransitionTest::audioModeKeysRoundTrip()
{
    QCOMPARE(QString::fromLatin1(mixvera::core::stingerAudioModeKey(StingerAudioMode::Mute)),
        QStringLiteral("mute"));
    QCOMPARE(QString::fromLatin1(mixvera::core::stingerAudioModeKey(StingerAudioMode::Clip)),
        QStringLiteral("clip"));
    QCOMPARE(mixvera::core::stingerAudioModeFromKey("clip"), StingerAudioMode::Clip);
    QCOMPARE(mixvera::core::stingerAudioModeFromKey("mute"), StingerAudioMode::Mute);
    QCOMPARE(mixvera::core::stingerAudioModeFromKey("nonsense"), StingerAudioMode::Mute);
}

QTEST_GUILESS_MAIN(StingerTransitionTest)
#include "test_stinger_transition.moc"
