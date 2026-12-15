#pragma once

#include "mixvera/ui/app_settings.hpp"
#include "mixvera/ui/shortcut_bindings.hpp"
#include "mixvera/ui/theme.hpp"

#include <QColor>
#include <QDialog>
#include <QString>

#include <vector>

class QCheckBox;
class QComboBox;
class QFrame;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class QSpinBox;
class QStackedWidget;
class QTableWidget;

namespace mixvera::ui {

/// Settings window: category navigation on the left, a stacked page
/// on the right and a footer with Cancel / OK. Theme cards preview live on the
/// running window; Cancel restores the previous theme.
class SettingsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit SettingsDialog(QWidget* parent = nullptr);

    void setValues(int width, int height, int fps, const QString& recordingDirectory,
        const QString& streamUrl, const QString& streamKey,
        int recordingBitrateKbps = 6000, const QString& recordingContainer = "mp4",
        bool recordingFragmented = false);

    int canvasWidth() const;
    int canvasHeight() const;
    int fps() const;
    QString recordingDirectory() const;
    QString streamUrl() const;
    QString streamKey() const;
    int recordingBitrateKbps() const;
    QString recordingContainer() const;
    bool recordingFragmented() const;

    void setExternalOutput(int screenIndex, bool alwaysOnTop, bool hideCursor);
    int externalScreen() const;
    bool externalAlwaysOnTop() const;
    bool externalHideCursor() const;

    QString language() const;
    void setLanguage(const QString& code);

    theme::ThemeId theme() const;
    void setTheme(theme::ThemeId id);

    bool restoreSession() const;

    /// Fills the Shortcuts page with the live bindings. The dialog edits
    /// copies; MainWindow applies them after OK.
    void setShortcuts(const std::vector<ShortcutBinding>& bindings);
    std::vector<ShortcutBinding> shortcuts() const;

    /// Application settings shown by Options, Performance, Decoders, Audio
    /// Output, Web Controller, Tally, Activators, Scripting and Alerts.
    void setAppSettings(const AppSettings& settings);
    AppSettings appSettings() const;

public slots:
    void accept() override;

signals:
    void themePreviewRequested(mixvera::ui::theme::ThemeId id);
    void tallyTestRequested(const QString& message);
    void scriptRunRequested(const QString& script);
    void alertTestRequested(const QString& text, int durationMs, int layer,
        const QColor& colour);

private:
    QWidget* buildDisplayPage();
    QWidget* buildVideoPage();
    QWidget* buildAudioPage();
    QWidget* buildRecordingPage();
    QWidget* buildExternalPage();
    QWidget* buildShortcutsPage();
    QWidget* buildAboutPage();
    QWidget* buildOptionsPage();
    QWidget* buildPerformancePage();
    QWidget* buildDecodersPage();
    QWidget* buildAudioOutputPage();
    QWidget* buildWebControllerPage();
    QWidget* buildTallyPage();
    QWidget* buildActivatorsPage();
    QWidget* buildScriptingPage();
    QWidget* buildAlertsPage();
    QWidget* pageShell(const QString& title, const QString& hint, QWidget* content);

    void selectTheme(theme::ThemeId id, bool notify);
    void updateAspectLabel();
    void syncModeFromSize();
    void syncPresetFromSize();
    void addAdvanced(QWidget* widget);
    void setAdvancedVisible(bool visible);
    void addActivatorRow(const ActivatorRule& rule);
    void importSettings();
    void exportSettings();
    void resetDefaults();

    theme::ThemeId theme_ = theme::ThemeId::Charcoal;
    std::vector<std::pair<theme::ThemeId, QFrame*>> themeCards_;

    QListWidget* nav_ = nullptr;
    QStackedWidget* pages_ = nullptr;

    QComboBox* mode_ = nullptr;
    QComboBox* preset_ = nullptr;
    QSpinBox* width_ = nullptr;
    QSpinBox* height_ = nullptr;
    QComboBox* fps_ = nullptr;
    QLabel* aspect_ = nullptr;
    QComboBox* language_ = nullptr;
    QCheckBox* restoreSession_ = nullptr;
    QLineEdit* recordingDirectory_ = nullptr;
    QComboBox* recordingContainer_ = nullptr;
    QSpinBox* recordingBitrate_ = nullptr;
    QCheckBox* recordingFragmented_ = nullptr;
    QComboBox* externalScreen_ = nullptr;
    QCheckBox* externalAlwaysOnTop_ = nullptr;
    QCheckBox* externalHideCursor_ = nullptr;
    QLineEdit* streamUrl_ = nullptr;
    QLineEdit* streamKey_ = nullptr;
    QLabel* outputSize_ = nullptr;
    QComboBox* inputSize_ = nullptr;
    QLabel* previewSwatch_ = nullptr;
    QLabel* programSwatch_ = nullptr;

    QCheckBox* advanced_ = nullptr;
    QLabel* settingsStatus_ = nullptr;
    std::vector<QWidget*> advancedWidgets_;

    QTableWidget* shortcutTable_ = nullptr;
    QKeySequenceEdit* shortcutFinder_ = nullptr;
    std::vector<ShortcutBinding> shortcutBindings_;
    std::vector<QKeySequenceEdit*> shortcutEdits_;

    QCheckBox* defaultAlpha_ = nullptr;
    QCheckBox* defaultInterlaced_ = nullptr;
    QCheckBox* autoAddToScene_ = nullptr;
    QCheckBox* autoPreviewOnAdd_ = nullptr;
    QComboBox* previewFps_ = nullptr;
    QSpinBox* thumbnailFps_ = nullptr;
    QComboBox* decoderHwAccel_ = nullptr;
    QComboBox* audioInputDevice_ = nullptr;
    QComboBox* audioOutputDevice_ = nullptr;
    QCheckBox* audioMonitor_ = nullptr;
    QSpinBox* audioMonitorVolume_ = nullptr;
    QSlider* masterGain_ = nullptr;
    QCheckBox* masterMute_ = nullptr;
    QCheckBox* recordAudio_ = nullptr;
    QCheckBox* webEnabled_ = nullptr;
    QSpinBox* webPort_ = nullptr;
    QCheckBox* webAllowLan_ = nullptr;
    QLineEdit* webToken_ = nullptr;
    QCheckBox* tallyEnabled_ = nullptr;
    QComboBox* tallyProtocol_ = nullptr;
    QLineEdit* tallyHost_ = nullptr;
    QSpinBox* tallyPort_ = nullptr;
    QComboBox* tallySerialPort_ = nullptr;
    QComboBox* tallyBaud_ = nullptr;
    QTableWidget* activatorTable_ = nullptr;
    QPlainTextEdit* scriptText_ = nullptr;
    QLineEdit* alertText_ = nullptr;
    QSpinBox* alertDuration_ = nullptr;
    QSpinBox* alertLayer_ = nullptr;
    QPushButton* alertColour_ = nullptr;
    QColor alertColourValue_ = QColor("#ffcc33");
};

} // namespace mixvera::ui
