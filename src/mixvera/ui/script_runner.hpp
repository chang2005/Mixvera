#pragma once

#include <QJSEngine>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace mixvera::ui {

/// Small JavaScript host exposed to the Scripting settings page. The bridge
/// object is available as `mixvera` inside the script.
class ScriptRunner final : public QObject {
    Q_OBJECT

public:
    using Handler
        = std::function<bool(const QString& action, const QString& input, const QString& text,
            int number)>;

    explicit ScriptRunner(QObject* parent = nullptr);

    void setHandler(Handler handler) { handler_ = std::move(handler); }
    bool run(const QString& script, QString* error);
    QStringList log() const { return log_; }

    Q_INVOKABLE bool cut(const QString& input);
    Q_INVOKABLE bool autoTransition(const QString& input = {});
    Q_INVOKABLE bool preview(const QString& input);
    Q_INVOKABLE bool overlay(const QString& input, int layer, bool enabled);
    Q_INVOKABLE bool setTitle(const QString& input, const QString& text);
    Q_INVOKABLE bool snapshot();
    Q_INVOKABLE bool record(bool enabled);
    Q_INVOKABLE bool stream(bool enabled);
    Q_INVOKABLE bool alert(const QString& text);
    Q_INVOKABLE void log(const QString& message);
    Q_INVOKABLE QString status() const;

private:
    QJSEngine engine_;
    Handler handler_;
    QStringList log_;
};

} // namespace mixvera::ui
