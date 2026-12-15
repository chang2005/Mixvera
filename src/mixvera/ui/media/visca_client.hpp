#pragma once

#include <QByteArray>
#include <QHostAddress>
#include <QObject>
#include <QQueue>
#include <QString>
#include <QStringList>

class QTimer;
class QUdpSocket;

namespace mixvera::ui {

/// VISCA over IP (UDP 52381) command framing.
///
/// A VISCA-over-IP datagram is an 8 byte header followed by the classic VISCA
/// payload: payload type 0x0100 for a command, 0x0111 for a reply, a big-endian
/// payload length and a big-endian sequence number that the camera echoes.
/// These helpers are pure so the framing can be tested without a socket.
QByteArray viscaPacket(const QByteArray& payload, quint32 sequence);

/// Splits a datagram into its header fields and payload. Returns false when the
/// datagram is shorter than the header or the length field does not match.
bool parseViscaPacket(const QByteArray& datagram, quint8* payloadType, quint32* sequence,
    QByteArray* payload);

/// One pan/tilt move, in VISCA's 1..24 speed units and its direction codes.
QByteArray viscaPanTilt(int panSpeed, int tiltSpeed, int panDir, int tiltDir);
/// Stops the head.
QByteArray viscaPanTiltStop();
QByteArray viscaHome();
QByteArray viscaZoom(int speed, bool tele);
QByteArray viscaZoomStop();
QByteArray viscaFocus(int speed, bool near);
QByteArray viscaFocusStop();
/// `preset` is 0..127. `store` writes the camera's current position into it.
QByteArray viscaPreset(int preset, bool store);

/// Async VISCA over IP client.
///
/// Only one command is in flight at a time: a camera that receives a burst
/// faster than it answers drops commands, so the queue paces itself on the
/// reply. A command that is not acknowledged within `timeoutMs` is retried up
/// to `retries` times and then reported, so a camera that is powered off does
/// not wedge the queue forever.
class ViscaClient final : public QObject {
    Q_OBJECT

public:
    explicit ViscaClient(QObject* parent = nullptr);
    ~ViscaClient() override;

    /// The camera's address and port. An empty address disables the client.
    void setEndpoint(const QString& address, quint16 port = 52381);
    QString address() const { return address_; }
    quint16 port() const { return port_; }

    void setTimeoutMs(int ms);
    int timeoutMs() const { return timeoutMs_; }
    void setRetries(int retries);
    int retries() const { return retries_; }

    /// Queues a payload. Returns false when no endpoint is configured.
    bool send(const QByteArray& payload);
    /// Queues a command and drops anything already waiting. Used for the stop
    /// command and for preset recalls, where an old move must not run first.
    bool sendNow(const QByteArray& payload);
    void clearQueue();

    int queued() const { return queue_.size(); }
    bool busy() const { return inFlight_ >= 0; }
    /// Commands sent since construction; the UI uses it to stay under 30/s.
    int sentCount() const { return sentCount_; }
    /// Last error, empty while the camera answers.
    QString lastError() const { return lastError_; }
    /// True once any reply arrived, so the UI can say "connected".
    bool responded() const { return responded_; }

signals:
    /// A reply arrived. `accepted` is false when the camera refused the command
    /// (VISCA completion messages carry a socket error in the low nibble).
    void replyReceived(bool accepted);
    /// A command ran out of retries, or the socket failed.
    void commandFailed(QString message);
    /// The first reply arrived, or the client lost the camera.
    void connectionChanged(bool connected);

private:
    void pump();
    void transmit(const QByteArray& payload);
    void readPending();
    void onTimeout();

    QUdpSocket* socket_ = nullptr;
    QTimer* timer_ = nullptr;
    QQueue<QByteArray> queue_;
    QString address_;
    quint16 port_ = 52381;
    int timeoutMs_ = 1000;
    int retries_ = 3;
    int attempts_ = 0;
    quint32 sequence_ = 0;
    /// Sequence of the command waiting for a reply, or -1 when the client is
    /// idle. The camera echoes it, so a stale reply cannot release a newer
    /// command.
    int inFlight_ = -1;
    /// The command being retried; kept so a timeout can re-send it.
    QByteArray inFlightPayload_;
    int sentCount_ = 0;
    bool responded_ = false;
    QString lastError_;
};

} // namespace mixvera::ui
