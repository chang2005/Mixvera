#pragma once

#include <QJsonObject>
#include <QString>
#include <QVector>

namespace mixvera::ui {

/// One event driven activator rule. Events are emitted by the workspace;
/// actions run through the same code paths as the toolbar and shortcuts.
struct ActivatorRule {
    bool enabled = true;
    QString event = QStringLiteral("program.changed");
    QString triggerInput; ///< empty means any input / not input specific
    QString action = QStringLiteral("snapshot");
    QString targetInput; ///< input used by cut / auto / overlay actions
    int layer = 1;
};

/// Preferences that are application scoped rather than stored in the project
/// file. SettingsDialog edits a copy; MainWindow saves and applies it.
/// Sample script shown by the Scripting page and used before any user script
/// has been saved.
QString defaultScriptText();

struct AppSettings {
    // Input defaults offered by the Add Input dialog.
    bool defaultAlpha = false;
    bool defaultInterlaced = false;
    bool autoAddToScene = true;
    bool autoPreviewOnAdd = true;

    // Preview / performance tuning. previewFps == 0 follows the project fps.
    int previewFps = 0;
    int thumbnailFps = 5;
    QString decoderHwAccel = QStringLiteral("auto");

    // Audio monitoring. The meter always follows the chosen input device;
    // monitor playback is optional to avoid feedback on loudspeakers.
    QString audioInputDevice;
    QString audioOutputDevice;
    bool audioMonitor = false;
    int audioMonitorVolume = 100;

    /// Programme bus. Master gain trims every channel; muting silences the
    /// recording and stream without touching the channel faders.
    float masterGainDb = 0.0F;
    bool masterMuted = false;
    /// Include the programme mix in recordings and streams.
    bool recordAudio = true;

    // Local HTTP remote.
    bool webControllerEnabled = false;
    int webControllerPort = 8089;
    bool webControllerAllowLan = false;
    QString webControllerToken;

    // Network or serial tally.
    bool tallyEnabled = false;
    QString tallyProtocol = QStringLiteral("udp");
    QString tallyHost = QStringLiteral("127.0.0.1");
    int tallyPort = 9000;
    QString tallySerialPort;
    int tallyBaud = 9600;

    QVector<ActivatorRule> activators;

    // Saved script shown by the Scripting page.
    QString scriptText;

    // Alert overlay defaults.
    QString alertText;
    int alertDurationMs = 8000;
    int alertLayer = 4;
    QString alertColor = QStringLiteral("#ffcc33");

    static AppSettings load();
    void save() const;
    QJsonObject toJson() const;
    void fromJson(const QJsonObject& object);
};

} // namespace mixvera::ui
