#pragma once

#include "mixvera/core/project.hpp"
#include "mixvera/ui/shortcut_bindings.hpp"
#include "mixvera/ui/theme.hpp"

#include <QColor>
#include <QJsonObject>
#include <QMainWindow>
#include <QPoint>
#include <QPointF>
#include <QSize>
#include <QStringList>

#include <functional>
#include <memory>
#include <vector>

class QAction;
class QImage;
class QPushButton;
class QLabel;
class QMenu;
class QPushButton;

namespace mixvera::ui {

class StageView;
class TransitionBar;
class ScenePanel;
class InputPanel;
class MixerPanel;
class StatusBar;
class Compositor;
class Recorder;
class AudioMeter;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(bool restoreSession = true, QWidget* parent = nullptr);
    ~MainWindow() override;

    /// Loads a project file into the live session (used by --project).
    bool loadProject(const QString& path);

    /// Shows or hides the audio mixer dock (used by --show-mixer and presets).
    void setMixerVisible(bool visible);

    /// Current keyboard bindings, including any saved overrides.
    std::vector<ShortcutBinding> shortcutBindings() const;

    /// Switches the show canvas, including square and portrait sizes. The
    /// compositor, monitors and project follow immediately. Pass persist=false
    /// for screenshot or command line overrides that should not touch the
    /// saved project.
    void setCanvasSize(int width, int height, bool persist = true);
    /// Selects the landscape or portrait display mode, preserving the current
    /// long and short sides (a square canvas expands to 16:9 in that direction).
    void setCanvasMode(bool portrait, bool persist = true);
    QSize canvasSize() const;

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    void buildLayout();
    void buildMenus();
    void connectSignals();

    void applyProject(core::Project project);
    void persistProject();
    void writeSession();
    void syncProjectFromServices();
    void schedulePersist();
    QString projectPath() const;
    QString sessionPath() const;
    QString presetDirectory() const;

    void updateWindowTitle();
    void markModified();
    bool maybeSavePreset();
    bool savePreset(bool saveAs);
    void openProjectFile(const QString& path);
    void rememberRecentProject(const QString& path);
    void rebuildRecentMenu();
    void setPresetFolder();
    void locateMissingMedia(core::Project& project);

    QAction* addShortcutAction(QMenu* menu, const QString& action, const QString& menuText,
        const QString& label, const QKeySequence& defaultKey,
        std::function<void()> handler,
        Qt::ShortcutContext context = Qt::WindowShortcut);
    void registerShortcutAction(QAction* action, const QString& id, const QString& label,
        const QKeySequence& defaultKey, Qt::ShortcutContext context = Qt::WindowShortcut);
    void loadShortcutSettings();
    void applyShortcutBindings(const std::vector<ShortcutBinding>& bindings);

    void applyTheme(theme::ThemeId id);

    void refreshPanels();
    void refreshStage();
    void refreshThumbnails();
    void refreshStatus();
    void refreshMixer();

    void tick();
    void onCut();
    void onAuto();
    void onPtz();
    void setTelestratorActive(bool active);
    void onStrokeStarted(QPointF point);
    void onStrokeMoved(QPointF point);
    void onStrokeEnded();
    void onTbarMoved(float position);
    void onTbarReleased();
    void onFtbToggled(bool engaged);

    void onOverlayToggled(int layer);
    void onOverlaySettings();
    void showOverlayMenu(int layer, const QPoint& globalPos);
    void onOverlayAssigned(const QString& id, int layer);
    void onOverlayCleared(const QString& id);
    void setOverlay(int layer, const std::string& inputId, bool enabled);
    void refreshOverlayButtons();
    void onSnapshot();

    void onSceneSelected(const QString& id);
    void onSceneActivated(const QString& id);
    void onSceneAdd();
    void onSceneDuplicate();
    void onSceneRemove();
    void onSceneRenamed(const QString& id, const QString& name);
    void onSourceSelected(const QString& id);
    void onSourceAdd();
    void onSourceRemove();
    void onSourceMove(const QString& id, int delta);
    void onSourceVisibility(const QString& id, bool visible);

    void onAddInput();
    void onInputActivated(const QString& id);
    void onInputPreview(const QString& id);
    void onInputCut(const QString& id);
    void onInputAddToScene(const QString& id);
    void onInputRemove(const QString& id);
    void onInputProperties(const QString& id);

    void onRecordToggled(bool start);
    void onStreamToggled(bool start);
    void onSettings();
    void applyAppSettings();
    void triggerEvent(const QString& event, const std::string& inputId = {});
    bool performCommand(const QString& action, const QString& input, const QString& text,
        int number);
    void showAlert(const QString& text, int durationMs, int layer, const QColor& colour);
    QJsonObject webStatus() const;
    std::string resolveInput(const QString& nameOrId) const;
    void openMultiCorder();
    void startMultiCorder(const QStringList& ids, const QString& folder);
    void stopMultiCorder();
    void updateMultiCorderStatus();

    void onPlaylist();
    void startPlaylist();
    void stopPlaylist();
    void playlistNext();
    void playlistPrevious();
    void playlistActivate(int index, bool first);

    void toggleExternalOutput();
    void openExternalOutput();
    void closeExternalOutput();
    void refreshMultiview(const QImage& program, const QImage& preview);

    void cutTo(const std::string& id);
    void previewInput(const std::string& id);
    void resetTransition();

    QString outputDirectory() const;
    QString nameOf(const std::string& id) const;

private slots:
    void onChromaKey(const QString& id, const QString& mode);
    void onTitleAction(const QString& id, const QString& action);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace mixvera::ui