#pragma once

#include <QImage>
#include <QString>
#include <QStringList>

#include <memory>

namespace mixvera::ui {

/// True when a standard NDI runtime is installed. Mixvera does not bundle the
/// NDI runtime; the optional Processing.NDI.Lib.x64.dll is loaded at runtime.
bool ndiRuntimeAvailable(QString* runtimePath = nullptr);

/// NDI sources visible on the local network. The call blocks for at most
/// timeoutMs and is intended for the Add Input dialog refresh button.
QStringList ndiSourceNames(unsigned timeoutMs = 1200, QString* error = nullptr);

/// Minimal NDI receive wrapper. The implementation is hidden so the rest of
/// the UI does not depend on NDI types.
class NdiReceiver final {
public:
    NdiReceiver();
    ~NdiReceiver();

    NdiReceiver(const NdiReceiver&) = delete;
    NdiReceiver& operator=(const NdiReceiver&) = delete;

    bool open(const QString& sourceName, QString* error, const QString& localName = {});
    void close();

    QImage frame();
    QString detail() const;
    QString lastError() const { return error_; }
    bool connected() const { return receiver_ != nullptr; }

private:
    struct Private;
    std::unique_ptr<Private> d_;
    void* receiver_ = nullptr;
    QImage latest_;
    QString sourceName_;
    QString error_;
};

} // namespace mixvera::ui
