#include "mixvera/ui/tally_service.hpp"

#include <QHostAddress>
#include <QSerialPort>
#include <QTcpSocket>
#include <QUdpSocket>

namespace mixvera::ui {

TallyService::TallyService(QObject* parent)
    : QObject(parent)
{
}

TallyService::~TallyService()
{
    closeConnections();
}

void TallyService::configure(bool enabled, const QString& protocol, const QString& host, int port,
    const QString& serialPort, int baud)
{
    closeConnections();
    enabled_ = enabled;
    protocol_ = protocol.toLower();
    host_ = host;
    port_ = port;
    serialPortName_ = serialPort;
    baud_ = baud;
    lastError_.clear();
    if (!enabled_) {
        return;
    }
    if (protocol_ == "serial") {
        if (serialPortName_.isEmpty()) {
            lastError_ = tr("No serial port selected");
            return;
        }
        serial_ = new QSerialPort(this);
        serial_->setPortName(serialPortName_);
        serial_->setBaudRate(baud_);
        serial_->setDataBits(QSerialPort::Data8);
        serial_->setParity(QSerialPort::NoParity);
        serial_->setStopBits(QSerialPort::OneStop);
        if (!serial_->open(QIODevice::WriteOnly)) {
            lastError_ = serial_->errorString();
        }
    } else if (protocol_ == "tcp") {
        tcp_ = new QTcpSocket(this);
        tcp_->connectToHost(host_, static_cast<quint16>(port_));
    } else {
        udp_ = new QUdpSocket(this);
    }
    // Re-connecting (for example after Apply in Settings) must not wait for
    // the next bus change before the tally hardware sees the current state.
    if (!program_.isEmpty() || !preview_.isEmpty()) {
        sendLine(QStringLiteral("PROGRAM %1\nPREVIEW %2\n")
                     .arg(program_.isEmpty() ? QStringLiteral("-") : program_,
                         preview_.isEmpty() ? QStringLiteral("-") : preview_));
    }
}

void TallyService::setState(const QString& program, const QString& preview)
{
    if (program == program_ && preview == preview_) {
        return;
    }
    program_ = program;
    preview_ = preview;
    if (!enabled_) {
        return;
    }
    sendLine(QStringLiteral("PROGRAM %1\nPREVIEW %2\n")
                 .arg(program.isEmpty() ? QStringLiteral("-") : program,
                     preview.isEmpty() ? QStringLiteral("-") : preview));
}

void TallyService::sendMessage(const QString& message)
{
    if (!enabled_) {
        lastError_ = tr("Tally output is disabled");
        return;
    }
    sendLine(message.endsWith('\n') ? message : message + QLatin1Char('\n'));
}

void TallyService::sendLine(const QString& line)
{
    const QByteArray payload = line.toUtf8();
    if (udp_) {
        udp_->writeDatagram(payload, QHostAddress(host_), static_cast<quint16>(port_));
    } else if (tcp_) {
        if (tcp_->state() == QAbstractSocket::UnconnectedState) {
            tcp_->connectToHost(host_, static_cast<quint16>(port_));
        }
        tcp_->write(payload);
        tcp_->flush();
    } else if (serial_ && serial_->isOpen()) {
        serial_->write(payload);
        serial_->flush();
    }
}

void TallyService::closeConnections()
{
    if (udp_) {
        udp_->close();
        delete udp_;
        udp_ = nullptr;
    }
    if (tcp_) {
        tcp_->abort();
        delete tcp_;
        tcp_ = nullptr;
    }
    if (serial_) {
        serial_->close();
        delete serial_;
        serial_ = nullptr;
    }
}

} // namespace mixvera::ui
