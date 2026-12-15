#include "mixvera/ui/media/visca_client.hpp"

#include <QHostAddress>
#include <QTimer>
#include <QUdpSocket>

#include <algorithm>

namespace mixvera::ui {

namespace {

/// VISCA-over-IP payload types.
constexpr quint8 kPayloadCommand = 0x01;
constexpr quint8 kPayloadReply = 0x01;
constexpr quint8 kPayloadInquiry = 0x01;

void appendU16(QByteArray& out, quint16 value)
{
    out.append(static_cast<char>((value >> 8) & 0xFF));
    out.append(static_cast<char>(value & 0xFF));
}

void appendU32(QByteArray& out, quint32 value)
{
    out.append(static_cast<char>((value >> 24) & 0xFF));
    out.append(static_cast<char>((value >> 16) & 0xFF));
    out.append(static_cast<char>((value >> 8) & 0xFF));
    out.append(static_cast<char>(value & 0xFF));
}

quint16 readU16(const QByteArray& data, int offset)
{
    return static_cast<quint16>((static_cast<quint8>(data[offset]) << 8)
        | static_cast<quint8>(data[offset + 1]));
}

quint32 readU32(const QByteArray& data, int offset)
{
    return (static_cast<quint32>(static_cast<quint8>(data[offset])) << 24)
        | (static_cast<quint32>(static_cast<quint8>(data[offset + 1])) << 16)
        | (static_cast<quint32>(static_cast<quint8>(data[offset + 2])) << 8)
        | static_cast<quint32>(static_cast<quint8>(data[offset + 3]));
}

int clampUnit(int value, int low, int high)
{
    return std::clamp(value, low, high);
}

} // namespace

QByteArray viscaPacket(const QByteArray& payload, quint32 sequence)
{
    QByteArray packet;
    packet.reserve(8 + payload.size());
    appendU16(packet, static_cast<quint16>(kPayloadCommand << 8));
    appendU16(packet, static_cast<quint16>(payload.size()));
    appendU32(packet, sequence);
    packet.append(payload);
    return packet;
}

bool parseViscaPacket(const QByteArray& datagram, quint8* payloadType, quint32* sequence,
    QByteArray* payload)
{
    if (datagram.size() < 8) {
        return false;
    }
    const int declared = readU16(datagram, 2);
    if (declared != datagram.size() - 8) {
        return false;
    }
    if (payloadType) {
        *payloadType = static_cast<quint8>(readU16(datagram, 0) >> 8);
    }
    if (sequence) {
        *sequence = readU32(datagram, 4);
    }
    if (payload) {
        *payload = datagram.mid(8);
    }
    return true;
}

QByteArray viscaPanTilt(int panSpeed, int tiltSpeed, int panDir, int tiltDir)
{
    // 81 01 06 01 <pan speed> <tilt speed> <pan dir> <tilt dir> FF
    QByteArray payload;
    payload.append(char(0x81));
    payload.append(char(0x01));
    payload.append(char(0x06));
    payload.append(char(0x01));
    payload.append(char(clampUnit(panSpeed, 0x01, 0x18)));
    payload.append(char(clampUnit(tiltSpeed, 0x01, 0x18)));
    payload.append(char(clampUnit(panDir, 0x01, 0x03)));
    payload.append(char(clampUnit(tiltDir, 0x01, 0x03)));
    payload.append(char(0xFF));
    return payload;
}

QByteArray viscaPanTiltStop()
{
    return QByteArray::fromHex("8101060118180303FF");
}

QByteArray viscaHome()
{
    return QByteArray::fromHex("81010604FF");
}

QByteArray viscaZoom(int speed, bool tele)
{
    QByteArray payload;
    payload.append(char(0x81));
    payload.append(char(0x01));
    payload.append(char(0x04));
    payload.append(char(0x07));
    payload.append(char(tele ? 0x02 : 0x03));
    payload.append(char(clampUnit(speed, 0x00, 0x07)));
    payload.append(char(0xFF));
    return payload;
}

QByteArray viscaZoomStop()
{
    return QByteArray::fromHex("810104070000FF");
}

QByteArray viscaFocus(int speed, bool near)
{
    QByteArray payload;
    payload.append(char(0x81));
    payload.append(char(0x01));
    payload.append(char(0x04));
    payload.append(char(0x08));
    payload.append(char(near ? 0x02 : 0x03));
    payload.append(char(clampUnit(speed, 0x00, 0x07)));
    payload.append(char(0xFF));
    return payload;
}

QByteArray viscaFocusStop()
{
    return QByteArray::fromHex("810104080000FF");
}

QByteArray viscaPreset(int preset, bool store)
{
    QByteArray payload;
    payload.append(char(0x81));
    payload.append(char(0x01));
    payload.append(char(0x04));
    payload.append(char(0x3F));
    payload.append(char(store ? 0x01 : 0x02));
    payload.append(char(clampUnit(preset, 0, 0x7F)));
    payload.append(char(0xFF));
    return payload;
}

ViscaClient::ViscaClient(QObject* parent)
    : QObject(parent)
{
    socket_ = new QUdpSocket(this);
    socket_->bind(QHostAddress::AnyIPv4, 0);
    connect(socket_, &QUdpSocket::readyRead, this, &ViscaClient::readPending);

    timer_ = new QTimer(this);
    timer_->setSingleShot(true);
    connect(timer_, &QTimer::timeout, this, &ViscaClient::onTimeout);
}

ViscaClient::~ViscaClient() = default;

void ViscaClient::setEndpoint(const QString& address, quint16 port)
{
    address_ = address.trimmed();
    port_ = port == 0 ? 52381 : port;
    clearQueue();
    if (!responded_) {
        return;
    }
    responded_ = false;
    emit connectionChanged(false);
}

void ViscaClient::setTimeoutMs(int ms)
{
    timeoutMs_ = std::clamp(ms, 50, 10000);
}

void ViscaClient::setRetries(int retries)
{
    retries_ = std::clamp(retries, 0, 10);
}

bool ViscaClient::send(const QByteArray& payload)
{
    if (address_.isEmpty() || payload.isEmpty()) {
        return false;
    }
    // A move repeats at the UI's repeat rate, so an identical command already
    // waiting is dropped instead of queued again.
    if (!queue_.isEmpty() && queue_.back() == payload) {
        return true;
    }
    queue_.enqueue(payload);
    pump();
    return true;
}

bool ViscaClient::sendNow(const QByteArray& payload)
{
    if (address_.isEmpty() || payload.isEmpty()) {
        return false;
    }
    queue_.clear();
    inFlight_ = -1;
    inFlightPayload_.clear();
    attempts_ = 0;
    timer_->stop();
    queue_.enqueue(payload);
    pump();
    return true;
}

void ViscaClient::clearQueue()
{
    queue_.clear();
    inFlight_ = -1;
    inFlightPayload_.clear();
    attempts_ = 0;
    timer_->stop();
}

void ViscaClient::pump()
{
    if (inFlight_ >= 0 || queue_.isEmpty()) {
        return;
    }
    transmit(queue_.dequeue());
}

void ViscaClient::transmit(const QByteArray& payload)
{
    const QByteArray packet = viscaPacket(payload, ++sequence_);
    socket_->writeDatagram(packet, QHostAddress(address_), port_);
    inFlight_ = static_cast<int>(sequence_);
    inFlightPayload_ = payload;
    ++attempts_;
    ++sentCount_;
    timer_->start(timeoutMs_);
}

void ViscaClient::readPending()
{
    while (socket_->hasPendingDatagrams()) {
        QByteArray datagram(static_cast<qsizetype>(socket_->pendingDatagramSize()), '\0');
        socket_->readDatagram(datagram.data(), datagram.size());
        quint8 type = 0;
        quint32 sequence = 0;
        QByteArray payload;
        if (!parseViscaPacket(datagram, &type, &sequence, &payload)) {
            continue;
        }
        // A camera echoes the sequence it is answering; a stale reply must not
        // release the command that is in flight now.
        if (inFlight_ < 0 || static_cast<quint32>(inFlight_) != sequence) {
            continue;
        }
        inFlight_ = -1;
        attempts_ = 0;
        inFlightPayload_.clear();
        timer_->stop();
        if (!responded_) {
            responded_ = true;
            lastError_.clear();
            emit connectionChanged(true);
        }
        // VISCA completion carries 0x5y where the low nibble is the socket
        // number; 0 is success, anything else is a refusal.
        bool accepted = true;
        if (payload.size() >= 2 && payload[0] == char(0x90)) {
            accepted = (static_cast<quint8>(payload[1]) & 0x0F) == 0x00;
        } else if (payload.size() >= 2 && payload[0] == char(0x60)) {
            accepted = false;
        }
        emit replyReceived(accepted);
        pump();
    }
}

void ViscaClient::onTimeout()
{
    if (inFlight_ < 0) {
        return;
    }
    if (attempts_ <= retries_) {
        // Re-send the same payload with a fresh sequence number. A camera that
        // missed one datagram usually answers the next.
        inFlight_ = -1;
        transmit(inFlightPayload_);
        return;
    }
    inFlight_ = -1;
    attempts_ = 0;
    inFlightPayload_.clear();
    lastError_ = tr("The camera at %1 did not answer.").arg(address_);
    if (responded_) {
        responded_ = false;
        emit connectionChanged(false);
    }
    emit commandFailed(lastError_);
    pump();
}

} // namespace mixvera::ui
