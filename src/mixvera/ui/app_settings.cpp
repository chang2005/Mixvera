#include "mixvera/ui/app_settings.hpp"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QSettings>

#include <algorithm>

namespace mixvera::ui {

namespace {

const char* kDefaultScript =
    "// Mixvera script host (JavaScript).\n"
    "// mixvera.log(\"Program: \" + mixvera.status());\n"
    "// mixvera.preview(\"input-id\");\n"
    "// mixvera.autoTransition();\n"
    "// mixvera.record(true);\n";

QString settingsString(QSettings& settings, const char* key, const QString& fallback = {})
{
    return settings.value(QString::fromLatin1(key), fallback).toString();
}

int settingsInt(QSettings& settings, const char* key, int fallback, int minimum, int maximum)
{
    return std::clamp(settings.value(QString::fromLatin1(key), fallback).toInt(), minimum,
        maximum);
}

bool settingsBool(QSettings& settings, const char* key, bool fallback)
{
    return settings.value(QString::fromLatin1(key), fallback).toBool();
}

QJsonObject activatorToJson(const ActivatorRule& rule)
{
    QJsonObject object;
    object.insert("enabled", rule.enabled);
    object.insert("event", rule.event);
    object.insert("triggerInput", rule.triggerInput);
    object.insert("action", rule.action);
    object.insert("targetInput", rule.targetInput);
    object.insert("layer", rule.layer);
    return object;
}

ActivatorRule activatorFromJson(const QJsonObject& object)
{
    ActivatorRule rule;
    rule.enabled = object.value("enabled").toBool(true);
    rule.event = object.value("event").toString(rule.event);
    rule.triggerInput = object.value("triggerInput").toString();
    rule.action = object.value("action").toString(rule.action);
    rule.targetInput = object.value("targetInput").toString();
    rule.layer = std::clamp(object.value("layer").toInt(1), 1, 4);
    return rule;
}

QJsonArray activatorsToJson(const QVector<ActivatorRule>& rules)
{
    QJsonArray array;
    for (const auto& rule : rules) {
        array.append(activatorToJson(rule));
    }
    return array;
}

QVector<ActivatorRule> activatorsFromJson(const QJsonValue& value)
{
    QVector<ActivatorRule> rules;
    if (!value.isArray()) {
        return rules;
    }
    for (const auto& entry : value.toArray()) {
        if (entry.isObject()) {
            rules.append(activatorFromJson(entry.toObject()));
        }
    }
    return rules;
}

} // namespace

QString defaultScriptText()
{
    return QString::fromLatin1(kDefaultScript);
}

AppSettings AppSettings::load()
{
    QSettings settings;
    AppSettings result;

    result.defaultAlpha = settingsBool(settings, "inputs/defaultAlpha", false);
    result.defaultInterlaced = settingsBool(settings, "inputs/defaultInterlaced", false);
    result.autoAddToScene = settingsBool(settings, "inputs/autoAddToScene", true);
    result.autoPreviewOnAdd = settingsBool(settings, "inputs/autoPreviewOnAdd", true);

    result.previewFps = settingsInt(settings, "performance/previewFps", 0, 0, 120);
    result.thumbnailFps = settingsInt(settings, "performance/thumbnailFps", 5, 1, 30);
    result.decoderHwAccel = settingsString(settings, "decoders/hwAccel", "auto");
    if (result.decoderHwAccel != "auto" && result.decoderHwAccel != "d3d11va"
        && result.decoderHwAccel != "dxva2" && result.decoderHwAccel != "cuda"
        && result.decoderHwAccel != "qsv" && result.decoderHwAccel != "none") {
        result.decoderHwAccel = "auto";
    }

    result.audioInputDevice = settingsString(settings, "audio/inputDevice");
    result.audioOutputDevice = settingsString(settings, "audio/outputDevice");
    result.audioMonitor = settingsBool(settings, "audio/monitorEnabled", false);
    result.audioMonitorVolume = settingsInt(settings, "audio/monitorVolume", 100, 0, 100);
    result.masterGainDb = static_cast<float>(
        settingsInt(settings, "audio/masterGainDb", 0, -60, 12));
    result.masterMuted = settingsBool(settings, "audio/masterMuted", false);
    result.recordAudio = settingsBool(settings, "audio/recordAudio", true);

    result.webControllerEnabled = settingsBool(settings, "web/enabled", false);
    result.webControllerPort = settingsInt(settings, "web/port", 8089, 1024, 65535);
    result.webControllerAllowLan = settingsBool(settings, "web/allowLan", false);
    result.webControllerToken = settingsString(settings, "web/token");

    result.tallyEnabled = settingsBool(settings, "tally/enabled", false);
    result.tallyProtocol = settingsString(settings, "tally/protocol", "udp");
    result.tallyHost = settingsString(settings, "tally/host", "127.0.0.1");
    result.tallyPort = settingsInt(settings, "tally/port", 9000, 1, 65535);
    result.tallySerialPort = settingsString(settings, "tally/serialPort");
    result.tallyBaud = settingsInt(settings, "tally/baud", 9600, 1200, 921600);

    const QJsonDocument rulesDocument = QJsonDocument::fromJson(
        settings.value("activators/rules").toString().toUtf8());
    if (rulesDocument.isArray()) {
        result.activators = activatorsFromJson(rulesDocument.array());
    }

    result.scriptText = settingsString(settings, "scripting/text", defaultScriptText());

    result.alertText = settingsString(settings, "alerts/text");
    result.alertDurationMs = settingsInt(settings, "alerts/durationMs", 8000, 1000, 600000);
    result.alertLayer = settingsInt(settings, "alerts/layer", 4, 1, 4);
    result.alertColor = settingsString(settings, "alerts/color", "#ffcc33");

    return result;
}

void AppSettings::save() const
{
    QSettings settings;
    settings.setValue("inputs/defaultAlpha", defaultAlpha);
    settings.setValue("inputs/defaultInterlaced", defaultInterlaced);
    settings.setValue("inputs/autoAddToScene", autoAddToScene);
    settings.setValue("inputs/autoPreviewOnAdd", autoPreviewOnAdd);

    settings.setValue("performance/previewFps", previewFps);
    settings.setValue("performance/thumbnailFps", thumbnailFps);
    settings.setValue("decoders/hwAccel", decoderHwAccel);

    settings.setValue("audio/inputDevice", audioInputDevice);
    settings.setValue("audio/outputDevice", audioOutputDevice);
    settings.setValue("audio/monitorEnabled", audioMonitor);
    settings.setValue("audio/monitorVolume", audioMonitorVolume);
    settings.setValue("audio/masterGainDb", static_cast<int>(masterGainDb));
    settings.setValue("audio/masterMuted", masterMuted);
    settings.setValue("audio/recordAudio", recordAudio);

    settings.setValue("web/enabled", webControllerEnabled);
    settings.setValue("web/port", webControllerPort);
    settings.setValue("web/allowLan", webControllerAllowLan);
    settings.setValue("web/token", webControllerToken);

    settings.setValue("tally/enabled", tallyEnabled);
    settings.setValue("tally/protocol", tallyProtocol);
    settings.setValue("tally/host", tallyHost);
    settings.setValue("tally/port", tallyPort);
    settings.setValue("tally/serialPort", tallySerialPort);
    settings.setValue("tally/baud", tallyBaud);

    settings.setValue("activators/rules", QString::fromUtf8(
        QJsonDocument(activatorsToJson(activators)).toJson(QJsonDocument::Compact)));

    settings.setValue("scripting/text", scriptText);

    settings.setValue("alerts/text", alertText);
    settings.setValue("alerts/durationMs", alertDurationMs);
    settings.setValue("alerts/layer", alertLayer);
    settings.setValue("alerts/color", alertColor);
}

QJsonObject AppSettings::toJson() const
{
    QJsonObject inputs;
    inputs.insert("defaultAlpha", defaultAlpha);
    inputs.insert("defaultInterlaced", defaultInterlaced);
    inputs.insert("autoAddToScene", autoAddToScene);
    inputs.insert("autoPreviewOnAdd", autoPreviewOnAdd);

    QJsonObject performance;
    performance.insert("previewFps", previewFps);
    performance.insert("thumbnailFps", thumbnailFps);
    performance.insert("decoderHwAccel", decoderHwAccel);

    QJsonObject audio;
    audio.insert("inputDevice", audioInputDevice);
    audio.insert("outputDevice", audioOutputDevice);
    audio.insert("monitor", audioMonitor);
    audio.insert("volume", audioMonitorVolume);
    audio.insert("masterGainDb", static_cast<int>(masterGainDb));
    audio.insert("masterMuted", masterMuted);
    audio.insert("recordAudio", recordAudio);

    QJsonObject web;
    web.insert("enabled", webControllerEnabled);
    web.insert("port", webControllerPort);
    web.insert("allowLan", webControllerAllowLan);
    web.insert("token", webControllerToken);

    QJsonObject tally;
    tally.insert("enabled", tallyEnabled);
    tally.insert("protocol", tallyProtocol);
    tally.insert("host", tallyHost);
    tally.insert("port", tallyPort);
    tally.insert("serialPort", tallySerialPort);
    tally.insert("baud", tallyBaud);

    QJsonObject alerts;
    alerts.insert("text", alertText);
    alerts.insert("durationMs", alertDurationMs);
    alerts.insert("layer", alertLayer);
    alerts.insert("color", alertColor);

    QJsonObject root;
    root.insert("inputs", inputs);
    root.insert("performance", performance);
    root.insert("audio", audio);
    root.insert("web", web);
    root.insert("tally", tally);
    root.insert("activators", activatorsToJson(activators));
    root.insert("scripting", scriptText);
    root.insert("alerts", alerts);
    return root;
}

void AppSettings::fromJson(const QJsonObject& object)
{
    const QJsonObject inputs = object.value("inputs").toObject();
    defaultAlpha = inputs.value("defaultAlpha").toBool(defaultAlpha);
    defaultInterlaced = inputs.value("defaultInterlaced").toBool(defaultInterlaced);
    autoAddToScene = inputs.value("autoAddToScene").toBool(autoAddToScene);
    autoPreviewOnAdd = inputs.value("autoPreviewOnAdd").toBool(autoPreviewOnAdd);

    const QJsonObject performance = object.value("performance").toObject();
    previewFps = std::clamp(performance.value("previewFps").toInt(previewFps), 0, 120);
    thumbnailFps = std::clamp(performance.value("thumbnailFps").toInt(thumbnailFps), 1, 30);
    const QString acceleration = performance.value("decoderHwAccel").toString(decoderHwAccel);
    if (acceleration == "auto" || acceleration == "d3d11va" || acceleration == "dxva2"
        || acceleration == "cuda" || acceleration == "qsv" || acceleration == "none") {
        decoderHwAccel = acceleration;
    }

    const QJsonObject audio = object.value("audio").toObject();
    audioInputDevice = audio.value("inputDevice").toString(audioInputDevice);
    audioOutputDevice = audio.value("outputDevice").toString(audioOutputDevice);
    audioMonitor = audio.value("monitor").toBool(audioMonitor);
    audioMonitorVolume = std::clamp(audio.value("volume").toInt(audioMonitorVolume), 0, 100);
    masterGainDb = static_cast<float>(std::clamp(audio.value("masterGainDb")
            .toInt(static_cast<int>(masterGainDb)), -60, 12));
    masterMuted = audio.value("masterMuted").toBool(masterMuted);
    recordAudio = audio.value("recordAudio").toBool(recordAudio);

    const QJsonObject web = object.value("web").toObject();
    webControllerEnabled = web.value("enabled").toBool(webControllerEnabled);
    webControllerPort = std::clamp(web.value("port").toInt(webControllerPort), 1024, 65535);
    webControllerAllowLan = web.value("allowLan").toBool(webControllerAllowLan);
    webControllerToken = web.value("token").toString(webControllerToken);

    const QJsonObject tally = object.value("tally").toObject();
    tallyEnabled = tally.value("enabled").toBool(tallyEnabled);
    tallyProtocol = tally.value("protocol").toString(tallyProtocol);
    tallyHost = tally.value("host").toString(tallyHost);
    tallyPort = std::clamp(tally.value("port").toInt(tallyPort), 1, 65535);
    tallySerialPort = tally.value("serialPort").toString(tallySerialPort);
    tallyBaud = std::clamp(tally.value("baud").toInt(tallyBaud), 1200, 921600);

    if (object.contains("activators")) {
        activators = activatorsFromJson(object.value("activators"));
    }

    if (object.contains("scripting")) {
        scriptText = object.value("scripting").toString(scriptText);
    }

    const QJsonObject alerts = object.value("alerts").toObject();
    alertText = alerts.value("text").toString(alertText);
    alertDurationMs = std::clamp(alerts.value("durationMs").toInt(alertDurationMs), 1000, 600000);
    alertLayer = std::clamp(alerts.value("layer").toInt(alertLayer), 1, 4);
    alertColor = alerts.value("color").toString(alertColor);
}

} // namespace mixvera::ui
