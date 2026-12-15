#include "mixvera/core/project.hpp"
#include "mixvera/ui/media/stream_output.hpp"

#include <QSize>
#include <QStringList>
#include <QtTest>

using mixvera::ui::FrameQueue;
using mixvera::ui::StreamOutput;
using mixvera::ui::StreamProtocol;
using mixvera::ui::streamFormatArguments;
using mixvera::ui::streamProtocol;
using mixvera::ui::streamProtocolName;
using mixvera::ui::streamSupportsCodec;

namespace {

QByteArray frameWithByte(char value, int length = 8)
{
    return QByteArray(length, value);
}

} // namespace

class StreamTargetsTest final : public QObject {
    Q_OBJECT

private slots:
    void protocolComesFromTheScheme();
    void protocolNamesAreShort();
    void codecMatrixRefusesHevcOnPlainRtmp();
    void formatArgumentsFollowTheProtocol();
    void urlCompositionMatchesTheProtocol();
    void queueDropsTheOldestFrame();
    void queueCapacityShrinksByDropping();
    void outputSizeFollowsTheCanvasAspect();
};

void StreamTargetsTest::protocolComesFromTheScheme()
{
    QCOMPARE(streamProtocol(QStringLiteral("rtmp://live.example.com/app")),
        StreamProtocol::Rtmp);
    QCOMPARE(streamProtocol(QStringLiteral("RTMPS://live.example.com/app")),
        StreamProtocol::Rtmp);
    QCOMPARE(streamProtocol(QStringLiteral("srt://relay.example.com:9000")),
        StreamProtocol::Srt);
    QCOMPARE(streamProtocol(QStringLiteral("udp://239.0.0.1:1234")), StreamProtocol::Udp);
    QCOMPARE(streamProtocol(QStringLiteral("rtp://239.0.0.1:5004")), StreamProtocol::Rtp);
    QCOMPARE(streamProtocol(QStringLiteral("rtsp://cam.example.com/stream")),
        StreamProtocol::Rtsp);
    QCOMPARE(streamProtocol(QStringLiteral("http://example.com/live.m3u8")),
        StreamProtocol::Other);
    QCOMPARE(streamProtocol(QString()), StreamProtocol::Other);
    QCOMPARE(streamProtocol(QStringLiteral("not a url")), StreamProtocol::Other);
}

void StreamTargetsTest::protocolNamesAreShort()
{
    QCOMPARE(streamProtocolName(StreamProtocol::Rtmp), QStringLiteral("RTMP"));
    QCOMPARE(streamProtocolName(StreamProtocol::Srt), QStringLiteral("SRT"));
    QCOMPARE(streamProtocolName(StreamProtocol::Udp), QStringLiteral("UDP"));
    QCOMPARE(streamProtocolName(StreamProtocol::Rtp), QStringLiteral("RTP"));
    QCOMPARE(streamProtocolName(StreamProtocol::Rtsp), QStringLiteral("RTSP"));
    QCOMPARE(streamProtocolName(StreamProtocol::Other), QStringLiteral("Unknown"));
}

void StreamTargetsTest::codecMatrixRefusesHevcOnPlainRtmp()
{
    // H.264 is accepted everywhere.
    for (auto protocol : {StreamProtocol::Rtmp, StreamProtocol::Srt, StreamProtocol::Udp,
             StreamProtocol::Rtp, StreamProtocol::Rtsp, StreamProtocol::Other}) {
        QVERIFY(streamSupportsCodec(protocol, QStringLiteral("h264"), false));
    }

    // HEVC needs a transport that carries the parameter sets, or enhanced RTMP.
    QVERIFY(!streamSupportsCodec(StreamProtocol::Rtmp, QStringLiteral("hevc"), false));
    QVERIFY(streamSupportsCodec(StreamProtocol::Rtmp, QStringLiteral("hevc"), true));
    QVERIFY(streamSupportsCodec(StreamProtocol::Srt, QStringLiteral("hevc"), false));
    QVERIFY(streamSupportsCodec(StreamProtocol::Udp, QStringLiteral("hevc"), false));
    QVERIFY(streamSupportsCodec(StreamProtocol::Rtp, QStringLiteral("hevc"), false));
    QVERIFY(!streamSupportsCodec(StreamProtocol::Rtsp, QStringLiteral("hevc"), false));
    QVERIFY(!streamSupportsCodec(StreamProtocol::Other, QStringLiteral("hevc"), false));

    // "h265" is the same family as "hevc".
    QVERIFY(!streamSupportsCodec(StreamProtocol::Rtmp, QStringLiteral("h265"), false));
    QVERIFY(streamSupportsCodec(StreamProtocol::Srt, QStringLiteral("h265"), false));
}

void StreamTargetsTest::formatArgumentsFollowTheProtocol()
{
    QCOMPARE(streamFormatArguments(StreamProtocol::Rtmp), QStringList({"-f", "flv"}));
    QCOMPARE(streamFormatArguments(StreamProtocol::Srt), QStringList({"-f", "mpegts"}));
    QCOMPARE(streamFormatArguments(StreamProtocol::Udp), QStringList({"-f", "mpegts"}));
    QCOMPARE(streamFormatArguments(StreamProtocol::Rtp), QStringList({"-f", "mpegts"}));
    const QStringList rtsp = streamFormatArguments(StreamProtocol::Rtsp);
    QVERIFY(rtsp.contains(QStringLiteral("rtsp")));
    QVERIFY(rtsp.contains(QStringLiteral("tcp")));
    QCOMPARE(streamFormatArguments(StreamProtocol::Other), QStringList({"-f", "flv"}));
}

void StreamTargetsTest::urlCompositionMatchesTheProtocol()
{
    // RTMP appends the stream key after a slash.
    QCOMPARE(mixvera::ui::composeStreamUrl(
                 QStringLiteral("rtmp://live.example.com/app"), QStringLiteral("key")),
        QStringLiteral("rtmp://live.example.com/app/key"));
    QCOMPARE(mixvera::ui::composeStreamUrl(
                 QStringLiteral("rtmp://live.example.com/app/"), QStringLiteral("key")),
        QStringLiteral("rtmp://live.example.com/app/key"));
    // An empty key leaves the URL alone.
    QCOMPARE(mixvera::ui::composeStreamUrl(
                 QStringLiteral("rtmp://live.example.com/app"), QString()),
        QStringLiteral("rtmp://live.example.com/app"));
    // SRT carries the key as a streamid query parameter.
    QCOMPARE(mixvera::ui::composeStreamUrl(
                 QStringLiteral("srt://relay.example.com:9000"), QStringLiteral("abc")),
        QStringLiteral("srt://relay.example.com:9000?streamid=abc"));
    QCOMPARE(mixvera::ui::composeStreamUrl(
                 QStringLiteral("srt://relay.example.com:9000?latency=200"),
                 QStringLiteral("abc")),
        QStringLiteral("srt://relay.example.com:9000?latency=200&streamid=abc"));
    // UDP/RTP take the key in the SDP or not at all; the URL stays untouched.
    QCOMPARE(mixvera::ui::composeStreamUrl(
                 QStringLiteral("udp://239.0.0.1:1234"), QStringLiteral("abc")),
        QStringLiteral("udp://239.0.0.1:1234"));
    // A URL that already ends in the key is not doubled.
    QCOMPARE(mixvera::ui::composeStreamUrl(
                 QStringLiteral("rtmp://live.example.com/app/key"), QStringLiteral("key")),
        QStringLiteral("rtmp://live.example.com/app/key"));
}

void StreamTargetsTest::queueDropsTheOldestFrame()
{
    FrameQueue queue(3);
    QCOMPARE(queue.size(), 0);
    QVERIFY(queue.push(frameWithByte('a')));
    QVERIFY(queue.push(frameWithByte('b')));
    QVERIFY(queue.push(frameWithByte('c')));
    QCOMPARE(queue.size(), 3);
    QCOMPARE(queue.dropped(), qint64(0));

    // A fourth frame evicts 'a', the oldest, and is counted.
    QVERIFY(!queue.push(frameWithByte('d')));
    QCOMPARE(queue.size(), 3);
    QCOMPARE(queue.dropped(), qint64(1));

    QCOMPARE(queue.pop(10).at(0), 'b');
    QCOMPARE(queue.pop(10).at(0), 'c');
    QCOMPARE(queue.pop(10).at(0), 'd');
    // An empty queue times out with an empty array.
    QVERIFY(queue.pop(5).isEmpty());

    queue.clear();
    QCOMPARE(queue.size(), 0);
    // Clearing does not reset the drop counter; the operator still sees it.
    QCOMPARE(queue.dropped(), qint64(1));
}

void StreamTargetsTest::queueCapacityShrinksByDropping()
{
    FrameQueue queue(4);
    queue.push(frameWithByte('a'));
    queue.push(frameWithByte('b'));
    queue.push(frameWithByte('c'));
    queue.push(frameWithByte('d'));
    queue.setCapacity(2);
    QCOMPARE(queue.size(), 2);
    QCOMPARE(queue.dropped(), qint64(2));
    // The newest frames are the ones kept.
    QCOMPARE(queue.pop(10).at(0), 'c');
    QCOMPARE(queue.pop(10).at(0), 'd');

    // A capacity below one is raised to one rather than disabling the queue.
    queue.setCapacity(0);
    QVERIFY(queue.push(frameWithByte('e')));
    QCOMPARE(queue.size(), 1);
}

void StreamTargetsTest::outputSizeFollowsTheCanvasAspect()
{
    mixvera::core::ProjectStreamTarget target;
    StreamOutput output(0);
    output.configure(target);

    // No scale requested: the programme size passes through untouched.
    QCOMPARE(output.outputSize(QSize(1920, 1080)), QSize(1920, 1080));

    target.scaleHeight = 720;
    output.configure(target);
    QCOMPARE(output.outputSize(QSize(1920, 1080)), QSize(1280, 720));

    // A portrait canvas keeps its aspect ratio too.
    QCOMPARE(output.outputSize(QSize(1080, 1920)), QSize(404, 720));

    // Both sides stay even for yuv420p.
    const QSize odd = output.outputSize(QSize(1366, 768));
    QCOMPARE(odd.height(), 720);
    QCOMPARE(odd.width() % 2, 0);
    QCOMPARE(odd.width(), 1280);
}

QTEST_MAIN(StreamTargetsTest)
#include "test_stream_targets.moc"
