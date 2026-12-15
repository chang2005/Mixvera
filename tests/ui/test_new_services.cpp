#include "mixvera/ui/alert_overlay.hpp"
#include "mixvera/ui/app_settings.hpp"
#include "mixvera/ui/media/replay_buffer.hpp"
#include "mixvera/ui/script_runner.hpp"
#include "mixvera/ui/settings_dialog.hpp"
#include "mixvera/ui/tally_service.hpp"
#include "mixvera/ui/web_controller.hpp"

#include <QColor>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QListWidget>
#include <QStackedWidget>
#include <QTcpSocket>
#include <QUdpSocket>
#include <QtTest>

class NewServicesTest final : public QObject {
    Q_OBJECT

private slots:
    void appSettingsJsonRoundTrip();
    void appSettingsClampOutOfRangeValues();
    void replayBufferStoresDecodableFrames();
    void replayBufferDropsOldestFrames();
    void webControllerServesStatusAndCommands();
    void tallyBroadcastsProgramAndPreview();
    void scriptRunnerInvokesHostCommands();
    void alertOverlayDrawsAndExpires();
    void alertOverlayHonoursLayer();
    void settingsDialogHasEveryPage();
    void settingsDialogRoundTripsAppSettings();
};

void NewServicesTest::appSettingsJsonRoundTrip()
{
    mixvera::ui::AppSettings settings;
    settings.defaultAlpha = true;
    settings.defaultInterlaced = false;
    settings.autoAddToScene = false;
    settings.autoPreviewOnAdd = true;
    settings.previewFps = 45;
    settings.thumbnailFps = 12;
    settings.decoderHwAccel = QStringLiteral("cuda");
    settings.audioInputDevice = QStringLiteral("mic-1");
    settings.audioOutputDevice = QStringLiteral("speaker-1");
    settings.audioMonitor = true;
    settings.audioMonitorVolume = 73;
    settings.webControllerEnabled = true;
    settings.webControllerPort = 8123;
    settings.webControllerAllowLan = true;
    settings.webControllerToken = QStringLiteral("secret-token");
    settings.tallyEnabled = true;
    settings.tallyProtocol = QStringLiteral("tcp");
    settings.tallyHost = QStringLiteral("10.0.0.5");
    settings.tallyPort = 9010;
    settings.tallySerialPort = QStringLiteral("COM7");
    settings.tallyBaud = 115200;
    settings.scriptText = QStringLiteral("mixvera.cut('scene-2');");
    settings.alertText = QStringLiteral("ON AIR");
    settings.alertDurationMs = 12000;
    settings.alertLayer = 2;
    settings.alertColor = QStringLiteral("#ff5500");
    mixvera::ui::ActivatorRule rule;
    rule.enabled = false;
    rule.event = QStringLiteral("recording.started");
    rule.triggerInput = QStringLiteral("camera-1");
    rule.action = QStringLiteral("stream");
    rule.targetInput = QStringLiteral("scene-2");
    rule.layer = 3;
    settings.activators.append(rule);

    mixvera::ui::AppSettings loaded;
    loaded.fromJson(settings.toJson());

    QCOMPARE(loaded.defaultAlpha, settings.defaultAlpha);
    QCOMPARE(loaded.defaultInterlaced, settings.defaultInterlaced);
    QCOMPARE(loaded.autoAddToScene, settings.autoAddToScene);
    QCOMPARE(loaded.autoPreviewOnAdd, settings.autoPreviewOnAdd);
    QCOMPARE(loaded.previewFps, 45);
    QCOMPARE(loaded.thumbnailFps, 12);
    QCOMPARE(loaded.decoderHwAccel, QStringLiteral("cuda"));
    QCOMPARE(loaded.audioInputDevice, QStringLiteral("mic-1"));
    QCOMPARE(loaded.audioOutputDevice, QStringLiteral("speaker-1"));
    QCOMPARE(loaded.audioMonitor, true);
    QCOMPARE(loaded.audioMonitorVolume, 73);
    QCOMPARE(loaded.webControllerEnabled, true);
    QCOMPARE(loaded.webControllerPort, 8123);
    QCOMPARE(loaded.webControllerAllowLan, true);
    QCOMPARE(loaded.webControllerToken, QStringLiteral("secret-token"));
    QCOMPARE(loaded.tallyEnabled, true);
    QCOMPARE(loaded.tallyProtocol, QStringLiteral("tcp"));
    QCOMPARE(loaded.tallyHost, QStringLiteral("10.0.0.5"));
    QCOMPARE(loaded.tallyPort, 9010);
    QCOMPARE(loaded.tallySerialPort, QStringLiteral("COM7"));
    QCOMPARE(loaded.tallyBaud, 115200);
    QCOMPARE(loaded.scriptText, settings.scriptText);
    QCOMPARE(loaded.alertText, QStringLiteral("ON AIR"));
    QCOMPARE(loaded.alertDurationMs, 12000);
    QCOMPARE(loaded.alertLayer, 2);
    QCOMPARE(loaded.alertColor, QStringLiteral("#ff5500"));
    QCOMPARE(loaded.activators.size(), 1);
    QCOMPARE(loaded.activators.front().enabled, false);
    QCOMPARE(loaded.activators.front().event, QStringLiteral("recording.started"));
    QCOMPARE(loaded.activators.front().triggerInput, QStringLiteral("camera-1"));
    QCOMPARE(loaded.activators.front().action, QStringLiteral("stream"));
    QCOMPARE(loaded.activators.front().targetInput, QStringLiteral("scene-2"));
    QCOMPARE(loaded.activators.front().layer, 3);
}

void NewServicesTest::appSettingsClampOutOfRangeValues()
{
    QJsonObject root;
    root.insert("performance",
        QJsonObject{{"previewFps", 500}, {"thumbnailFps", 0}, {"decoderHwAccel", "bogus"}});
    root.insert("audio", QJsonObject{{"volume", 250}});
    root.insert("web", QJsonObject{{"port", 99999}});
    root.insert("tally", QJsonObject{{"port", 0}, {"baud", 9999999}});
    root.insert("alerts", QJsonObject{{"durationMs", 10}, {"layer", 9}});
    root.insert("activators",
        QJsonArray{QJsonObject{{"layer", 12}, {"event", "program.changed"}}});

    mixvera::ui::AppSettings settings;
    settings.fromJson(root);
    QCOMPARE(settings.previewFps, 120);
    QCOMPARE(settings.thumbnailFps, 1);
    QCOMPARE(settings.decoderHwAccel, QStringLiteral("auto"));
    QCOMPARE(settings.audioMonitorVolume, 100);
    QCOMPARE(settings.webControllerPort, 65535);
    QCOMPARE(settings.tallyPort, 1);
    QCOMPARE(settings.tallyBaud, 921600);
    QCOMPARE(settings.alertDurationMs, 1000);
    QCOMPARE(settings.alertLayer, 4);
    QCOMPARE(settings.activators.size(), 1);
    QCOMPARE(settings.activators.front().layer, 4);
}

void NewServicesTest::replayBufferStoresDecodableFrames()
{
    mixvera::ui::ReplayBuffer buffer;
    QVERIFY(!buffer.enabled());
    buffer.setEnabled(true);

    QImage frame(1280, 720, QImage::Format_RGB32);
    frame.fill(QColor("#2288cc"));
    for (int index = 0; index < 6; ++index) {
        buffer.push(frame, index * 100);
    }
    QCOMPARE(buffer.frameCount(), 6);
    QCOMPARE(buffer.durationMs(), qint64(500));

    const auto frames = buffer.snapshot();
    QVERIFY(!frames.isEmpty());
    const QImage decoded = mixvera::ui::ReplayBuffer::decode(frames.front());
    QVERIFY(!decoded.isNull());
    QVERIFY(decoded.width() <= 960);
    QVERIFY(decoded.height() <= 540);

    buffer.setEnabled(false);
    QCOMPARE(buffer.frameCount(), 0);
}

void NewServicesTest::replayBufferDropsOldestFrames()
{
    mixvera::ui::ReplayBuffer buffer;
    buffer.setEnabled(true);
    QImage frame(320, 180, QImage::Format_RGB32);
    frame.fill(Qt::darkGreen);
    for (int index = 0; index < 320; ++index) {
        buffer.push(frame, index * 100);
    }
    QVERIFY(buffer.frameCount() <= 300);
    QVERIFY(buffer.frameCount() > 0);
    const auto frames = buffer.snapshot();
    QCOMPARE(frames.back().timeMs, qint64(319 * 100));
    QVERIFY(frames.front().timeMs > 0);
}

namespace {

QByteArray httpRequest(quint16 port, const QByteArray& method, const QByteArray& target,
    const QByteArray& body = {})
{
    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, port);
    if (!socket.waitForConnected(3000)) {
        return {};
    }
    QByteArray request = method + ' ' + target + " HTTP/1.1\r\nHost: localhost\r\n";
    if (!body.isEmpty()) {
        request += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    }
    request += "Connection: close\r\n\r\n";
    request += body;
    socket.write(request);
    socket.flush();

    QByteArray response;
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < 4000) {
        // The server lives in this thread too, so pump events while waiting
        // for the response instead of blocking only on the client socket.
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        response += socket.readAll();
        if (socket.state() == QAbstractSocket::UnconnectedState) {
            response += socket.readAll();
            break;
        }
        const int split = response.indexOf("\r\n\r\n");
        if (split >= 0) {
            int expected = 0;
            for (const QByteArray& line : response.left(split).split('\n')) {
                const QByteArray trimmed = line.trimmed();
                if (trimmed.toLower().startsWith("content-length:")) {
                    expected = trimmed.mid(15).trimmed().toInt();
                }
            }
            if (response.size() >= split + 4 + expected) {
                break;
            }
        }
        socket.waitForReadyRead(20);
    }
    return response;
}

QByteArray responseBody(const QByteArray& response)
{
    const int split = response.indexOf("\r\n\r\n");
    return split < 0 ? QByteArray() : response.mid(split + 4);
}

} // namespace

void NewServicesTest::webControllerServesStatusAndCommands()
{
    mixvera::ui::WebController controller;
    QStringList commands;
    controller.setCallbacks(
        [] {
            return QJsonObject{{"ok", true}, {"program", "Scene 1"}, {"preview", "Scene 2"},
                {"recording", false}, {"streaming", false}, {"inputs", QJsonArray{"Scene 1"}}};
        },
        [&commands](const QString& action, const QString& input, const QString& text, int layer) {
            commands << QStringLiteral("%1|%2|%3|%4").arg(action, input, text).arg(layer);
            return action == QStringLiteral("cut") || action == QStringLiteral("transition");
        });

    QString error;
    QVERIFY2(controller.start(false, 0, QStringLiteral("secret"), &error),
        qPrintable(error));
    QVERIFY(controller.running());
    const quint16 port = static_cast<quint16>(controller.port());
    QVERIFY(port > 0);

    // Missing token is rejected.
    const QByteArray unauthorized = httpRequest(port, "GET", "/api/status");
    QVERIFY(unauthorized.startsWith("HTTP/1.1 401"));

    // Status is JSON and carries the programme bus.
    const QByteArray status = httpRequest(port, "GET", "/api/status?token=secret");
    QVERIFY2(status.startsWith("HTTP/1.1 200"), status.constData());
    const QJsonObject state = QJsonDocument::fromJson(responseBody(status)).object();
    QCOMPARE(state.value("program").toString(), QStringLiteral("Scene 1"));
    QCOMPARE(state.value("preview").toString(), QStringLiteral("Scene 2"));

    // Commands use the same query parameters as the touch page.
    const QByteArray cut = httpRequest(port, "POST", "/api/cut?input=scene-2&token=secret");
    QVERIFY(cut.startsWith("HTTP/1.1 200"));
    QCOMPARE(commands.size(), 1);
    QCOMPARE(commands.front(), QStringLiteral("cut|scene-2||0"));

    // Form encoded POST bodies are merged into the query parameters.
    const QByteArray bodyCut = httpRequest(port, "POST", "/api/cut?token=secret",
        "input=scene-3");
    QVERIFY(bodyCut.startsWith("HTTP/1.1 200"));
    QCOMPARE(commands.size(), 2);
    QCOMPARE(commands.at(1), QStringLiteral("cut|scene-3||0"));

    // Path based endpoints mirror the documented API.
    const QByteArray pathCut = httpRequest(port, "POST", "/api/input/scene-4?token=secret");
    QVERIFY(pathCut.startsWith("HTTP/1.1 200"));
    QCOMPARE(commands.size(), 3);
    QCOMPARE(commands.at(2), QStringLiteral("cut|scene-4||0"));

    const QByteArray transition
        = httpRequest(port, "POST", "/api/transition/Fade?token=secret");
    QVERIFY(transition.startsWith("HTTP/1.1 200"));
    QCOMPARE(commands.size(), 4);
    QCOMPARE(commands.at(3), QStringLiteral("transition||Fade|0"));

    // The remote page is served for the root path.
    const QByteArray page = httpRequest(port, "GET", "/?token=secret");
    QVERIFY(page.startsWith("HTTP/1.1 200"));
    QVERIFY(page.contains("Mixvera Remote"));

    controller.stop();
    QVERIFY(!controller.running());
}

void NewServicesTest::tallyBroadcastsProgramAndPreview()
{
    QUdpSocket receiver;
    QVERIFY(receiver.bind(QHostAddress::LocalHost, 0));
    const quint16 port = receiver.localPort();

    mixvera::ui::TallyService tally;
    tally.configure(true, QStringLiteral("udp"), QStringLiteral("127.0.0.1"), port, QString(),
        9600);
    tally.setState(QStringLiteral("Camera 1"), QStringLiteral("Scene 2"));
    QVERIFY(receiver.waitForReadyRead(2000));
    QByteArray datagram(1024, '\0');
    const qint64 length = receiver.readDatagram(datagram.data(), datagram.size());
    QVERIFY(length > 0);
    const QString message = QString::fromUtf8(datagram.constData(), static_cast<int>(length));
    QVERIFY2(message.contains("PROGRAM Camera 1"), qPrintable(message));
    QVERIFY2(message.contains("PREVIEW Scene 2"), qPrintable(message));

    tally.setState(QStringLiteral("Camera 1"), QStringLiteral("Scene 2"));
    QVERIFY(!receiver.waitForReadyRead(150));

    // Reconfiguring (Apply in Settings) resends the current state immediately.
    QUdpSocket second;
    QVERIFY(second.bind(QHostAddress::LocalHost, 0));
    tally.configure(true, QStringLiteral("udp"), QStringLiteral("127.0.0.1"),
        second.localPort(), QString(), 9600);
    QVERIFY(second.waitForReadyRead(2000));
    QByteArray resent(1024, '\0');
    const qint64 resentLength = second.readDatagram(resent.data(), resent.size());
    QVERIFY(resentLength > 0);
    QVERIFY(QString::fromUtf8(resent.constData(), static_cast<int>(resentLength))
                .contains(QStringLiteral("PROGRAM Camera 1")));
}

void NewServicesTest::scriptRunnerInvokesHostCommands()
{
    mixvera::ui::ScriptRunner runner;
    QStringList calls;
    runner.setHandler(
        [&calls](const QString& action, const QString& input, const QString& text, int number) {
            calls << QStringLiteral("%1|%2|%3|%4").arg(action, input, text).arg(number);
            return true;
        });

    QString error;
    QVERIFY2(runner.run(QStringLiteral(
                 "mixvera.cut('scene-2');"
                 "mixvera.alert('HELLO');"
                 "mixvera.log('done');"),
                 &error),
        qPrintable(error));
    QCOMPARE(calls.size(), 2);
    QCOMPARE(calls.at(0), QStringLiteral("cut|scene-2||0"));
    QCOMPARE(calls.at(1), QStringLiteral("alert||HELLO|0"));
    QCOMPARE(runner.log().last(), QStringLiteral("done"));

    QVERIFY(!runner.run(QStringLiteral("this is not valid javascript"), &error));
    QVERIFY(error.contains(QStringLiteral("Line")));
}

void NewServicesTest::alertOverlayDrawsAndExpires()
{
    mixvera::ui::AlertOverlay overlay;
    QVERIFY(!overlay.active());

    QImage frame(640, 360, QImage::Format_ARGB32);
    frame.fill(Qt::black);
    overlay.show(QStringLiteral("ON AIR"), 60000, QColor("#ff2200"));
    QVERIFY(overlay.active());
    QCOMPARE(overlay.text(), QStringLiteral("ON AIR"));

    const QImage composed = overlay.compose(frame);
    QVERIFY(!composed.isNull());
    QCOMPARE(composed.size(), frame.size());
    bool changed = false;
    for (int y = 0; y < composed.height() && !changed; ++y) {
        for (int x = 0; x < composed.width(); ++x) {
            if (composed.pixelColor(x, y) != frame.pixelColor(x, y)) {
                changed = true;
                break;
            }
        }
    }
    QVERIFY(changed);

    overlay.clear();
    QVERIFY(!overlay.active());
}

void NewServicesTest::alertOverlayHonoursLayer()
{
    QImage frame(640, 360, QImage::Format_ARGB32);
    frame.fill(Qt::black);

    mixvera::ui::AlertOverlay top;
    top.show(QStringLiteral("TOP"), 60000, QColor("#ff2200"), 1);
    const QImage topFrame = top.compose(frame);
    QVERIFY(topFrame.pixelColor(320, 24) != frame.pixelColor(320, 24));
    QCOMPARE(topFrame.pixelColor(320, 336), frame.pixelColor(320, 336));

    mixvera::ui::AlertOverlay bottom;
    bottom.show(QStringLiteral("BOTTOM"), 60000, QColor("#ff2200"), 4);
    const QImage bottomFrame = bottom.compose(frame);
    QCOMPARE(bottomFrame.pixelColor(320, 24), frame.pixelColor(320, 24));
    QVERIFY(bottomFrame.pixelColor(320, 336) != frame.pixelColor(320, 336));
}

void NewServicesTest::settingsDialogHasEveryPage()
{
    mixvera::ui::SettingsDialog dialog;
    auto* nav = dialog.findChild<QListWidget*>(QStringLiteral("settingsNav"));
    auto* pages = dialog.findChild<QStackedWidget*>(QStringLiteral("settingsPages"));
    QVERIFY(nav != nullptr);
    QVERIFY(pages != nullptr);
    QCOMPARE(nav->count(), 20);
    QCOMPARE(pages->count(), 20);
    const QStringList expected = {
        QStringLiteral("Display"),
        QStringLiteral("Output / I / SRT"),
        QStringLiteral("Options"),
        QStringLiteral("Performance"),
        QStringLiteral("Decoders"),
        QStringLiteral("PTZ"),
        QStringLiteral("Data Sources"),
        QStringLiteral("Recording"),
        QStringLiteral("External Output"),
        QStringLiteral("Audio"),
        QStringLiteral("Audio DSP"),
        QStringLiteral("Audio Output"),
        QStringLiteral("Stream Targets"),
        QStringLiteral("Web Controller"),
        QStringLiteral("Tally Lights"),
        QStringLiteral("Shortcuts"),
        QStringLiteral("Activators"),
        QStringLiteral("Scripting"),
        QStringLiteral("Alerts"),
        QStringLiteral("About"),
    };
    for (int row = 0; row < expected.size(); ++row) {
        QCOMPARE(nav->item(row)->text(), expected.at(row));
        nav->setCurrentRow(row);
        QCOMPARE(pages->currentIndex(), row);
    }
}

void NewServicesTest::settingsDialogRoundTripsAppSettings()
{
    mixvera::ui::AppSettings settings;
    settings.defaultAlpha = true;
    settings.defaultInterlaced = true;
    settings.autoAddToScene = false;
    settings.autoPreviewOnAdd = false;
    settings.previewFps = 45;
    settings.thumbnailFps = 12;
    settings.decoderHwAccel = QStringLiteral("cuda");
    settings.audioInputDevice = QStringLiteral("mic-1");
    settings.audioOutputDevice = QStringLiteral("speaker-1");
    settings.audioMonitor = true;
    settings.audioMonitorVolume = 73;
    settings.webControllerEnabled = true;
    settings.webControllerPort = 8123;
    settings.webControllerAllowLan = true;
    settings.webControllerToken = QStringLiteral("secret-token");
    settings.tallyEnabled = true;
    settings.tallyProtocol = QStringLiteral("tcp");
    settings.tallyHost = QStringLiteral("10.0.0.5");
    settings.tallyPort = 9010;
    settings.tallySerialPort = QStringLiteral("COM7");
    settings.tallyBaud = 115200;
    settings.scriptText = QStringLiteral("mixvera.cut('scene-2');");
    settings.alertText = QStringLiteral("ON AIR");
    settings.alertDurationMs = 12000;
    settings.alertLayer = 2;
    settings.alertColor = QStringLiteral("#ff5500");
    mixvera::ui::ActivatorRule rule;
    rule.enabled = false;
    rule.event = QStringLiteral("recording.started");
    rule.triggerInput = QStringLiteral("camera-1");
    rule.action = QStringLiteral("stream");
    rule.targetInput = QStringLiteral("scene-2");
    rule.layer = 3;
    settings.activators.append(rule);

    mixvera::ui::SettingsDialog dialog;
    dialog.setAppSettings(settings);
    const mixvera::ui::AppSettings result = dialog.appSettings();
    QCOMPARE(result.toJson(), settings.toJson());
}

QTEST_MAIN(NewServicesTest)
#include "test_new_services.moc"
