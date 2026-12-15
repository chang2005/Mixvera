#include "mixvera/ui/media/visca_client.hpp"

#include <QtTest>

using mixvera::ui::parseViscaPacket;
using mixvera::ui::ViscaClient;
using mixvera::ui::viscaFocus;
using mixvera::ui::viscaHome;
using mixvera::ui::viscaPacket;
using mixvera::ui::viscaPanTilt;
using mixvera::ui::viscaPanTiltStop;
using mixvera::ui::viscaPreset;
using mixvera::ui::viscaZoom;
using mixvera::ui::viscaZoomStop;

class ViscaClientTest : public QObject {
    Q_OBJECT

private slots:
    void packetCarriesHeaderAndSequence();
    void parseRejectsShortOrMismatchedDatagrams();
    void panTiltEncodesBothAxes();
    void stopCommandsAreTheCanonicalOnes();
    void presetStoresAndRecalls();
    void clientQueuesWithoutAnEndpoint();
    void clientDeduplicatesHeldRepeats();
    void clientTimesOutWithoutACamera();
};

void ViscaClientTest::packetCarriesHeaderAndSequence()
{
    const QByteArray payload = viscaHome();
    const QByteArray packet = viscaPacket(payload, 0x01020304U);
    QCOMPARE(packet.size(), 8 + payload.size());
    // Payload type 0x0100 in the first two bytes.
    QCOMPARE(static_cast<quint8>(packet[0]), quint8(0x01));
    QCOMPARE(static_cast<quint8>(packet[1]), quint8(0x00));
    // Length is big endian.
    QCOMPARE(static_cast<quint8>(packet[2]), quint8(0x00));
    QCOMPARE(static_cast<quint8>(packet[3]), quint8(0x05));
    QCOMPARE(static_cast<quint8>(packet[4]), quint8(0x01));
    QCOMPARE(static_cast<quint8>(packet[7]), quint8(0x04));
    QCOMPARE(packet.mid(8), payload);

    quint8 type = 0;
    quint32 sequence = 0;
    QByteArray parsed;
    QVERIFY(parseViscaPacket(packet, &type, &sequence, &parsed));
    QCOMPARE(sequence, 0x01020304U);
    QCOMPARE(parsed, payload);
    QCOMPARE(type, quint8(0x01));
}

void ViscaClientTest::parseRejectsShortOrMismatchedDatagrams()
{
    QVERIFY(!parseViscaPacket(QByteArray("\x01\x00", 2), nullptr, nullptr, nullptr));
    // Header claims four payload bytes but only two follow.
    QByteArray broken;
    broken.append(char(0x01));
    broken.append(char(0x00));
    broken.append(char(0x00));
    broken.append(char(0x04));
    broken.append(QByteArray(4, '\0'));
    broken.append(QByteArray(2, '\0'));
    QVERIFY(!parseViscaPacket(broken, nullptr, nullptr, nullptr));
}

void ViscaClientTest::panTiltEncodesBothAxes()
{
    // Up left is pan 1, tilt 1.
    QCOMPARE(viscaPanTilt(8, 8, 1, 1), QByteArray::fromHex("8101060108080101FF"));
    // Down right is pan 2, tilt 2.
    QCOMPARE(viscaPanTilt(4, 6, 2, 2), QByteArray::fromHex("8101060104060202FF"));
    // A speed of zero would stop the axis, which is a separate command, so it
    // is clamped up to 1.
    QCOMPARE(viscaPanTilt(0, 99, 1, 1), QByteArray::fromHex("8101060101180101FF"));
}

void ViscaClientTest::stopCommandsAreTheCanonicalOnes()
{
    QCOMPARE(viscaPanTiltStop(), QByteArray::fromHex("8101060118180303FF"));
    QCOMPARE(viscaZoomStop(), QByteArray::fromHex("810104070000FF"));
}

void ViscaClientTest::presetStoresAndRecalls()
{
    QCOMPARE(viscaPreset(3, true), QByteArray::fromHex("8101043F0103FF"));
    QCOMPARE(viscaPreset(3, false), QByteArray::fromHex("8101043F0203FF"));
    // Out of range slots are clamped rather than wrapping.
    QCOMPARE(viscaPreset(500, false), QByteArray::fromHex("8101043F027FFF"));
}

void ViscaClientTest::clientQueuesWithoutAnEndpoint()
{
    ViscaClient client;
    // Nothing to send to, so the command is refused instead of silently
    // pretending it went out.
    QVERIFY(!client.send(viscaZoom(3, true)));
    QCOMPARE(client.queued(), 0);

    client.setEndpoint(QStringLiteral("127.0.0.1"), 52381);
    QVERIFY(client.send(viscaZoom(3, true)));
    // The first command goes out at once, so the queue is empty and the client
    // is waiting on a reply.
    QCOMPARE(client.queued(), 0);
    QVERIFY(client.busy());
    QCOMPARE(client.sentCount(), 1);
}

void ViscaClientTest::clientDeduplicatesHeldRepeats()
{
    ViscaClient client;
    client.setEndpoint(QStringLiteral("127.0.0.1"), 52381);
    const QByteArray move = viscaPanTilt(8, 8, 1, 1);
    QVERIFY(client.send(move));
    // The first is in flight; the next few are queued, and the repeat of the
    // same move must not pile up.
    QVERIFY(client.send(viscaZoom(2, true)));
    QVERIFY(client.send(viscaZoom(2, true)));
    QVERIFY(client.send(viscaZoom(2, true)));
    QCOMPARE(client.queued(), 1);
}

void ViscaClientTest::clientTimesOutWithoutACamera()
{
    ViscaClient client;
    client.setEndpoint(QStringLiteral("127.0.0.1"), 52381);
    client.setTimeoutMs(60);
    client.setRetries(1);

    QSignalSpy failures(&client, &ViscaClient::commandFailed);
    QSignalSpy connections(&client, &ViscaClient::connectionChanged);
    QVERIFY(client.send(viscaHome()));

    // One timeout retries, the second gives up: 60 ms each plus a little slack.
    QVERIFY(failures.wait(2000));
    QVERIFY(!client.busy());
    QVERIFY(!client.lastError().isEmpty());
    // It never claimed to be connected, because no reply ever arrived.
    QCOMPARE(connections.count(), 0);
    QCOMPARE(client.responded(), false);
}

QTEST_GUILESS_MAIN(ViscaClientTest)
#include "test_visca_client.moc"
