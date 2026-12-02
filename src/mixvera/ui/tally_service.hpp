#pragma once

#include <QObject>
#include <QString>

class QSerialPort;
class QTcpSocket;
class QUdpSocket;

namespace mixvera::ui {

/// Sends simple line based tally messages over UDP, TCP or a serial port.
/// The wire format is documented in Settings: PROGRAM <name>, PREVIEW <name>,
/// CLEAR. Receivers can be Arduino lamps, a Raspberry Pi GPIO bridge or any
/// other tool that understands newline terminated text.
class TallyService final : public QObject {
    Q_OBJECT

public:
    explicit TallyService(QObject* parent = nullptr);
    ~TallyService() override;

    void configure(bool enabled, const QString& protocol, const QString& host, int port,
        const QString& serialPort, int baud);
    void setState(const QString& program, const QString& preview);
    void sendMessage(const QString& message);
    bool enabled() const { return enabled_; }
    QString lastError() const { return lastError_; }

private:
    void sendLine(const QString& line);
    void closeConnections();

    bool enabled_ = false;
    QString protocol_ = QStringLiteral("udp");
    QString host_ = QStringLiteral("127.0.0.1");
    int port_ = 9000;
    QString serialPortName_;
    int baud_ = 9600;
    QString program_;
    QString preview_;
    QString lastError_;
    QUdpSocket* udp_ = nullptr;
    QTcpSocket* tcp_ = nullptr;
    QSerialPort* serial_ = nullptr;
};

} // namespace mixvera::ui
