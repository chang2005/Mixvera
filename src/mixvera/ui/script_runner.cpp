#include "mixvera/ui/script_runner.hpp"

#include <QJSValue>
#include <QJSValueIterator>

#include <utility>

namespace mixvera::ui {

ScriptRunner::ScriptRunner(QObject* parent)
    : QObject(parent)
{
    // The bridge object lives on the C++ side for the whole lifetime of the
    // runner. Without an explicit CppOwnership the JavaScript engine may take
    // ownership of an unparented runner and delete it during teardown.
    QJSEngine::setObjectOwnership(this, QJSEngine::CppOwnership);
    engine_.globalObject().setProperty(QStringLiteral("mixvera"), engine_.newQObject(this));
}

bool ScriptRunner::run(const QString& script, QString* error)
{
    log_.clear();
    const QJSValue result = engine_.evaluate(script);
    if (result.isError()) {
        if (error) {
            *error = tr("Line %1: %2")
                         .arg(result.property(QStringLiteral("lineNumber")).toInt())
                         .arg(result.toString());
        }
        return false;
    }
    return true;
}

bool ScriptRunner::cut(const QString& input)
{
    return handler_ && handler_(QStringLiteral("cut"), input, {}, 0);
}

bool ScriptRunner::autoTransition(const QString& input)
{
    return handler_ && handler_(QStringLiteral("auto"), input, {}, 0);
}

bool ScriptRunner::preview(const QString& input)
{
    return handler_ && handler_(QStringLiteral("preview"), input, {}, 0);
}

bool ScriptRunner::overlay(const QString& input, int layer, bool enabled)
{
    return handler_
        && handler_(enabled ? QStringLiteral("overlayOn") : QStringLiteral("overlayOff"), input,
            {}, layer);
}

bool ScriptRunner::setTitle(const QString& input, const QString& text)
{
    return handler_ && handler_(QStringLiteral("setTitle"), input, text, 0);
}

bool ScriptRunner::snapshot()
{
    return handler_ && handler_(QStringLiteral("snapshot"), {}, {}, 0);
}

bool ScriptRunner::record(bool enabled)
{
    return handler_ && handler_(enabled ? QStringLiteral("startRecording")
                                        : QStringLiteral("stopRecording"),
        {}, {}, 0);
}

bool ScriptRunner::stream(bool enabled)
{
    return handler_ && handler_(enabled ? QStringLiteral("startStreaming")
                                        : QStringLiteral("stopStreaming"),
        {}, {}, 0);
}

bool ScriptRunner::alert(const QString& text)
{
    return handler_ && handler_(QStringLiteral("alert"), {}, text, 0);
}

void ScriptRunner::log(const QString& message)
{
    log_.append(message);
}

QString ScriptRunner::status() const
{
    return log_.isEmpty() ? QStringLiteral("script host ready")
                          : log_.join(QStringLiteral("\n"));
}

} // namespace mixvera::ui
