#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTcpServer>

#include <functional>
#include <memory>

class QTcpSocket;

namespace mixvera::ui {

/// Local HTTP remote control for the switcher. The status provider
/// and command handler are supplied by MainWindow so this class owns only the
/// HTTP transport and the touch friendly page. The server speaks a small,
/// deliberately simple subset of HTTP/1.1 on QTcpServer so Mixvera does not
/// depend on the optional Qt HttpServer/WebSockets modules.
class WebController final : public QObject {
    Q_OBJECT

public:
    using StatusProvider = std::function<QJsonObject()>;
    using CommandHandler
        = std::function<bool(const QString& action, const QString& input, const QString& text,
            int number)>;

    explicit WebController(QObject* parent = nullptr);
    ~WebController() override;

    void setCallbacks(StatusProvider status, CommandHandler command);
    bool start(bool allowLan, int port, const QString& token, QString* error);
    void stop();
    bool running() const { return tcp_ && tcp_->isListening(); }
    int port() const;
    QString token() const { return token_; }

private:
    void acceptConnection();
    void readRequest(QTcpSocket* socket, const std::shared_ptr<QByteArray>& buffer,
        const std::shared_ptr<bool>& handled);
    void handle(QTcpSocket* socket, const QByteArray& method, const QByteArray& target,
        const QByteArray& authorization);
    QByteArray page() const;

    std::unique_ptr<QTcpServer> tcp_;
    StatusProvider status_;
    CommandHandler command_;
    QString token_;
};

} // namespace mixvera::ui
