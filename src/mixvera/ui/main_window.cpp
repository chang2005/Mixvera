#include "mixvera/ui/main_window.hpp"

#include "mixvera/core/application.hpp"
#include "mixvera/services/audio_service.hpp"
#include "mixvera/services/input_service.hpp"
#include "mixvera/services/data_source_service.hpp"
#include "mixvera/services/ptz_service.hpp"
#include "mixvera/services/switcher_service.hpp"
#include "mixvera/services/transition_service.hpp"
#include "mixvera/ui/add_input_dialog.hpp"
#include "mixvera/ui/alert_overlay.hpp"
#include "mixvera/ui/app_settings.hpp"
#include "mixvera/ui/input_panel.hpp"
#include "mixvera/ui/media/audio_engine.hpp"
#include "mixvera/ui/media/audio_meter.hpp"
#include "mixvera/ui/media/audio_monitor.hpp"
#include "mixvera/ui/media/chroma_key.hpp"
#include "mixvera/ui/media/compositor.hpp"
#include "mixvera/ui/media/recorder.hpp"
#include "mixvera/ui/media/replay_buffer.hpp"
#include "mixvera/ui/media/stinger_transition.hpp"
#include "mixvera/ui/media/data_binding.hpp"
#include "mixvera/ui/media/telestrator.hpp"
#include "mixvera/ui/media/visca_client.hpp"
#include "mixvera/ui/media/stream_output.hpp"
#include "mixvera/ui/media/title_package.hpp"
#include "mixvera/ui/mixer_panel.hpp"
#include "mixvera/ui/multicorder_dialog.hpp"
#include "mixvera/ui/multiview_window.hpp"
#include "mixvera/ui/overlay_settings_dialog.hpp"
#include "mixvera/ui/playlist_dialog.hpp"
#include "mixvera/ui/program_output_window.hpp"
#include "mixvera/ui/ptz_dialog.hpp"
#include "mixvera/ui/recording_info_dialog.hpp"
#include "mixvera/ui/scene_panel.hpp"
#include "mixvera/ui/script_runner.hpp"
#include "mixvera/ui/settings_dialog.hpp"
#include "mixvera/ui/stage_view.hpp"
#include "mixvera/ui/status_bar.hpp"
#include "mixvera/ui/tally_service.hpp"
#include "mixvera/ui/theme.hpp"
#include "mixvera/ui/title_element_dialog.hpp"
#include "mixvera/ui/transition_bar.hpp"
#include "mixvera/ui/web_controller.hpp"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QLineEdit>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStandardPaths>
#include <QUrl>
#include <QStatusBar>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>

namespace mixvera::ui {

namespace {

QLabel* makeLabel(const QString& text, const char* objectName, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(QString::fromLatin1(objectName));
    return label;
}

QString kindPrefix(core::InputKind kind)
{
    switch (kind) {
    case core::InputKind::ScreenCapture:
        return QStringLiteral("screen");
    case core::InputKind::WindowCapture:
        return QStringLiteral("window");
    case core::InputKind::Camera:
        return QStringLiteral("camera");
    case core::InputKind::Image:
        return QStringLiteral("image");
    case core::InputKind::MediaFile:
        return QStringLiteral("media");
    case core::InputKind::Photos:
        return QStringLiteral("photos");
    case core::InputKind::ImageSequence:
        return QStringLiteral("sequence");
    case core::InputKind::VideoPlaylist:
        return QStringLiteral("playlist");
    case core::InputKind::VideoDelay:
        return QStringLiteral("delay");
    case core::InputKind::Title:
        return QStringLiteral("title");
    case core::InputKind::Color:
        return QStringLiteral("colour");
    case core::InputKind::TestPattern:
        return QStringLiteral("pattern");
    case core::InputKind::Ndi:
        return QStringLiteral("ndi");
    case core::InputKind::Stream:
        return QStringLiteral("stream");
    case core::InputKind::Dvd:
        return QStringLiteral("dvd");
    case core::InputKind::PowerPoint:
        return QStringLiteral("powerpoint");
    case core::InputKind::VirtualSet:
        return QStringLiteral("virtualset");
    case core::InputKind::Browser:
        return QStringLiteral("browser");
    case core::InputKind::Replay:
        return QStringLiteral("replay");
    default:
        return QStringLiteral("input");
    }
}

void setLivePill(QLabel* pill, bool live)
{
    if (pill->property("live").toBool() == live) {
        return;
    }
    pill->setProperty("live", live);
    pill->style()->unpolish(pill);
    pill->style()->polish(pill);
}

} // namespace

struct MainWindow::Impl {
    services::InputService* inputService = nullptr;
    services::SwitcherService* switcher = nullptr;
    services::TransitionService* transition = nullptr;
    services::AudioService* audio = nullptr;

    core::Project project;
    std::unique_ptr<Compositor> compositor;
    Recorder* recorder = nullptr;
    AudioMeter* meter = nullptr;
    AudioEngine* audioEngine = nullptr;
    std::unique_ptr<WebController> webController;
    std::unique_ptr<TallyService> tally;
    std::unique_ptr<ScriptRunner> script;
    AlertOverlay alert;
    AppSettings settings;
    QString appliedDecoder;

    MultiCorderDialog* multiCorderDialog = nullptr;
    QPushButton* multiCorderButton = nullptr;
    std::map<std::string, std::unique_ptr<Recorder>> multiCorders;
    QString multiCorderFolder;
    std::string lastProgramId;
    std::string lastPreviewId;
    QString lastTallyProgram;
    QString lastTallyPreview;
    bool activatorRunning = false;

    QImage cachedPreview;
    int previewCounter = 0;

    StageView* program = nullptr;
    StageView* preview = nullptr;
    TransitionBar* transitionBar = nullptr;
    ScenePanel* scenes = nullptr;
    InputPanel* inputsPanel = nullptr;
    MixerPanel* mixer = nullptr;
    StatusBar* status = nullptr;
    QSplitter* workspace = nullptr;
    QToolButton* scenesToggle = nullptr;
    QToolButton* mixerToggle = nullptr;
    QAction* landscapeAction = nullptr;
    QAction* portraitAction = nullptr;

    QLabel* projectLabel = nullptr;
    QLabel* recPill = nullptr;
    QLabel* streamPill = nullptr;
    QPushButton* recordButton = nullptr;
    QPushButton* streamButton = nullptr;
    QPushButton* playlistButton = nullptr;
    QPushButton* externalButton = nullptr;
    ProgramOutputWindow* outputWindow = nullptr;
    MultiviewWindow* multiviewWindow = nullptr;
    QAction* externalAction = nullptr;
    QAction* multiviewAction = nullptr;
    std::map<std::string, QImage> thumbnails;
    QPushButton* overlayButtons[4] = {nullptr, nullptr, nullptr, nullptr};
    QCheckBox* previewOverlaysToggle = nullptr;
    bool previewOverlays = false;
    QImage lastProgramFrame;

    QTimer* tickTimer = nullptr;
    QTimer* secondTimer = nullptr;
    QTimer* persistTimer = nullptr;

    QElapsedTimer autoClock;
    /// Plays the stinger clip. Null until a stinger run opens it, so the
    /// decoder only exists while the transition needs it.
    std::unique_ptr<StingerPlayer> stinger;
    /// PTZ over VISCA, and the named values titles bind.
    std::unique_ptr<ViscaClient> visca;
    std::unique_ptr<services::PtzService> ptz;
    std::unique_ptr<services::DataSourceService> dataSources;
    /// Annotations drawn over the programme.
    Telestrator telestrator;
    bool telestratorActive = false;
    QElapsedTimer telestratorClock;
    QAction* telestratorAction = nullptr;
    QElapsedTimer recordClock;
    QElapsedTimer playlistClock;
    QElapsedTimer overlayClocks[4];

    bool playlistRunning = false;
    int playlistIndex = -1;

    bool autoRunning = false;
    float position = 0.0F;
    bool ftb = false;
    int tickCount = 0;

    std::string selectedSceneId;
    std::string selectedSourceId;
    QString presetPath;
    QString recordingFile;
    quint16 recordingAudioPort = 0;
    /// Loopback audio feeds opened for the running stream targets. Each entry
    /// is closed when streaming stops so ffmpeg can finalise its output.
    std::vector<quint16> streamingAudioPorts;
    bool modified = false;
    QMenu* recentMenu = nullptr;
    std::vector<ShortcutBinding> shortcuts;
    std::map<QString, QAction*> shortcutActions;
};

MainWindow::MainWindow(bool restoreSession, QWidget* parent)
    : QMainWindow(parent)
    , impl_(std::make_unique<Impl>())
{
    updateWindowTitle();
    resize(1600, 960);
    setMinimumSize(1280, 760);

    // --theme wins for this run; otherwise remember the saved choice.
    QString themeKey = qApp->property("mixvera/theme").toString();
    if (themeKey.isEmpty()) {
        themeKey = QSettings().value("ui/theme").toString();
    }
    applyTheme(theme::themeFromKey(themeKey));

    auto& app = core::Application::instance();
    impl_->inputService = &app.services().get<services::InputService>();
    impl_->switcher = &app.services().get<services::SwitcherService>();
    impl_->transition = &app.services().get<services::TransitionService>();
    impl_->audio = &app.services().get<services::AudioService>();

    impl_->compositor = std::make_unique<Compositor>();
    impl_->visca = std::make_unique<ViscaClient>();
    impl_->ptz = std::make_unique<services::PtzService>(app.events(), impl_->visca.get());
    impl_->dataSources = std::make_unique<services::DataSourceService>(app.events(), this);
    impl_->recorder = new Recorder(this);
    impl_->meter = new AudioMeter(this);
    impl_->audioEngine = &programAudioEngine();
    impl_->webController = std::make_unique<WebController>(this);
    impl_->tally = std::make_unique<TallyService>(this);
    impl_->script = std::make_unique<ScriptRunner>(this);
    impl_->script->setHandler([this](const QString& action, const QString& input,
                                  const QString& text, int number) {
        return performCommand(action, input, text, number);
    });
    impl_->webController->setCallbacks([this] { return webStatus(); },
        [this](const QString& action, const QString& input, const QString& text, int number) {
            return performCommand(action, input, text, number);
        });
    programReplayBuffer().setEnabled(true);

    buildLayout();
    buildMenus();
    connectSignals();
    loadShortcutSettings();

    core::Project project = core::makeDefaultProject();
    if (restoreSession) {
        core::Project saved;
        if (core::loadProjectFile(saved, sessionPath().toStdString())) {
            project = saved;
        }
    }
    applyProject(project);
    impl_->settings = AppSettings::load();
    impl_->appliedDecoder = impl_->settings.decoderHwAccel;
    applyAppSettings();
    updateWindowTitle();

    impl_->tickTimer = new QTimer(this);
    impl_->tickTimer->setTimerType(Qt::PreciseTimer);
    impl_->tickTimer->setInterval(1000 / std::max(1, impl_->project.fps));
    connect(impl_->tickTimer, &QTimer::timeout, this, &MainWindow::tick);
    impl_->tickTimer->start();

    impl_->secondTimer = new QTimer(this);
    impl_->secondTimer->setInterval(500);
    connect(impl_->secondTimer, &QTimer::timeout, this, &MainWindow::refreshStatus);
    impl_->secondTimer->start();

    // Encoder fallbacks and reconnect notices are operator facing, so they go
    // to the status bar as well as the log.
    connect(impl_->recorder, &Recorder::streamMessage, this, [this](const QString& text) {
        statusBar()->showMessage(text, 12000);
    });
    connect(impl_->recorder, &Recorder::streamHealthChanged, this, &MainWindow::refreshStatus);

    // Fader drags emit many values; writing the project JSON on every step
    // would stall the UI thread, so coalesce the writes.
    impl_->persistTimer = new QTimer(this);
    impl_->persistTimer->setSingleShot(true);
    impl_->persistTimer->setInterval(300);
    connect(impl_->persistTimer, &QTimer::timeout, this, &MainWindow::persistProject);

    refreshStatus();
}

MainWindow::~MainWindow() = default;

bool MainWindow::loadProject(const QString& path)
{
    core::Project project;
    if (!core::loadProjectFile(project, path.toStdString())) {
        return false;
    }
    impl_->presetPath = path;
    impl_->modified = false;
    applyProject(project);
    updateWindowTitle();
    return true;
}

void MainWindow::setMixerVisible(bool visible)
{
    impl_->mixerToggle->setChecked(visible);
}

std::vector<ShortcutBinding> MainWindow::shortcutBindings() const
{
    return impl_->shortcuts;
}

void MainWindow::buildLayout()
{
    auto* root = new QWidget(this);
    root->setObjectName("root");
    auto* layout = new QVBoxLayout(root);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* top = new QFrame(root);
    top->setObjectName("topBar");
    top->setFixedHeight(44);
    auto* topLayout = new QHBoxLayout(top);
    topLayout->setContentsMargins(10, 5, 10, 5);
    topLayout->setSpacing(7);

    auto* mark = makeLabel("M", "brandMark", top);
    mark->setFixedSize(30, 30);
    mark->setAlignment(Qt::AlignCenter);
    topLayout->addWidget(mark);

    auto* titles = new QVBoxLayout;
    titles->setSpacing(0);
    titles->addWidget(makeLabel("MIXVERA", "brandTitle", top));
    titles->addWidget(makeLabel(tr("LIVE PRODUCTION SWITCHER"), "brandSubtitle", top));
    topLayout->addLayout(titles);

    // Preset actions live on the title bar. Look the actions up when
    // clicked because the menus are built after this layout.
    const auto addQuick = [this, top, topLayout](const QString& text, const QString& name,
                              const QString& actionId) {
        auto* button = new QPushButton(text, top);
        button->setObjectName(name);
        button->setProperty("topQuick", true);
        button->setCursor(Qt::PointingHandCursor);
        topLayout->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, actionId] {
            const auto it = impl_->shortcutActions.find(actionId);
            if (it != impl_->shortcutActions.end()) {
                it->second->trigger();
            }
        });
    };
    addQuick(tr("New"), "topQuickNew", "project.new");
    addQuick(tr("Open"), "topQuickOpen", "project.open");
    addQuick(tr("Save As"), "topQuickSaveAs", "project.saveAs");
    auto* last = new QPushButton(tr("Last"), top);
    last->setObjectName("topQuickLast");
    last->setProperty("topQuick", true);
    last->setCursor(Qt::PointingHandCursor);
    topLayout->addWidget(last);
    connect(last, &QPushButton::clicked, this, [this] {
        const QString path = QSettings().value("presets/last").toString();
        if (path.isEmpty() || !QFileInfo::exists(path)) {
            statusBar()->showMessage(tr("No previous preset is available."), 3000);
            return;
        }
        if (maybeSavePreset()) {
            openProjectFile(path);
        }
    });

    impl_->projectLabel = makeLabel("", "projectName", top);
    topLayout->addSpacing(6);
    topLayout->addWidget(impl_->projectLabel);
    topLayout->addStretch();

    impl_->scenesToggle = new QToolButton(top);
    impl_->scenesToggle->setObjectName("topToggle");
    impl_->scenesToggle->setText(tr("Scenes"));
    impl_->scenesToggle->setCheckable(true);
    impl_->scenesToggle->setToolTip(tr("Show or hide the scenes and sources panel"));
    impl_->scenesToggle->setCursor(Qt::PointingHandCursor);
    topLayout->addWidget(impl_->scenesToggle);

    impl_->mixerToggle = new QToolButton(top);
    impl_->mixerToggle->setObjectName("topToggle");
    impl_->mixerToggle->setText(tr("Audio Mixer"));
    impl_->mixerToggle->setCheckable(true);
    impl_->mixerToggle->setToolTip(tr("Show or hide the audio mixer"));
    impl_->mixerToggle->setCursor(Qt::PointingHandCursor);
    topLayout->addWidget(impl_->mixerToggle);

    auto* settings = new QPushButton(tr("Settings"), top);
    settings->setObjectName("topButton");
    auto* fullscreen = new QPushButton(tr("Fullscreen"), top);
    fullscreen->setObjectName("topButton");
    topLayout->addWidget(settings);
    topLayout->addWidget(fullscreen);
    topLayout->addSpacing(6);

    impl_->recPill = makeLabel(tr("REC 00:00"), "pillRec", top);
    impl_->streamPill = makeLabel(tr("STREAM 00:00"), "pillStream", top);
    topLayout->addWidget(impl_->recPill);
    topLayout->addWidget(impl_->streamPill);
    layout->addWidget(top);

    impl_->workspace = new QSplitter(Qt::Horizontal, root);
    impl_->workspace->setChildrenCollapsible(false);

    impl_->scenes = new ScenePanel(impl_->workspace);
    impl_->scenes->setMinimumWidth(220);
    impl_->scenes->setMaximumWidth(320);

    auto* center = new QWidget(impl_->workspace);
    auto* centerLayout = new QVBoxLayout(center);
    centerLayout->setContentsMargins(6, 6, 6, 6);
    centerLayout->setSpacing(6);

    auto* monitors = new QHBoxLayout;
    monitors->setSpacing(6);

    // Preview sits on the left (orange) and program on the right
    // (green), with the transition cluster between them.
    auto* previewFrame = new QFrame(center);
    previewFrame->setObjectName("monitorFrame");
    previewFrame->setProperty("role", "preview");
    auto* previewLayout = new QVBoxLayout(previewFrame);
    previewLayout->setContentsMargins(1, 1, 1, 1);
    impl_->preview = new StageView(StageView::Role::Preview, previewFrame);
    impl_->preview->setObjectName("previewStage");
    previewLayout->addWidget(impl_->preview);

    impl_->transitionBar = new TransitionBar(center);

    auto* programFrame = new QFrame(center);
    programFrame->setObjectName("monitorFrame");
    programFrame->setProperty("role", "program");
    auto* programLayout = new QVBoxLayout(programFrame);
    programLayout->setContentsMargins(1, 1, 1, 1);
    impl_->program = new StageView(StageView::Role::Program, programFrame);
    impl_->program->setObjectName("programStage");
    connect(impl_->program, &StageView::strokeStarted, this, &MainWindow::onStrokeStarted);
    connect(impl_->program, &StageView::strokeMoved, this, &MainWindow::onStrokeMoved);
    connect(impl_->program, &StageView::strokeEnded, this, &MainWindow::onStrokeEnded);
    programLayout->addWidget(impl_->program);

    monitors->addWidget(previewFrame, 1);
    monitors->addWidget(impl_->transitionBar, 0, Qt::AlignVCenter);
    monitors->addWidget(programFrame, 1);
    centerLayout->addLayout(monitors, 1);

    impl_->mixer = new MixerPanel(impl_->workspace);
    impl_->mixer->setMinimumWidth(300);
    impl_->mixer->setMaximumWidth(520);

    impl_->workspace->addWidget(impl_->scenes);
    impl_->workspace->addWidget(center);
    impl_->workspace->addWidget(impl_->mixer);
    impl_->workspace->setStretchFactor(0, 0);
    impl_->workspace->setStretchFactor(1, 1);
    impl_->workspace->setStretchFactor(2, 0);
    impl_->workspace->setSizes({0, 1500, 0});
    impl_->scenes->hide();
    impl_->mixer->hide();
    layout->addWidget(impl_->workspace, 1);

    impl_->inputsPanel = new InputPanel(root);
    impl_->inputsPanel->setFixedHeight(246);
    layout->addWidget(impl_->inputsPanel);

    auto* footer = new QFrame(root);
    footer->setObjectName("footerBar");
    footer->setFixedHeight(58);
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(10, 8, 10, 8);
    footerLayout->setSpacing(7);

    auto* addInput = new QPushButton(QStringLiteral("+ ") + tr("Add Input"), footer);
    addInput->setObjectName("footerButton");
    addInput->setToolTip(tr("Add a capture, media or generated input"));
    addInput->setCursor(Qt::PointingHandCursor);
    footerLayout->addWidget(addInput);

    impl_->recordButton = new QPushButton(tr("Record"), footer);
    impl_->recordButton->setObjectName("recordButton");
    impl_->recordButton->setCheckable(true);
    impl_->recordButton->setToolTip(tr("Start / stop recording to disk (Ctrl+R)"));
    footerLayout->addWidget(impl_->recordButton);

    impl_->externalButton = new QPushButton(tr("External"), footer);
    impl_->externalButton->setObjectName("externalButton");
    impl_->externalButton->setCheckable(true);
    impl_->externalButton->setToolTip(
        tr("Open or close a fullscreen program feed on another display (Ctrl+E)"));
    impl_->externalButton->setCursor(Qt::PointingHandCursor);
    footerLayout->addWidget(impl_->externalButton);

    impl_->streamButton = new QPushButton(tr("Stream"), footer);
    impl_->streamButton->setObjectName("streamButton");
    impl_->streamButton->setCheckable(true);
    impl_->streamButton->setToolTip(tr("Start / stop the RTMP push"));
    footerLayout->addWidget(impl_->streamButton);

    auto* multiCorder = new QPushButton(tr("MultiCorder"), footer);
    multiCorder->setObjectName("multiCorderButton");
    multiCorder->setToolTip(tr("Record several inputs to separate files at once"));
    multiCorder->setCursor(Qt::PointingHandCursor);
    footerLayout->addWidget(multiCorder);
    impl_->multiCorderButton = multiCorder;
    connect(multiCorder, &QPushButton::clicked, this, &MainWindow::openMultiCorder);

    impl_->playlistButton = new QPushButton(tr("PlayList"), footer);
    impl_->playlistButton->setObjectName("playlistButton");
    impl_->playlistButton->setToolTip(tr("Edit and run the input playlist"));
    impl_->playlistButton->setCursor(Qt::PointingHandCursor);
    footerLayout->addWidget(impl_->playlistButton);

    auto* overlaySettings = new QPushButton(tr("Overlay"), footer);
    overlaySettings->setObjectName("overlaySettingsButton");
    overlaySettings->setToolTip(tr("Configure the four downstream overlay layers"));
    overlaySettings->setCursor(Qt::PointingHandCursor);
    footerLayout->addWidget(overlaySettings);

    auto* snapshot = new QPushButton(tr("Snapshot"), footer);
    snapshot->setObjectName("snapshotButton");
    snapshot->setToolTip(tr("Save the current program frame as a PNG (Ctrl+Shift+P)"));
    snapshot->setCursor(Qt::PointingHandCursor);
    footerLayout->addWidget(snapshot);

    footerLayout->addSpacing(8);
    footerLayout->addWidget(makeLabel(tr("OVERLAY"), "footerHint", footer));
    // Four downstream overlay channels, laid out like a broadcast overlay row:
    // 1 is the lowest layer, 4 sits on top. A right-click picks the input.
    for (int layer = 1; layer <= 4; ++layer) {
        auto* button = new QPushButton(QString::number(layer), footer);
        button->setObjectName("overlayButton");
        button->setCheckable(true);
        button->setFixedWidth(40);
        button->setProperty("overlayLayer", layer);
        button->setCursor(Qt::PointingHandCursor);
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        footerLayout->addWidget(button);
        impl_->overlayButtons[layer - 1] = button;
        connect(button, &QPushButton::clicked, this, [this, layer] { onOverlayToggled(layer); });
        connect(button, &QWidget::customContextMenuRequested, this,
            [this, button, layer](const QPoint& position) {
                showOverlayMenu(layer, button->mapToGlobal(position));
            });
    }

    impl_->previewOverlaysToggle = new QCheckBox(tr("PVW OVL"), footer);
    impl_->previewOverlaysToggle->setObjectName("footerCheck");
    impl_->previewOverlaysToggle->setToolTip(
        tr("Show the enabled overlays on the preview monitor too"));
    footerLayout->addWidget(impl_->previewOverlaysToggle);

    auto* hint = makeLabel(tr("SPACE cut · ENTER transition · F11 fullscreen"),
        "footerHint", footer);
    footerLayout->addStretch();
    footerLayout->addWidget(hint);
    layout->addWidget(footer);

    setCentralWidget(root);

    impl_->status = new StatusBar(this);
    setStatusBar(impl_->status);

    connect(addInput, &QPushButton::clicked, this, &MainWindow::onAddInput);
    connect(impl_->playlistButton, &QPushButton::clicked, this, &MainWindow::onPlaylist);
    connect(impl_->externalButton, &QPushButton::clicked, this,
        &MainWindow::toggleExternalOutput);
    connect(multiCorder, &QPushButton::clicked, this, [this] {
        if (impl_->multiviewAction) {
            impl_->multiviewAction->setChecked(!impl_->multiviewAction->isChecked());
        }
    });
    connect(overlaySettings, &QPushButton::clicked, this, &MainWindow::onOverlaySettings);
    connect(snapshot, &QPushButton::clicked, this, &MainWindow::onSnapshot);
    connect(settings, &QPushButton::clicked, this, &MainWindow::onSettings);
    connect(impl_->previewOverlaysToggle, &QCheckBox::toggled, this,
        [this](bool enabled) { impl_->previewOverlays = enabled; });
    connect(fullscreen, &QPushButton::clicked, this, [this] {
        isFullScreen() ? showNormal() : showFullScreen();
    });

    connect(impl_->scenesToggle, &QToolButton::toggled, this, [this](bool visible) {
        impl_->scenes->setVisible(visible);
        if (!visible || impl_->workspace->width() <= 0) {
            return;
        }
        auto sizes = impl_->workspace->sizes();
        if (sizes.size() != 3) {
            sizes = {240, 1000, 0};
        }
        sizes[0] = std::clamp(impl_->workspace->width() / 6, 220, 300);
        if (!impl_->mixer->isVisible()) {
            sizes[2] = 0;
        }
        sizes[1] = std::max(520, impl_->workspace->width() - sizes[0] - sizes[2]);
        impl_->workspace->setSizes(sizes);
    });

    connect(impl_->mixerToggle, &QToolButton::toggled, this, [this](bool visible) {
        impl_->mixer->setVisible(visible);
        if (!visible || impl_->workspace->width() <= 0) {
            return;
        }
        auto sizes = impl_->workspace->sizes();
        if (sizes.size() != 3) {
            sizes = {0, 1200, 280};
        }
        sizes[2] = std::clamp(impl_->workspace->width() / 4, 320, 440);
        if (!impl_->scenes->isVisible()) {
            sizes[0] = 0;
        }
        sizes[1] = std::max(520, impl_->workspace->width() - sizes[0] - sizes[2]);
        impl_->workspace->setSizes(sizes);
    });
}

void MainWindow::buildMenus()
{
    auto* file = menuBar()->addMenu(tr("&File"));
    addShortcutAction(file, "project.new", tr("&New Project"), tr("New project"),
        QKeySequence::New, [this] {
            if (!maybeSavePreset()) {
                return;
            }
            applyProject(core::makeDefaultProject());
            impl_->presetPath.clear();
            impl_->modified = false;
            writeSession();
            updateWindowTitle();
        });
    addShortcutAction(file, "project.open", tr("&Open Project…"), tr("Open project"),
        QKeySequence::Open, [this] {
            if (!maybeSavePreset()) {
                return;
            }
            const QString path = QFileDialog::getOpenFileName(this, tr("Open Project"),
                presetDirectory(), tr("Mixvera Project (*.json)"));
            if (!path.isEmpty()) {
                openProjectFile(path);
            }
        });
    addShortcutAction(file, "project.save", tr("&Save Project"), tr("Save project"),
        QKeySequence::Save, [this] { savePreset(false); });
    addShortcutAction(file, "project.saveAs", tr("Save Project &As…"), tr("Save project as"),
        QKeySequence::SaveAs, [this] { savePreset(true); });
    file->addSeparator();
    impl_->recentMenu = file->addMenu(tr("Open &Recent"));
    file->addAction(tr("Open Last Preset"), this, [this] {
        const QString path = QSettings().value("presets/last").toString();
        if (path.isEmpty() || !QFileInfo::exists(path)) {
            QMessageBox::information(this, tr("Open Last Preset"),
                tr("No previous preset is available."));
            return;
        }
        if (maybeSavePreset()) {
            openProjectFile(path);
        }
    });
    file->addAction(tr("Set Preset Folder…"), this, &MainWindow::setPresetFolder);
    rebuildRecentMenu();
    file->addSeparator();
    file->addAction(tr("&Settings…"), this, &MainWindow::onSettings);
    file->addSeparator();
    addShortcutAction(file, "app.quit", tr("E&xit"), tr("Quit Mixvera"),
        QKeySequence::Quit, [this] { close(); });

    auto* view = menuBar()->addMenu(tr("&View"));
    auto* scenesAction = view->addAction(tr("Scenes && Sources"));
    scenesAction->setCheckable(true);
    connect(scenesAction, &QAction::toggled, impl_->scenesToggle, &QToolButton::setChecked);
    connect(impl_->scenesToggle, &QToolButton::toggled, scenesAction, &QAction::setChecked);
    auto* mixerAction = view->addAction(tr("Audio Mixer"));
    mixerAction->setCheckable(true);
    connect(mixerAction, &QAction::toggled, impl_->mixerToggle, &QToolButton::setChecked);
    connect(impl_->mixerToggle, &QToolButton::toggled, mixerAction, &QAction::setChecked);
    view->addSeparator();
    impl_->multiviewAction = view->addAction(tr("MultiView"));
    impl_->multiviewAction->setCheckable(true);
    connect(impl_->multiviewAction, &QAction::toggled, this, [this](bool visible) {
        if (visible) {
            if (!impl_->multiviewWindow) {
                impl_->multiviewWindow = new MultiviewWindow(this);
                impl_->multiviewWindow->setAttribute(Qt::WA_DeleteOnClose);
                connect(impl_->multiviewWindow, &QObject::destroyed, this, [this] {
                    impl_->multiviewWindow = nullptr;
                    if (impl_->multiviewAction) {
                        QSignalBlocker blocker(impl_->multiviewAction);
                        impl_->multiviewAction->setChecked(false);
                    }
                });
            }
            impl_->multiviewWindow->show();
            impl_->multiviewWindow->raise();
        } else if (impl_->multiviewWindow) {
            impl_->multiviewWindow->hide();
        }
    });
    view->addSeparator();
    auto* canvasModeGroup = new QActionGroup(this);
    canvasModeGroup->setExclusive(true);
    impl_->landscapeAction = view->addAction(tr("Landscape Mode"));
    impl_->landscapeAction->setObjectName("landscapeCanvasAction");
    impl_->landscapeAction->setCheckable(true);
    canvasModeGroup->addAction(impl_->landscapeAction);
    connect(impl_->landscapeAction, &QAction::triggered, this,
        [this] { setCanvasMode(false); });
    impl_->portraitAction = view->addAction(tr("Portrait Mode"));
    impl_->portraitAction->setObjectName("portraitCanvasAction");
    impl_->portraitAction->setCheckable(true);
    canvasModeGroup->addAction(impl_->portraitAction);
    connect(impl_->portraitAction, &QAction::triggered, this,
        [this] { setCanvasMode(true); });
    addShortcutAction(view, "view.fullscreen", tr("Toggle Fullscreen"),
        tr("Toggle fullscreen"), QKeySequence(Qt::Key_F11), [this] {
            isFullScreen() ? showNormal() : showFullScreen();
        });

    auto* scene = menuBar()->addMenu(tr("&Scene"));
    scene->addAction(tr("Add Scene"), this, &MainWindow::onSceneAdd);
    scene->addAction(tr("Duplicate Scene"), this, &MainWindow::onSceneDuplicate);
    scene->addAction(tr("Remove Scene"), this, &MainWindow::onSceneRemove);

    auto* input = menuBar()->addMenu(tr("&Input"));
    addShortcutAction(input, "input.add", tr("Add Input…"), tr("Add an input"),
        QKeySequence(QStringLiteral("Ctrl+I")), [this] { onAddInput(); });
    input->addAction(tr("Remove Selected Input"), this, [this] {
        const std::string id = impl_->inputsPanel->selectedId();
        if (!id.empty()) {
            onInputRemove(QString::fromStdString(id));
        }
    });

    auto* output = menuBar()->addMenu(tr("&Output"));
    addShortcutAction(output, "output.record", tr("Start / Stop Recording"),
        tr("Start / stop recording"), QKeySequence(QStringLiteral("Ctrl+R")), [this] {
            impl_->recordButton->setChecked(!impl_->recordButton->isChecked());
        });
    output->addAction(tr("Recording Information…"), this, [this] {
        RecordingOptions options;
        options.bitrateKbps = impl_->project.outputs.recordingBitrateKbps;
        options.fragmented = impl_->project.outputs.recordingFragmented;
        options.container = QString::fromStdString(impl_->project.outputs.recordingContainer);
        auto* dialog = new RecordingInfoDialog(impl_->recorder,
            QSize(impl_->project.canvasWidth, impl_->project.canvasHeight), impl_->project.fps,
            options, this);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->show();
    });
    output->addAction(tr("Start / Stop Streaming"), this, [this] {
        impl_->streamButton->setChecked(!impl_->streamButton->isChecked());
    });
    impl_->externalAction = new QAction(tr("External Output"), this);
    impl_->externalAction->setCheckable(true);
    output->addAction(impl_->externalAction);
    registerShortcutAction(impl_->externalAction, "output.external",
        tr("External output"), QKeySequence(QStringLiteral("Ctrl+E")));
    connect(impl_->externalAction, &QAction::toggled, this, [this](bool open) {
        if (open) {
            openExternalOutput();
        } else {
            closeExternalOutput();
        }
    });
    output->addSeparator();
    addShortcutAction(output, "output.playlist", tr("PlayList…"), tr("Open the PlayList"),
        QKeySequence(QStringLiteral("Ctrl+L")), [this] { onPlaylist(); });
    addShortcutAction(output, "playlist.next", tr("PlayList Next"),
        tr("PlayList next item"), QKeySequence(), [this] { playlistNext(); });
    addShortcutAction(output, "playlist.previous", tr("PlayList Previous"),
        tr("PlayList previous item"), QKeySequence(), [this] { playlistPrevious(); });
    addShortcutAction(output, "playlist.stop", tr("Stop PlayList"),
        tr("Stop the PlayList"), QKeySequence(), [this] { stopPlaylist(); });
    output->addSeparator();
    output->addAction(tr("Overlay Settings…"), this, &MainWindow::onOverlaySettings);
    output->addSeparator();

    auto* tools = menuBar()->addMenu(tr("&Tools"));
    addShortcutAction(tools, "tools.ptz", tr("PTZ Controls…"), tr("Control a PTZ camera"),
        QKeySequence(QStringLiteral("Ctrl+Alt+P")), [this] { onPtz(); });
    tools->addSeparator();
    impl_->telestratorAction = new QAction(tr("Telestrator"), this);
    impl_->telestratorAction->setCheckable(true);
    impl_->telestratorAction->setObjectName("telestratorAction");
    tools->addAction(impl_->telestratorAction);
    registerShortcutAction(impl_->telestratorAction, "tools.telestrator",
        tr("Telestrator"), QKeySequence(QStringLiteral("Ctrl+Alt+T")));
    connect(impl_->telestratorAction, &QAction::toggled, this,
        [this](bool on) { setTelestratorActive(on); });
    addShortcutAction(tools, "tools.telestrator.clear", tr("Clear Annotations"),
        tr("Clear the annotations"), QKeySequence(), [this] {
            impl_->telestrator.clear();
            impl_->telestratorClock.restart();
            statusBar()->showMessage(tr("Annotations cleared."), 2000);
        });
    addShortcutAction(output, "output.snapshot", tr("Save Program &Snapshot"),
        tr("Save a program snapshot"), QKeySequence(QStringLiteral("Ctrl+Shift+P")),
        [this] { onSnapshot(); });

    auto* help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("&About Mixvera"), this, [this] {
        const QString about = tr("<h3>Mixvera %1</h3>"
               "<p>Live production switcher: scene based compositing, real capture "
               "inputs, CUT / AUTO / T-Bar transitions with Fly and Cube, four "
               "downstream overlay layers, GT title packages with "
               "editable text, colour and image elements, built-in lower third / "
               "countdown / scoreboard / subtitle / ticker titles, blue and green "
               "chroma key, explicit landscape and portrait modes, a channel-strip "
               "audio mixer, PNG snapshots and ffmpeg recording.</p>"
               "<p>Title packages can be .gtzip or loose GT "
               "composition .xaml, with preset text, score, ticker and countdown "
               "control from the input menu.</p>"
               "<p>The workspace keeps preview on the left, program on the "
               "right and a vertical transition cluster between them. The input "
               "bar, overlay row and footer keep the show controls within one "
               "click.</p>"
               "<p>Three themes (Charcoal, Yami, Daylight), a category based settings "
               "window and a Simplified Chinese / English interface.</p>")
                                   .arg(QCoreApplication::applicationVersion());
        QMessageBox::about(this, tr("About Mixvera"), about);
    });
}

void MainWindow::connectSignals()
{
    connect(impl_->transitionBar, &TransitionBar::cutRequested, this, &MainWindow::onCut);
    connect(impl_->transitionBar, &TransitionBar::autoRequested, this, &MainWindow::onAuto);
    connect(impl_->transitionBar, &TransitionBar::quickPlayRequested, this, [this] {
        const auto& state = impl_->switcher->state();
        const std::string id = !state.previewInputId.empty()
            ? state.previewInputId
            : impl_->inputsPanel->selectedId();
        if (id.empty()) {
            return;
        }
        impl_->compositor->restart(id);
        statusBar()->showMessage(tr("Quick Play: %1").arg(nameOf(id)), 2500);
    });
    connect(impl_->transitionBar, &TransitionBar::positionChanged, this,
        &MainWindow::onTbarMoved);
    connect(impl_->transitionBar, &TransitionBar::positionReleased, this,
        &MainWindow::onTbarReleased);
    connect(impl_->transitionBar, &TransitionBar::ftbToggled, this, &MainWindow::onFtbToggled);

    connect(impl_->transitionBar, &TransitionBar::kindChanged, this,
        [this](core::TransitionKind kind) {
            impl_->transition->setKind(kind);
            impl_->project.transitionKind = kind;
            persistProject();
        });
    connect(impl_->transitionBar, &TransitionBar::durationChanged, this, [this](int ms) {
        impl_->transition->setDuration(static_cast<std::uint32_t>(ms));
        impl_->project.transitionDurationMs = static_cast<std::uint32_t>(ms);
        persistProject();
    });
    connect(impl_->transitionBar, &TransitionBar::stingerClipRequested, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Choose Stinger Clip"),
            impl_->project.stinger.path.empty() ? QString()
                                                : QString::fromStdString(impl_->project.stinger.path),
            tr("Video files (*.mp4 *.mov *.webm *.mkv *.avi);;All files (*)"));
        if (path.isEmpty()) {
            return;
        }
        core::StingerSlot slot = impl_->project.stinger;
        slot.path = path.toStdString();
        // The transition has to run for the whole clip, so the clip's own
        // length replaces the bar's duration.
        const int length = probeStingerDurationMs(path);
        if (length > 0) {
            slot.durationMs = length;
            if (slot.cutPointMs > length) {
                slot.cutPointMs = length / 2;
            }
        }
        impl_->project.stinger = slot;
        impl_->transition->setStinger(slot);
        impl_->transitionBar->setStinger(slot);
        if (length > 0) {
            impl_->transitionBar->setDurationMs(length);
        } else {
            statusBar()->showMessage(
                tr("The clip length could not be read; the transition keeps its duration."),
                6000);
        }
        persistProject();
    });
    connect(impl_->transitionBar, &TransitionBar::stingerChanged, this, [this] {
        core::StingerSlot slot = impl_->transitionBar->stinger();
        slot.path = impl_->project.stinger.path;
        slot.durationMs = impl_->project.stinger.durationMs;
        impl_->project.stinger = slot;
        impl_->transition->setStinger(slot);
        persistProject();
    });

    connect(impl_->scenes, &ScenePanel::sceneSelected, this, &MainWindow::onSceneSelected);
    connect(impl_->scenes, &ScenePanel::sceneActivated, this, &MainWindow::onSceneActivated);
    connect(impl_->scenes, &ScenePanel::sceneAddRequested, this, &MainWindow::onSceneAdd);
    connect(impl_->scenes, &ScenePanel::sceneDuplicateRequested, this,
        &MainWindow::onSceneDuplicate);
    connect(impl_->scenes, &ScenePanel::sceneRemoveRequested, this, &MainWindow::onSceneRemove);
    connect(impl_->scenes, &ScenePanel::sceneRenamed, this, &MainWindow::onSceneRenamed);
    connect(impl_->scenes, &ScenePanel::sourceSelected, this, &MainWindow::onSourceSelected);
    connect(impl_->scenes, &ScenePanel::sourceAddRequested, this, &MainWindow::onSourceAdd);
    connect(impl_->scenes, &ScenePanel::sourceRemoveRequested, this, &MainWindow::onSourceRemove);
    connect(impl_->scenes, &ScenePanel::sourceMoveRequested, this, &MainWindow::onSourceMove);
    connect(impl_->scenes, &ScenePanel::sourceVisibilityChanged, this,
        &MainWindow::onSourceVisibility);

    connect(impl_->inputsPanel, &InputPanel::addInputRequested, this, &MainWindow::onAddInput);
    connect(impl_->inputsPanel, &InputPanel::inputActivated, this,
        &MainWindow::onInputActivated);
    connect(impl_->inputsPanel, &InputPanel::previewRequested, this,
        &MainWindow::onInputPreview);
    connect(impl_->inputsPanel, &InputPanel::cutRequested, this, &MainWindow::onInputCut);
    connect(impl_->inputsPanel, &InputPanel::addToSceneRequested, this,
        &MainWindow::onInputAddToScene);
    connect(impl_->inputsPanel, &InputPanel::overlayAssignRequested, this,
        &MainWindow::onOverlayAssigned);
    connect(impl_->inputsPanel, &InputPanel::overlayClearRequested, this,
        &MainWindow::onOverlayCleared);
    connect(impl_->inputsPanel, &InputPanel::quickPlayRequested, this,
        [this](const QString& id) {
            impl_->compositor->restart(id.toStdString());
            statusBar()->showMessage(tr("Quick Play: %1").arg(nameOf(id.toStdString())), 2500);
        });
    connect(impl_->inputsPanel, &InputPanel::loopToggleRequested, this,
        [this](const QString& id, bool loop) {
            const auto* input = impl_->inputService->find(id.toStdString());
            if (!input) {
                return;
            }
            auto copy = *input;
            copy.params["loop"] = loop ? "1" : "0";
            impl_->inputService->update(copy);
            impl_->inputsPanel->setInputs(impl_->inputService->inputs());
            schedulePersist();
        });
    connect(impl_->mixer, &MixerPanel::masterGainChanged, this, [this](int gainDb) {
        impl_->settings.masterGainDb = static_cast<float>(gainDb);
        if (impl_->audioEngine) {
            impl_->audioEngine->setMasterGain(impl_->settings.masterGainDb);
        }
        impl_->settings.save();
    });
    connect(impl_->mixer, &MixerPanel::masterMuteChanged, this, [this](bool muted) {
        impl_->settings.masterMuted = muted;
        if (impl_->audioEngine) {
            impl_->audioEngine->setMasterMuted(muted);
        }
        impl_->settings.save();
    });
    connect(impl_->inputsPanel, &InputPanel::audioToggleRequested, this,
        [this](const QString& id, bool muted) {
            const auto* input = impl_->inputService->find(id.toStdString());
            if (!input) {
                return;
            }
            auto copy = *input;
            copy.muted = muted;
            impl_->audio->setMuted(copy.id, muted);
            impl_->inputService->update(copy);
            impl_->inputsPanel->setInputs(impl_->inputService->inputs());
            refreshMixer();
            schedulePersist();
        });
    connect(impl_->inputsPanel, &InputPanel::chromaKeyRequested, this,
        &MainWindow::onChromaKey);
    connect(impl_->inputsPanel, &InputPanel::titleActionRequested, this,
        &MainWindow::onTitleAction);
    connect(impl_->inputsPanel, &InputPanel::removeRequested, this, &MainWindow::onInputRemove);
    connect(impl_->inputsPanel, &InputPanel::propertiesRequested, this,
        &MainWindow::onInputProperties);
    connect(impl_->inputsPanel, &InputPanel::ptzRequested, this, &MainWindow::onPtz);

    connect(impl_->mixer, &MixerPanel::gainChanged, this,
        [this](const QString& id, float gain) {
            impl_->audio->setGain(id.toStdString(), gain);
            const auto* input = impl_->inputService->find(id.toStdString());
            if (input) {
                auto copy = *input;
                copy.volumeDb = gain;
                impl_->inputService->update(copy);
            }
            schedulePersist();
        });
    connect(impl_->mixer, &MixerPanel::muteChanged, this,
        [this](const QString& id, bool muted) {
            impl_->audio->setMuted(id.toStdString(), muted);
            const auto* input = impl_->inputService->find(id.toStdString());
            if (input) {
                auto copy = *input;
                copy.muted = muted;
                impl_->inputService->update(copy);
            }
            impl_->inputsPanel->setInputs(impl_->inputService->inputs());
            schedulePersist();
        });
    connect(impl_->mixer, &MixerPanel::soloChanged, this,
        [this](const QString& id, bool solo) {
            impl_->audio->setSolo(id.toStdString(), solo);
        });
    connect(impl_->mixer, &MixerPanel::panChanged, this,
        [this](const QString& id, float pan) {
            impl_->audio->setPan(id.toStdString(), pan);
            schedulePersist();
        });
    connect(impl_->mixer, &MixerPanel::routingChanged, this,
        [this](const QString& id, std::uint32_t mask) {
            impl_->audio->setMixerMask(id.toStdString(), mask);
            schedulePersist();
        });
    connect(impl_->mixer, &MixerPanel::dspChanged, this,
        [this](const QString& id, const core::AudioChannelDspState& dsp) {
            impl_->audio->setDsp(id.toStdString(), dsp);
            schedulePersist();
        });
    connect(impl_->mixer, &MixerPanel::busGainChanged, this, [this](int bus, float gainDb) {
        impl_->audio->setBusGain(static_cast<core::AudioBus>(bus), gainDb);
        if (impl_->audioEngine) {
            impl_->audioEngine->setBusStates(impl_->audio->buses());
        }
        schedulePersist();
    });
    connect(impl_->mixer, &MixerPanel::busMuteChanged, this, [this](int bus, bool muted) {
        impl_->audio->setBusMuted(static_cast<core::AudioBus>(bus), muted);
        if (impl_->audioEngine) {
            impl_->audioEngine->setBusStates(impl_->audio->buses());
        }
        schedulePersist();
    });

    connect(impl_->recordButton, &QPushButton::toggled, this, &MainWindow::onRecordToggled);
    connect(impl_->streamButton, &QPushButton::toggled, this, &MainWindow::onStreamToggled);

    addShortcutAction(nullptr, "switch.cut", tr("Cut"), tr("Cut preview to program"),
        QKeySequence(Qt::Key_Space), [this] { onCut(); }, Qt::ApplicationShortcut);
    addShortcutAction(nullptr, "switch.auto", tr("Auto"), tr("Run the selected transition"),
        QKeySequence(Qt::Key_Return), [this] { onAuto(); }, Qt::ApplicationShortcut);
    addShortcutAction(nullptr, "view.escape", tr("Leave Fullscreen"),
        tr("Leave fullscreen"), QKeySequence(Qt::Key_Escape), [this] {
            if (isFullScreen()) {
                showNormal();
            }
        });
}

QString MainWindow::projectPath() const
{
    return impl_->presetPath.isEmpty() ? sessionPath() : impl_->presetPath;
}

QString MainWindow::sessionPath() const
{
    const QString directory = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    return QDir(directory).filePath("project.json");
}

QString MainWindow::presetDirectory() const
{
    QSettings settings;
    const QString folder = settings.value("presets/folder").toString();
    if (!folder.isEmpty() && QDir(folder).exists()) {
        return folder;
    }
    if (!impl_->presetPath.isEmpty()) {
        return QFileInfo(impl_->presetPath).absolutePath();
    }
    const QString last = settings.value("presets/last").toString();
    if (!last.isEmpty()) {
        return QFileInfo(last).absolutePath();
    }
    return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
}

void MainWindow::updateWindowTitle()
{
    QString title = tr("Mixvera %1 — Live Production Switcher")
                        .arg(QCoreApplication::applicationVersion());
    if (!impl_->presetPath.isEmpty()) {
        title += QStringLiteral(" — ")
            + QFileInfo(impl_->presetPath).completeBaseName();
    }
    title += QStringLiteral("[*]");
    setWindowTitle(title);
    setWindowModified(impl_->modified && !impl_->presetPath.isEmpty());
}

void MainWindow::markModified()
{
    impl_->modified = true;
    updateWindowTitle();
}

bool MainWindow::maybeSavePreset()
{
    if (!impl_->modified || impl_->presetPath.isEmpty()) {
        return true;
    }
    const auto answer = QMessageBox::warning(this, tr("Unsaved Preset"),
        tr("The preset “%1” has changes that were not saved.")
            .arg(QFileInfo(impl_->presetPath).completeBaseName()),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
        QMessageBox::Save);
    if (answer == QMessageBox::Cancel) {
        return false;
    }
    if (answer == QMessageBox::Save) {
        return savePreset(false);
    }
    return true;
}

bool MainWindow::savePreset(bool saveAs)
{
    QString path = impl_->presetPath;
    if (saveAs || path.isEmpty()) {
        QString suggested = path;
        if (suggested.isEmpty()) {
            QString name = QString::fromStdString(impl_->project.name).trimmed();
            if (name.isEmpty()) {
                name = tr("Untitled");
            }
            suggested = QDir(presetDirectory()).filePath(name + ".json");
        }
        path = QFileDialog::getSaveFileName(this, tr("Save Project"), suggested,
            tr("Mixvera Project (*.json)"));
        if (path.isEmpty()) {
            return false;
        }
        if (!path.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) {
            path += QStringLiteral(".json");
        }
    }

    syncProjectFromServices();
    if (!core::saveProjectFile(impl_->project, path.toStdString())) {
        QMessageBox::warning(this, tr("Save Project"),
            tr("The project could not be written to %1.").arg(path));
        return false;
    }
    impl_->presetPath = path;
    impl_->modified = false;
    rememberRecentProject(path);
    writeSession();
    updateWindowTitle();
    statusBar()->showMessage(tr("Preset saved: %1").arg(path), 4000);
    return true;
}

void MainWindow::openProjectFile(const QString& path)
{
    core::Project project;
    if (!core::loadProjectFile(project, path.toStdString())) {
        QMessageBox::warning(this, tr("Open Project"),
            tr("The project file could not be read."));
        return;
    }
    locateMissingMedia(project);
    impl_->presetPath = path;
    impl_->modified = false;
    applyProject(project);
    rememberRecentProject(path);
    writeSession();
    updateWindowTitle();
    statusBar()->showMessage(tr("Preset opened: %1").arg(path), 4000);
}

void MainWindow::rememberRecentProject(const QString& path)
{
    QSettings settings;
    QStringList recent = settings.value("presets/recent").toStringList();
    recent.removeAll(path);
    recent.prepend(path);
    while (recent.size() > 10) {
        recent.removeLast();
    }
    settings.setValue("presets/recent", recent);
    settings.setValue("presets/last", path);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
    if (!impl_->recentMenu) {
        return;
    }
    impl_->recentMenu->clear();
    const QStringList recent = QSettings().value("presets/recent").toStringList();
    if (recent.isEmpty()) {
        auto* empty = impl_->recentMenu->addAction(tr("No recent presets"));
        empty->setEnabled(false);
        return;
    }
    for (const QString& path : recent) {
        auto* action = impl_->recentMenu->addAction(QFileInfo(path).fileName());
        action->setToolTip(path);
        connect(action, &QAction::triggered, this, [this, path] {
            if (maybeSavePreset()) {
                openProjectFile(path);
            }
        });
    }
    impl_->recentMenu->addSeparator();
    impl_->recentMenu->addAction(tr("Clear Recent Presets"), this, [this] {
        QSettings().remove("presets/recent");
        rebuildRecentMenu();
    });
}

void MainWindow::setPresetFolder()
{
    const QString directory = QFileDialog::getExistingDirectory(this,
        tr("Preset Folder"), presetDirectory());
    if (directory.isEmpty()) {
        return;
    }
    QSettings().setValue("presets/folder", directory);
    statusBar()->showMessage(tr("Preset folder: %1").arg(directory), 4000);
}

void MainWindow::locateMissingMedia(core::Project& project)
{
    struct Missing {
        std::size_t inputIndex = 0;
        QString inputName;
        QString key;
        QString path;
        bool folder = false;
        int listLine = -1;
    };

    const auto collect = [&project] {
        std::vector<Missing> missing;
        for (std::size_t index = 0; index < project.inputs.size(); ++index) {
            const auto& input = project.inputs[index];
            for (const char* key : {"file", "package", "folder", "files"}) {
                const auto it = input.params.find(key);
                if (it == input.params.end() || it->second.empty()) {
                    continue;
                }
                const QString name = QString::fromStdString(input.name);
                const QString keyName = QString::fromLatin1(key);
                const QString value = QString::fromStdString(it->second);
                if (keyName == QLatin1String("files")) {
                    const QStringList lines = value.split(QLatin1Char('\n'));
                    for (int line = 0; line < lines.size(); ++line) {
                        const QString path = lines[line].trimmed();
                        if (!path.isEmpty() && !QFileInfo::exists(path)) {
                            missing.push_back({index, name, keyName, path, false, line});
                        }
                    }
                    continue;
                }
                const bool folder = keyName == QLatin1String("folder");
                const bool exists = folder ? QDir(value).exists() : QFileInfo::exists(value);
                if (!exists) {
                    missing.push_back({index, name, keyName, value, folder, -1});
                }
            }
        }
        return missing;
    };

    const auto missing = collect();
    if (missing.empty()) {
        return;
    }

    QMessageBox::information(this, tr("Missing Media"),
        tr("%1 media file(s) used by this preset could not be found. You can "
           "locate them now or keep the preset with the missing paths.")
            .arg(missing.size()));

    bool locateAll = false;
    for (const auto& item : missing) {
        if (!locateAll) {
            QMessageBox box(this);
            box.setIcon(QMessageBox::Question);
            box.setWindowTitle(tr("Missing Media"));
            box.setText(tr("Input “%1” refers to a missing %2:\n%3")
                    .arg(item.inputName,
                        item.folder ? tr("folder") : tr("file"), item.path));
            auto* locate = box.addButton(tr("Locate…"), QMessageBox::AcceptRole);
            auto* locateEvery = box.addButton(tr("Locate All…"), QMessageBox::ActionRole);
            box.addButton(tr("Ignore"), QMessageBox::RejectRole);
            box.exec();
            if (box.clickedButton() == locateEvery) {
                locateAll = true;
            } else if (box.clickedButton() != locate) {
                continue;
            }
        }

        QString replacement;
        if (item.folder) {
            replacement = QFileDialog::getExistingDirectory(this, tr("Locate Folder"),
                QFileInfo(item.path).absolutePath());
        } else {
            replacement = QFileDialog::getOpenFileName(this, tr("Locate File"),
                QFileInfo(item.path).absolutePath());
        }
        if (replacement.isEmpty()) {
            continue;
        }
        if (item.inputIndex >= project.inputs.size()) {
            continue;
        }
        auto& params = project.inputs[item.inputIndex].params;
        if (item.key == QLatin1String("files") && item.listLine >= 0) {
            const auto it = params.find("files");
            QStringList lines = it == params.end()
                ? QStringList()
                : QString::fromStdString(it->second).split(QLatin1Char('\n'));
            if (item.listLine < lines.size()) {
                lines[item.listLine] = replacement;
                params["files"] = lines.join(QLatin1Char('\n')).toStdString();
            }
        } else {
            params[item.key.toStdString()] = replacement.toStdString();
        }
    }
}

void MainWindow::applyProject(core::Project project)
{
    impl_->project = std::move(project);

    // The bundled welcome project keeps stable ids but its display names follow
    // the interface language. Match both the English source and the translated
    // form so switching zh_CN → en also restores the default names. User-renamed
    // inputs are left untouched because their names no longer match either form.
    const auto localizedName = [this](const std::string& name) {
        const QString value = QString::fromStdString(name);
        const QString translations[] = {
            tr("Welcome"), tr("Camera 1"), tr("Camera 2"),
            tr("Mixvera Title"), tr("Scene 1"), tr("Scene 2"),
        };
        const char* sources[] = {
            "Welcome", "Camera 1", "Camera 2", "Mixvera Title", "Scene 1", "Scene 2",
        };
        for (int index = 0; index < 6; ++index) {
            if (value == QLatin1String(sources[index]) || value == translations[index]) {
                return translations[index].toStdString();
            }
        }
        return name;
    };
    impl_->project.name = localizedName(impl_->project.name);
    for (auto& input : impl_->project.inputs) {
        input.name = localizedName(input.name);
    }

    impl_->compositor->setCanvasSize(QSize(impl_->project.canvasWidth,
        impl_->project.canvasHeight));
    impl_->compositor->setFrameRate(impl_->project.fps);
    if (impl_->portraitAction && impl_->landscapeAction) {
        const bool portrait = impl_->project.canvasHeight > impl_->project.canvasWidth;
        const QSignalBlocker blockLandscape(impl_->landscapeAction);
        const QSignalBlocker blockPortrait(impl_->portraitAction);
        impl_->landscapeAction->setChecked(!portrait);
        impl_->portraitAction->setChecked(portrait);
    }

    impl_->inputService->clear();
    impl_->inputService->load(impl_->project.inputs);

    impl_->audio->clear();
    for (const auto& input : impl_->inputService->inputs()) {
        if (input.hasAudio) {
            impl_->audio->addChannel(input.id);
            impl_->audio->setGain(input.id, input.volumeDb);
            impl_->audio->setMuted(input.id, input.muted);
        }
    }
    for (const auto& mix : impl_->project.audioMix) {
        impl_->audio->setPan(mix.inputId, mix.pan);
        impl_->audio->setMixerMask(mix.inputId, mix.mixerMask);
        impl_->audio->setDsp(mix.inputId, mix.dsp);
    }
    for (int index = 1; index < core::kAudioBusCount; ++index) {
        impl_->audio->setBusGain(static_cast<core::AudioBus>(index),
            impl_->project.audioBuses[static_cast<size_t>(index)].gainDb);
        impl_->audio->setBusMuted(static_cast<core::AudioBus>(index),
            impl_->project.audioBuses[static_cast<size_t>(index)].muted);
    }
    if (impl_->audioEngine) {
        impl_->audioEngine->setBusStates(impl_->audio->buses());
    }

    if (!impl_->project.programId.empty()
        && impl_->inputService->find(impl_->project.programId)) {
        impl_->switcher->setPreview(impl_->project.programId);
        impl_->switcher->take();
    }
    if (!impl_->project.previewId.empty()
        && impl_->inputService->find(impl_->project.previewId)) {
        impl_->switcher->setPreview(impl_->project.previewId);
    }

    impl_->ptz->setCamera(impl_->project.ptz);
    impl_->dataSources->setSources(impl_->project.dataSources);
    impl_->dataSources->start();

    impl_->transition->setStinger(impl_->project.stinger);
    impl_->transition->setKind(impl_->project.transitionKind);
    impl_->transition->setDuration(impl_->project.transitionDurationMs);
    impl_->transitionBar->setStinger(impl_->project.stinger);
    impl_->transitionBar->setKind(impl_->project.transitionKind);
    impl_->transitionBar->setDurationMs(
        static_cast<int>(impl_->project.transitionDurationMs));

    impl_->position = 0.0F;
    impl_->autoRunning = false;
    impl_->playlistRunning = false;
    impl_->playlistIndex = -1;
    impl_->ftb = false;
    impl_->transitionBar->setFtb(false);
    impl_->transitionBar->setAutoRunning(false);
    impl_->transitionBar->setPosition(0.0F);

    impl_->previewOverlays = false;
    if (impl_->previewOverlaysToggle) {
        QSignalBlocker blocker(impl_->previewOverlaysToggle);
        impl_->previewOverlaysToggle->setChecked(false);
    }
    for (int layer = 0; layer < 4; ++layer) {
        impl_->overlayClocks[layer].invalidate();
    }
    for (const auto& overlay : impl_->project.overlays) {
        if (overlay.enabled && overlay.layer >= 1 && overlay.layer <= 4) {
            impl_->overlayClocks[overlay.layer - 1].restart();
        }
    }
    refreshOverlayButtons();

    impl_->compositor->sync(impl_->inputService->inputs());

    const auto& state = impl_->switcher->state();
    impl_->selectedSceneId = state.programInputId;
    if (!impl_->inputService->find(impl_->selectedSceneId)) {
        impl_->selectedSceneId.clear();
        for (const auto& input : impl_->inputService->inputs()) {
            if (input.isScene()) {
                impl_->selectedSceneId = input.id;
                break;
            }
        }
    }

    if (impl_->tickTimer) {
        impl_->tickTimer->setInterval(1000 / std::max(1, impl_->project.fps));
    }

    if (impl_->outputWindow) {
        impl_->outputWindow->setHideCursor(impl_->project.outputs.externalHideCursor);
        impl_->outputWindow->setAlwaysOnTop(impl_->project.outputs.externalAlwaysOnTop);
        const auto screens = QGuiApplication::screens();
        const int requested = impl_->project.outputs.externalScreen;
        if (requested >= 0 && requested < screens.size()) {
            impl_->outputWindow->setScreen(screens[requested]);
        }
    }

    refreshPanels();
    refreshStatus();
}

void MainWindow::setCanvasSize(int width, int height, bool persist)
{
    width = std::clamp(width, 320, 7680);
    height = std::clamp(height, 180, 4320);
    impl_->project.canvasWidth = width;
    impl_->project.canvasHeight = height;
    impl_->compositor->setCanvasSize(QSize(width, height));
    if (impl_->portraitAction && impl_->landscapeAction) {
        const bool portrait = height > width;
        const QSignalBlocker blockLandscape(impl_->landscapeAction);
        const QSignalBlocker blockPortrait(impl_->portraitAction);
        impl_->landscapeAction->setChecked(!portrait);
        impl_->portraitAction->setChecked(portrait);
    }
    if (impl_->program) {
        impl_->program->update();
    }
    if (impl_->preview) {
        impl_->preview->update();
    }
    refreshStatus();
    statusBar()->showMessage(tr("Canvas: %1 × %2").arg(width).arg(height), 4000);
    if (persist) {
        persistProject();
    }
}

void MainWindow::setCanvasMode(bool portrait, bool persist)
{
    int width = impl_->project.canvasWidth;
    int height = impl_->project.canvasHeight;
    if (portrait) {
        if (height > width) {
            return;
        }
        if (width == height) {
            height = std::clamp(qRound(width * 16.0 / 9.0), 180, 4320);
        } else {
            std::swap(width, height);
        }
    } else {
        if (width > height) {
            return;
        }
        if (width == height) {
            width = std::clamp(qRound(height * 16.0 / 9.0), 320, 7680);
        } else {
            std::swap(width, height);
        }
    }
    setCanvasSize(width, height, persist);
}

QSize MainWindow::canvasSize() const
{
    return QSize(impl_->project.canvasWidth, impl_->project.canvasHeight);
}

void MainWindow::applyTheme(theme::ThemeId id)
{
    theme::setTheme(id);
    setStyleSheet(theme::styleSheet(id));
    // StageView and the mixer meters paint with theme::palette() directly, so
    // a repaint is all they need.
    update();
}

void MainWindow::schedulePersist()
{
    if (impl_->persistTimer) {
        impl_->persistTimer->start();
    }
}

void MainWindow::syncProjectFromServices()
{
    impl_->project.inputs = impl_->inputService->inputs();
    const auto& state = impl_->switcher->state();
    impl_->project.programId = state.programInputId;
    impl_->project.previewId = state.previewInputId;
    impl_->project.transitionKind = impl_->transition->state().kind;
    impl_->project.transitionDurationMs = impl_->transition->state().durationMs;

    // Pan, routing and the DSP block live in the audio service; gain and mute
    // are mirrored onto the input descriptor so an older build still opens the
    // project at a sensible level.
    impl_->project.audioMix.clear();
    for (const auto& channel : impl_->audio->channels()) {
        core::AudioMixState mix;
        mix.inputId = channel.inputId;
        mix.pan = channel.pan;
        mix.mixerMask = channel.mixerMask;
        mix.dsp = channel.dsp;
        impl_->project.audioMix.push_back(mix);
    }
    impl_->project.audioBuses = impl_->audio->buses();
    impl_->project.audioBuses[0].gainDb = impl_->settings.masterGainDb;
    impl_->project.audioBuses[0].muted = impl_->settings.masterMuted;
}

void MainWindow::writeSession()
{
    syncProjectFromServices();
    const QString path = sessionPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    core::saveProjectFile(impl_->project, path.toStdString());
}

void MainWindow::persistProject()
{
    if (impl_->persistTimer) {
        impl_->persistTimer->stop();
    }
    writeSession();
    markModified();
}

QAction* MainWindow::addShortcutAction(QMenu* menu, const QString& id,
    const QString& menuText, const QString& label, const QKeySequence& defaultKey,
    std::function<void()> handler, Qt::ShortcutContext context)
{
    auto* action = new QAction(menuText, this);
    addAction(action);
    connect(action, &QAction::triggered, this, handler);
    if (menu) {
        menu->addAction(action);
    }
    registerShortcutAction(action, id, label, defaultKey, context);
    return action;
}

void MainWindow::registerShortcutAction(QAction* action, const QString& id,
    const QString& label, const QKeySequence& defaultKey, Qt::ShortcutContext context)
{
    if (!action) {
        return;
    }
    action->setObjectName(QStringLiteral("shortcut_") + id);
    action->setShortcutContext(context);
    action->setShortcut(defaultKey);
    impl_->shortcutActions[id] = action;
    impl_->shortcuts.push_back({id, label, defaultKey, defaultKey});
}

void MainWindow::loadShortcutSettings()
{
    QSettings settings;
    for (auto& binding : impl_->shortcuts) {
        const QString key = QStringLiteral("shortcuts/") + binding.action;
        if (settings.contains(key)) {
            binding.key = QKeySequence(settings.value(key).toString());
        }
        const auto it = impl_->shortcutActions.find(binding.action);
        if (it != impl_->shortcutActions.end()) {
            it->second->setShortcut(binding.key);
        }
    }
}

void MainWindow::applyShortcutBindings(const std::vector<ShortcutBinding>& bindings)
{
    QSettings settings;
    for (const auto& binding : bindings) {
        settings.setValue(QStringLiteral("shortcuts/") + binding.action,
            binding.key.toString(QKeySequence::PortableText));
        const auto action = impl_->shortcutActions.find(binding.action);
        if (action != impl_->shortcutActions.end()) {
            action->second->setShortcut(binding.key);
        }
        for (auto& current : impl_->shortcuts) {
            if (current.action == binding.action) {
                current.key = binding.key;
                break;
            }
        }
    }
}

void MainWindow::refreshPanels()
{
    const auto all = impl_->inputService->inputs();
    const auto& state = impl_->switcher->state();

    std::vector<core::InputDescriptor> scenes;
    for (const auto& input : all) {
        if (input.isScene()) {
            scenes.push_back(input);
        }
    }

    impl_->scenes->setScenes(scenes, state.programInputId, state.previewInputId);
    if (!impl_->selectedSceneId.empty()) {
        impl_->scenes->selectScene(impl_->selectedSceneId);
    }
    impl_->scenes->setSources(impl_->inputService->find(impl_->selectedSceneId), all);

    impl_->inputsPanel->setInputs(all);
    impl_->inputsPanel->setOverlays(impl_->project.overlays);
    impl_->inputsPanel->setProgramPreview(state.programInputId, state.previewInputId);

    impl_->transitionBar->setLiveTransitionName(tr("%1 → %2")
            .arg(nameOf(state.previewInputId), nameOf(state.programInputId)));

    refreshMixer();
    refreshStage();
}

void MainWindow::refreshStage()
{
    const auto& state = impl_->switcher->state();
    impl_->program->setSourceName(nameOf(state.programInputId));
    impl_->preview->setSourceName(nameOf(state.previewInputId));
    impl_->program->setLive(true);
    impl_->preview->setLive(false);
}

void MainWindow::refreshMixer()
{
    impl_->mixer->setChannels(impl_->inputService->inputs(), impl_->audio->channels());
    impl_->mixer->setBusStates(impl_->audio->buses());
}

void MainWindow::refreshThumbnails()
{
    const auto all = impl_->inputService->inputs();
    const QSize thumb(160, 90);
    for (const auto& input : all) {
        QImage image;
        if (input.isScene()) {
            image = impl_->compositor->renderInput(all, input.id)
                        .scaled(thumb, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        } else {
            image = impl_->compositor->thumbnail(input.id, thumb);
        }
        impl_->thumbnails[input.id] = image;
        impl_->inputsPanel->setThumbnail(input.id, image);
    }
}

void MainWindow::refreshStatus()
{
    impl_->status->setEngineText(tr("ENGINE · Qt Multimedia + ffmpeg"));
    impl_->status->setCanvasText(tr("CANVAS %1×%2 · %3p")
            .arg(impl_->project.canvasWidth)
            .arg(impl_->project.canvasHeight)
            .arg(impl_->project.fps));
    impl_->status->setProjectText(tr("PROJECT · %1").arg(QString::fromStdString(
        impl_->project.name)));

    const bool recording = impl_->recorder->recording();
    const bool streaming = impl_->recorder->streaming();
    impl_->status->setOutputText(tr("OUTPUTS · %1%2")
            .arg(recording ? tr("REC ") : QString())
            .arg(streaming ? tr("STREAM") : (recording ? QString::fromUtf8("—") : tr("—"))));
    impl_->status->setOnAir(recording || streaming);
    impl_->status->setClock(QDateTime::currentDateTime().toString("HH:mm:ss"));

    const auto elapsed = [](qint64 ms) {
        const qint64 seconds = ms / 1000;
        return QString("%1:%2").arg(seconds / 60, 2, 10, QLatin1Char('0')).arg(seconds % 60, 2, 10,
            QLatin1Char('0'));
    };
    impl_->recPill->setText(QString("REC %1").arg(elapsed(recording
                ? impl_->recordClock.elapsed()
                : 0)));
    impl_->streamPill->setText(QString("STREAM %1").arg(elapsed(streaming
                ? impl_->recorder->streamingMillis()
                : 0)));
    setLivePill(impl_->recPill, recording);
    setLivePill(impl_->streamPill, streaming);
    if (impl_->playlistButton) {
        impl_->playlistButton->setText(impl_->playlistRunning ? tr("PlayList ●")
                                                             : tr("PlayList"));
    }

    impl_->projectLabel->setText(tr("%1  ·  %2×%3  %4p")
            .arg(QString::fromStdString(impl_->project.name))
            .arg(impl_->project.canvasWidth)
            .arg(impl_->project.canvasHeight)
            .arg(impl_->project.fps));
    updateMultiCorderStatus();
}

void MainWindow::tick()
{
    const auto all = impl_->inputService->inputs();
    impl_->compositor->refresh(all);

    // Titles read named values from the binding table, so it is refreshed
    // before anything is rendered this tick.
    if (impl_->dataSources) {
        const QHash<QString, QString> values = impl_->dataSources->values();
        if (values != boundValues()) {
            setBoundValues(values);
        }
    }

    if (impl_->playlistRunning && !impl_->project.playlist.manual
        && !impl_->autoRunning && impl_->playlistIndex >= 0
        && impl_->playlistIndex < static_cast<int>(impl_->project.playlist.items.size())) {
        const auto& item = impl_->project.playlist.items[impl_->playlistIndex];
        if (impl_->playlistClock.elapsed() >= item.durationMs) {
            const int next = impl_->playlistIndex + 1;
            if (next < static_cast<int>(impl_->project.playlist.items.size())) {
                playlistActivate(next, false);
            } else if (impl_->project.playlist.loop) {
                playlistActivate(0, false);
            } else {
                stopPlaylist();
            }
        }
    }

    for (auto& overlay : impl_->project.overlays) {
        if (!overlay.enabled || overlay.durationMs <= 0 || overlay.layer < 1
            || overlay.layer > 4) {
            continue;
        }
        auto& clock = impl_->overlayClocks[overlay.layer - 1];
        if (clock.isValid() && clock.elapsed() >= overlay.durationMs) {
            overlay.enabled = false;
            clock.invalidate();
            refreshOverlayButtons();
            schedulePersist();
        }
    }

    // Advance/complete AUTO before sampling the buses. Completing the take
    // first means the frame rendered for this tick already belongs to the new
    // program, so the old program cannot be shown for one extra frame after
    // the transition ends.
    if (impl_->autoRunning) {
        const float progress = static_cast<float>(impl_->autoClock.elapsed())
            / static_cast<float>(std::max<std::uint32_t>(impl_->transition->state().durationMs, 1));
        impl_->position = std::clamp(progress, 0.0F, 1.0F);
        impl_->transition->setPosition(impl_->position);
        impl_->transitionBar->setPosition(impl_->position);

        // A stinger switches at its clip's cut point, which is usually before
        // the clip ends. Taking here, inside the tick and before the buses are
        // sampled, is the same order AUTO already uses for its final take.
        if (impl_->transition->takeCut()) {
            refreshPanels();
        }

        if (impl_->position >= 1.0F) {
            impl_->autoRunning = false;
            impl_->position = 0.0F;
            if (!impl_->transition->cutDone()) {
                impl_->switcher->take();
            }
            impl_->transition->beginTransition();
            impl_->transitionBar->setAutoRunning(false);
            impl_->transitionBar->setPosition(0.0F);
            if (impl_->stinger) {
                impl_->stinger->close();
            }
            refreshPanels();
            persistProject();
        }
    }

    const auto& state = impl_->switcher->state();
    QImage programFrame = impl_->compositor->renderInput(all, state.programInputId);
    const int sourceFps = std::max(1, impl_->project.fps);
    const int previewFps = impl_->settings.previewFps > 0 ? impl_->settings.previewFps
                                                          : sourceFps;
    const int previewEvery = std::max(1, sourceFps / std::max(1, previewFps));
    const bool previewNeeded = impl_->autoRunning || impl_->position > 0.001F
        || impl_->cachedPreview.isNull() || state.previewInputId != impl_->lastPreviewId
        || impl_->previewCounter++ % previewEvery == 0;
    QImage previewFrame = impl_->cachedPreview;
    if (previewNeeded) {
        previewFrame = impl_->compositor->renderInput(all, state.previewInputId);
        impl_->cachedPreview = previewFrame;
    }

    if (state.programInputId != impl_->lastProgramId) {
        impl_->lastProgramId = state.programInputId;
        triggerEvent(QStringLiteral("program.changed"), state.programInputId);
    }
    if (state.previewInputId != impl_->lastPreviewId) {
        impl_->lastPreviewId = state.previewInputId;
        triggerEvent(QStringLiteral("preview.changed"), state.previewInputId);
    }
    if (impl_->tally) {
        const QString programName = nameOf(state.programInputId);
        const QString previewName = nameOf(state.previewInputId);
        if (programName != impl_->lastTallyProgram || previewName != impl_->lastTallyPreview) {
            impl_->lastTallyProgram = programName;
            impl_->lastTallyPreview = previewName;
            impl_->tally->setState(programName, previewName);
        }
    }

    const bool hasOverlay = std::any_of(impl_->project.overlays.begin(),
        impl_->project.overlays.end(), [](const auto& overlay) {
            return overlay.enabled && !overlay.inputId.empty();
        });

    if (impl_->position > 0.001F) {
        programFrame = impl_->compositor->mix(programFrame, previewFrame,
            impl_->transition->state().kind, impl_->position);
    }
    // The stinger clip covers the mix: it is the animation the operator sees,
    // and the programme under it has already switched at the clip's cut point.
    // The frame index comes from the transition position, so a T-Bar scrub and
    // an AUTO run stay in step with the same clock.
    if (impl_->stinger && impl_->stinger->isOpen() && impl_->position > 0.0F) {
        const qint64 elapsed = static_cast<qint64>(impl_->position
            * static_cast<float>(std::max<std::uint32_t>(
                impl_->transition->state().durationMs, 1)));
        const QImage clip = impl_->stinger->frameForElapsed(elapsed);
        if (!clip.isNull()) {
            QPainter painter(&programFrame);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter.drawImage(QRectF(0, 0, programFrame.width(), programFrame.height()), clip);
        }
    }
    impl_->program->setTransition(impl_->position);

    // Downstream overlays sit above the transition but below fade-to-black,
    // matching the standard downstream key bus order.
    if (hasOverlay) {
        programFrame = impl_->compositor->applyOverlays(programFrame, all,
            impl_->project.overlays);
        if (impl_->previewOverlays) {
            previewFrame = impl_->compositor->applyOverlays(previewFrame, all,
                impl_->project.overlays);
        }
    }

    if (impl_->alert.active()) {
        programFrame = impl_->alert.compose(programFrame);
    }

    // Annotations sit above the overlays and the alert, because they are the
    // operator's own commentary on the finished picture. They stay out of the
    // MultiCorder clean path below, which re-renders each source.
    if (impl_->telestratorActive || !impl_->telestrator.empty()) {
        impl_->telestrator.tick(impl_->telestratorClock.elapsed());
        programFrame = impl_->telestrator.compose(programFrame,
            impl_->telestratorClock.elapsed());
    }

    if (impl_->ftb) {
        programFrame = impl_->compositor->fadeToBlack(programFrame, 1.0F);
    }
    programReplayBuffer().push(programFrame, QDateTime::currentMSecsSinceEpoch());

    impl_->lastProgramFrame = programFrame;
    impl_->program->setFrame(programFrame);
    impl_->preview->setFrame(previewFrame);
    if (impl_->outputWindow) {
        impl_->outputWindow->setFrame(programFrame);
    }
    refreshMultiview(programFrame, previewFrame);
    impl_->recorder->submit(programFrame);
    for (const auto& [id, recorder] : impl_->multiCorders) {
        if (!recorder) {
            continue;
        }
        // MultiCorder records each source cleanly, without the programme
        // overlays, alert banner or fade-to-black applied above.
        recorder->submit(impl_->compositor->renderInput(all, id));
    }

    if (impl_->audioEngine) {
        impl_->audioEngine->setChannels(impl_->audio->channels());
        impl_->mixer->setMasterLevel(impl_->audioEngine->masterLevelDb());
        impl_->mixer->setChannelLevels(impl_->audioEngine->channelLevels());
        impl_->mixer->setChannelMeters(impl_->audioEngine->channelMeters());
        std::array<float, core::kAudioBusCount> busLevels {};
        for (int index = 0; index < core::kAudioBusCount; ++index) {
            busLevels[static_cast<size_t>(index)]
                = impl_->audioEngine->busLevelDb(static_cast<core::AudioBus>(index));
        }
        impl_->mixer->setBusLevels(busLevels);
    }

    const int thumbnailEvery = std::max(1,
        sourceFps / std::max(1, impl_->settings.thumbnailFps));
    if (++impl_->tickCount % thumbnailEvery == 0) {
        refreshThumbnails();
    }
}

void MainWindow::onCut()
{
    impl_->autoRunning = false;
    impl_->transitionBar->setAutoRunning(false);
    if (impl_->stinger) {
        impl_->stinger->close();
    }
    impl_->switcher->cut();
    resetTransition();
    refreshPanels();
    persistProject();
}

void MainWindow::onAuto()
{
    if (impl_->autoRunning) {
        return;
    }
    impl_->transition->beginTransition();
    impl_->autoRunning = true;
    impl_->autoClock.restart();
    impl_->transitionBar->setAutoRunning(true);

    if (impl_->transition->state().kind != core::TransitionKind::Stinger) {
        if (impl_->stinger) {
            impl_->stinger->close();
        }
        return;
    }

    // The stinger decoder is opened for the run and closed when it ends, so an
    // idle Mixvera never holds a decode process.
    const core::StingerSlot& slot = impl_->transition->stinger();
    if (slot.path.empty()) {
        statusBar()->showMessage(tr("Choose a stinger clip on the transition bar first."),
            6000);
        return;
    }
    if (!impl_->stinger) {
        impl_->stinger = std::make_unique<StingerPlayer>();
        connect(impl_->stinger.get(), &StingerPlayer::message, this,
            [this](const QString& text) { statusBar()->showMessage(text, 8000); });
        impl_->stinger->setAudioSink([this](const QByteArray& pcm) {
            if (!impl_->audioEngine) {
                return;
            }
            // The clip joins the mixer under its own id, so its fader, routing
            // and DSP behave like any other input.
            QAudioFormat format;
            format.setSampleRate(AudioEngine::kSampleRate);
            format.setChannelCount(AudioEngine::kChannels);
            format.setSampleFormat(QAudioFormat::Int16);
            impl_->audioEngine->submit("stinger", format, pcm);
        });
    }
    impl_->stinger->setAudioMode(slot.audio);
    QString error;
    // open() starts the decoder from the first frame, and the clock that
    // indexes it was restarted just above, so no separate rewind is needed.
    if (!impl_->stinger->open(QString::fromStdString(slot.path),
            impl_->compositor->canvasSize(), std::max(1, impl_->project.fps), &error)) {
        statusBar()->showMessage(error, 8000);
    }
}

void MainWindow::onPtz()
{
    PtzDialog dialog(impl_->ptz.get(), this);
    dialog.exec();
    // The dialog writes the camera live; storing the block keeps the address
    // and presets with the project.
    impl_->project.ptz = dialog.camera();
    persistProject();
}

void MainWindow::setTelestratorActive(bool active)
{
    impl_->telestratorActive = active;
    impl_->program->setDrawingEnabled(active);
    if (impl_->outputWindow) {
        impl_->outputWindow->setDrawingEnabled(active);
    }
    if (!active) {
        impl_->telestrator.endStroke(impl_->telestratorClock.elapsed());
    }
    if (impl_->telestratorAction && impl_->telestratorAction->isChecked() != active) {
        QSignalBlocker blocker(impl_->telestratorAction);
        impl_->telestratorAction->setChecked(active);
    }
    statusBar()->showMessage(active
            ? tr("Telestrator on: draw on the program monitor or the external output.")
            : tr("Telestrator off."),
        4000);
}

void MainWindow::onStrokeStarted(QPointF point)
{
    if (!impl_->telestratorActive) {
        return;
    }
    impl_->telestrator.beginStroke(point, impl_->telestratorClock.elapsed());
}

void MainWindow::onStrokeMoved(QPointF point)
{
    if (!impl_->telestratorActive) {
        return;
    }
    impl_->telestrator.extendStroke(point);
}

void MainWindow::onStrokeEnded()
{
    if (!impl_->telestratorActive) {
        return;
    }
    impl_->telestrator.endStroke(impl_->telestratorClock.elapsed());
}

void MainWindow::onTbarMoved(float position)
{
    if (impl_->autoRunning) {
        return;
    }
    impl_->position = std::clamp(position, 0.0F, 1.0F);
    impl_->transition->setPosition(impl_->position);
    impl_->transitionBar->setPosition(impl_->position);

    // Scrubbing a stinger with the T-Bar needs the clip loaded too, and the
    // decoder is only opened on demand.
    if (impl_->transition->state().kind == core::TransitionKind::Stinger
        && impl_->position > 0.0F && (!impl_->stinger || !impl_->stinger->isOpen())) {
        const core::StingerSlot& slot = impl_->transition->stinger();
        if (!slot.path.empty()) {
            if (!impl_->stinger) {
                impl_->stinger = std::make_unique<StingerPlayer>();
                connect(impl_->stinger.get(), &StingerPlayer::message, this,
                    [this](const QString& text) { statusBar()->showMessage(text, 8000); });
                impl_->stinger->setAudioSink([this](const QByteArray& pcm) {
                    if (!impl_->audioEngine) {
                        return;
                    }
                    QAudioFormat format;
                    format.setSampleRate(AudioEngine::kSampleRate);
                    format.setChannelCount(AudioEngine::kChannels);
                    format.setSampleFormat(QAudioFormat::Int16);
                    impl_->audioEngine->submit("stinger", format, pcm);
                });
            }
            impl_->stinger->setAudioMode(slot.audio);
            QString error;
            impl_->stinger->open(QString::fromStdString(slot.path),
                impl_->compositor->canvasSize(), std::max(1, impl_->project.fps), &error);
        }
    }
}

void MainWindow::onTbarReleased()
{
    if (impl_->autoRunning) {
        return;
    }
    // The T-Bar shares the transition's completion rule: a stinger completes
    // at its cut point, everything else at half way.
    const bool completed = impl_->transition->cutDone()
        || impl_->position >= impl_->transition->releasePosition();
    if (completed && !impl_->transition->cutDone()) {
        impl_->switcher->take();
    }
    impl_->transition->beginTransition();
    resetTransition();
    refreshPanels();
    persistProject();
}

void MainWindow::onFtbToggled(bool engaged)
{
    impl_->ftb = engaged;
}

void MainWindow::onOverlayToggled(int layer)
{
    core::OverlayLayer* overlay = nullptr;
    for (auto& candidate : impl_->project.overlays) {
        if (candidate.layer == layer) {
            overlay = &candidate;
            break;
        }
    }
    if (overlay && overlay->enabled) {
        setOverlay(layer, overlay->inputId, false);
        return;
    }
    if (overlay && !overlay->inputId.empty()) {
        setOverlay(layer, overlay->inputId, true);
        return;
    }

    const std::string selected = impl_->inputsPanel->selectedId();
    if (!selected.empty()) {
        setOverlay(layer, selected, true);
        return;
    }
    if (auto* button = impl_->overlayButtons[layer - 1]) {
        showOverlayMenu(layer, button->mapToGlobal(button->rect().center()));
    }
}

void MainWindow::onOverlaySettings()
{
    OverlaySettingsDialog dialog(impl_->inputService->inputs(), impl_->project.overlays, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    impl_->project.overlays = dialog.overlays();
    for (int layer = 1; layer <= 4; ++layer) {
        const auto& overlay = impl_->project.overlays[static_cast<std::size_t>(layer - 1)];
        if (overlay.enabled) {
            impl_->overlayClocks[layer - 1].restart();
        } else {
            impl_->overlayClocks[layer - 1].invalidate();
        }
    }
    refreshOverlayButtons();
    schedulePersist();
}

void MainWindow::showOverlayMenu(int layer, const QPoint& globalPos)
{
    QMenu menu(this);
    QAction* none = menu.addAction(tr("None (clear layer)"));
    menu.addSeparator();

    std::string assigned;
    for (const auto& overlay : impl_->project.overlays) {
        if (overlay.layer == layer) {
            assigned = overlay.inputId;
        }
    }

    std::vector<std::pair<QAction*, std::string>> entries;
    for (const auto& input : impl_->inputService->inputs()) {
        QAction* action = menu.addAction(QString::fromStdString(input.name));
        action->setCheckable(true);
        action->setChecked(input.id == assigned);
        entries.emplace_back(action, input.id);
    }

    QAction* chosen = menu.exec(globalPos);
    if (!chosen) {
        return;
    }
    if (chosen == none) {
        setOverlay(layer, {}, false);
        return;
    }
    for (const auto& [action, inputId] : entries) {
        if (action == chosen) {
            setOverlay(layer, inputId, true);
            return;
        }
    }
}

void MainWindow::setOverlay(int layer, const std::string& inputId, bool enabled)
{
    if (layer < 1 || layer > 4) {
        return;
    }
    for (int index = 1; index <= 4; ++index) {
        const bool exists = std::any_of(impl_->project.overlays.begin(),
            impl_->project.overlays.end(),
            [index](const auto& overlay) { return overlay.layer == index; });
        if (!exists) {
            core::OverlayLayer overlay;
            overlay.layer = index;
            impl_->project.overlays.push_back(overlay);
        }
    }
    for (auto& overlay : impl_->project.overlays) {
        if (!inputId.empty() && overlay.layer != layer && overlay.inputId == inputId) {
            overlay.inputId.clear();
            overlay.enabled = false;
        }
        if (overlay.layer == layer) {
            overlay.inputId = inputId;
            overlay.enabled = enabled && !inputId.empty();
            if (overlay.enabled) {
                impl_->overlayClocks[layer - 1].restart();
            } else {
                impl_->overlayClocks[layer - 1].invalidate();
            }
        }
    }
    refreshOverlayButtons();
    schedulePersist();
}

void MainWindow::refreshOverlayButtons()
{
    for (int layer = 1; layer <= 4; ++layer) {
        QPushButton* button = impl_->overlayButtons[layer - 1];
        if (!button) {
            continue;
        }
        const core::OverlayLayer* overlay = nullptr;
        for (const auto& candidate : impl_->project.overlays) {
            if (candidate.layer == layer) {
                overlay = &candidate;
                break;
            }
        }
        const bool enabled = overlay && overlay->enabled && !overlay->inputId.empty();
        QSignalBlocker blocker(button);
        button->setChecked(enabled);
        if (overlay && !overlay->inputId.empty()) {
            button->setToolTip(tr("Overlay %1 — %2 (%3)\nClick to toggle, right-click to choose an input")
                    .arg(layer)
                    .arg(nameOf(overlay->inputId))
                    .arg(enabled ? tr("on") : tr("off")));
        } else {
            button->setToolTip(tr("Overlay %1 — unassigned\nClick to choose an input")
                    .arg(layer));
        }
    }
    if (impl_->inputsPanel) {
        impl_->inputsPanel->setOverlays(impl_->project.overlays);
    }
}

void MainWindow::onOverlayAssigned(const QString& id, int layer)
{
    setOverlay(layer, id.toStdString(), true);
    statusBar()->showMessage(tr("%1 assigned to overlay %2")
            .arg(nameOf(id.toStdString()))
            .arg(layer),
        4000);
}

void MainWindow::onOverlayCleared(const QString& id)
{
    const std::string inputId = id.toStdString();
    bool changed = false;
    for (auto& overlay : impl_->project.overlays) {
        if (overlay.inputId == inputId) {
            overlay.inputId.clear();
            overlay.enabled = false;
            changed = true;
        }
    }
    if (!changed) {
        return;
    }
    refreshOverlayButtons();
    schedulePersist();
    statusBar()->showMessage(tr("%1 removed from overlays").arg(nameOf(inputId)), 4000);
}

void MainWindow::onChromaKey(const QString& id, const QString& mode)
{
    const auto* input = impl_->inputService->find(id.toStdString());
    if (!input || !inputSupportsChromaKey(input->kind)) {
        return;
    }
    if (mode != "off" && mode != "green" && mode != "blue") {
        return;
    }

    auto copy = *input;
    if (mode == "off") {
        copy.params["chromaEnabled"] = "0";
    } else {
        copy.params["chromaEnabled"] = "1";
        copy.params["chromaPreset"] = mode.toStdString();
        copy.params["chromaColor"] = mode == "green" ? "#00ff00" : "#0000ff";
        if (copy.params.find("chromaSimilarity") == copy.params.end()) {
            copy.params["chromaSimilarity"] = "35";
        }
        if (copy.params.find("chromaSmoothness") == copy.params.end()) {
            copy.params["chromaSmoothness"] = "18";
        }
        if (copy.params.find("chromaSpill") == copy.params.end()) {
            copy.params["chromaSpill"] = "60";
        }
    }
    impl_->inputService->update(copy);
    refreshPanels();
    schedulePersist();
    statusBar()->showMessage(mode == "off"
            ? tr("Chroma key removed from %1").arg(nameOf(copy.id))
            : tr("Chroma key set on %1").arg(nameOf(copy.id)),
        4000);
}

void MainWindow::onTitleAction(const QString& id, const QString& action)
{
    const auto* input = impl_->inputService->find(id.toStdString());
    if (!input || input->kind != core::InputKind::Title) {
        return;
    }
    auto copy = *input;
    const auto read = [&copy](const char* key) {
        const auto it = copy.params.find(key);
        return it == copy.params.end() ? QString() : QString::fromStdString(it->second);
    };
    const auto write = [&copy](const char* key, qint64 value) {
        copy.params[key] = std::to_string(value);
    };
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    bool changed = true;

    if (action == "elements") {
        const QString packagePath = read(title_params::kPackage);
        const TitlePackage package = TitlePackage::load(packagePath);
        if (!package.isValid()) {
            QMessageBox::warning(this, tr("Title Elements"),
                tr("This title input does not have a readable GT title package."));
            return;
        }
        QHash<QString, QString> texts;
        QHash<QString, QColor> colours;
        QHash<QString, QString> images;
        QHash<QString, QString> effectValues;
        for (const auto& entry : copy.params) {
            const QString key = QString::fromStdString(entry.first);
            const QString value = QString::fromStdString(entry.second);
            if (key.startsWith(QLatin1String(title_params::kTextPrefix))) {
                texts.insert(key.mid(10), value);
            } else if (key.startsWith(QLatin1String(title_params::kColourPrefix))) {
                const QColor colour(value);
                if (colour.isValid()) {
                    colours.insert(key.mid(11), colour);
                }
            } else if (key.startsWith(QLatin1String(title_params::kImagePrefix))) {
                images.insert(key.mid(11), value);
            } else if (key.startsWith(QLatin1String(title_params::kEffectPrefix))) {
                effectValues.insert(key.mid(12), value);
            }
        }
        TitleElementDialog dialog(package, texts, colours, images, canvasSize(), this,
            effectValues);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        texts = dialog.textValues();
        colours = dialog.colourValues();
        images = dialog.imageValues();
        effectValues = dialog.effectValues();
        for (auto it = copy.params.begin(); it != copy.params.end();) {
            const QString key = QString::fromStdString(it->first);
            if (key.startsWith(QLatin1String(title_params::kTextPrefix))
                || key.startsWith(QLatin1String(title_params::kColourPrefix))
                || key.startsWith(QLatin1String(title_params::kImagePrefix))
                || key.startsWith(QLatin1String(title_params::kEffectPrefix))) {
                it = copy.params.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = texts.constBegin(); it != texts.constEnd(); ++it) {
            copy.params[title_params::textKey(it.key()).toStdString()]
                = it.value().toStdString();
        }
        for (auto it = colours.constBegin(); it != colours.constEnd(); ++it) {
            copy.params[title_params::colourKey(it.key()).toStdString()]
                = it.value().name(QColor::HexRgb).toStdString();
        }
        for (auto it = images.constBegin(); it != images.constEnd(); ++it) {
            copy.params[title_params::imageKey(it.key()).toStdString()]
                = it.value().toStdString();
        }
        for (auto it = effectValues.constBegin(); it != effectValues.constEnd(); ++it) {
            copy.params[title_params::effectKey(it.key()).toStdString()]
                = it.value().toStdString();
        }
        impl_->inputService->update(copy);
        refreshPanels();
        schedulePersist();
        statusBar()->showMessage(tr("Title elements updated for %1").arg(nameOf(copy.id)),
            4000);
        return;
    }

    if (action == "presetSave") {
        const auto presetKey = [](int index, const QString& field) {
            return QStringLiteral("titlePreset:%1:%2").arg(index).arg(field);
        };
        int index = -1;
        for (int candidate = 0; candidate < 10; ++candidate) {
            if (copy.params.find(presetKey(candidate, QStringLiteral("label")).toStdString())
                == copy.params.end()) {
                index = candidate;
                break;
            }
        }
        if (index < 0) {
            QMessageBox::information(this, tr("Title Presets"),
                tr("All 10 title preset slots are in use. Delete the presets first."));
            return;
        }
        bool accepted = false;
        const QString label = QInputDialog::getText(this, tr("Save Title Preset"),
            tr("Preset name:"), QLineEdit::Normal, tr("Preset %1").arg(index + 1),
            &accepted);
        if (!accepted) {
            return;
        }
        copy.params[presetKey(index, QStringLiteral("label")).toStdString()]
            = (label.trimmed().isEmpty() ? tr("Preset %1").arg(index + 1) : label.trimmed())
                  .toStdString();
        for (const auto& entry : copy.params) {
            const QString key = QString::fromStdString(entry.first);
            if (key.startsWith(QLatin1String(title_params::kTextPrefix))
                || key.startsWith(QLatin1String(title_params::kColourPrefix))
                || key.startsWith(QLatin1String(title_params::kImagePrefix))) {
                copy.params[presetKey(index, key).toStdString()] = entry.second;
            }
        }
        impl_->inputService->update(copy);
        refreshPanels();
        schedulePersist();
        statusBar()->showMessage(tr("Title preset saved for %1").arg(nameOf(copy.id)), 4000);
        return;
    }

    if (action == "presetNext" || action == "presetPrev" || action == "presetClear") {
        const QString presetPrefix = QStringLiteral("titlePreset:");
        if (action == "presetClear") {
            for (auto it = copy.params.begin(); it != copy.params.end();) {
                if (QString::fromStdString(it->first).startsWith(presetPrefix)) {
                    it = copy.params.erase(it);
                } else {
                    ++it;
                }
            }
            impl_->inputService->update(copy);
            refreshPanels();
            schedulePersist();
            statusBar()->showMessage(tr("Title presets deleted for %1").arg(nameOf(copy.id)),
                4000);
            return;
        }
        QVector<int> indices;
        for (int candidate = 0; candidate < 10; ++candidate) {
            if (copy.params.find(QStringLiteral("titlePreset:%1:label").arg(candidate)
                    .toStdString())
                != copy.params.end()) {
                indices.append(candidate);
            }
        }
        if (indices.isEmpty()) {
            QMessageBox::information(this, tr("Title Presets"),
                tr("No title presets are saved for this input."));
            return;
        }
        const int current = read("titlePresetActive").toInt();
        int position = indices.indexOf(current);
        if (position < 0) {
            position = action == "presetNext" ? -1 : 0;
        }
        const int step = action == "presetNext" ? 1 : -1;
        const int next = indices.at((position + step + indices.size()) % indices.size());
        const QString prefix = QStringLiteral("titlePreset:%1:").arg(next);
        for (auto it = copy.params.begin(); it != copy.params.end();) {
            const QString key = QString::fromStdString(it->first);
            if (key.startsWith(QLatin1String(title_params::kTextPrefix))
                || key.startsWith(QLatin1String(title_params::kColourPrefix))
                || key.startsWith(QLatin1String(title_params::kImagePrefix))) {
                it = copy.params.erase(it);
            } else {
                ++it;
            }
        }
        QVector<QPair<QString, QString>> presetEntries;
        for (const auto& entry : copy.params) {
            const QString key = QString::fromStdString(entry.first);
            if (key.startsWith(prefix) && key != prefix + QLatin1String("label")) {
                presetEntries.append({ key.mid(prefix.size()),
                    QString::fromStdString(entry.second) });
            }
        }
        for (const auto& entry : presetEntries) {
            copy.params[entry.first.toStdString()] = entry.second.toStdString();
        }
        write("titlePresetActive", next);
        write("titlePresetChanged", now);
        impl_->inputService->update(copy);
        refreshPanels();
        schedulePersist();
        statusBar()->showMessage(tr("Title preset applied: %1")
                .arg(QString::fromStdString(copy.params.at(
                    QStringLiteral("titlePreset:%1:label").arg(next).toStdString()))),
            4000);
        return;
    }

    if (action == "countdownStart") {
        qint64 duration = read("countdownSeconds").toLongLong();
        if (duration <= 0) {
            duration = 300;
        }
        qint64 remaining = read("countdownRemaining").toLongLong();
        if (read("countdownEnd").toLongLong() > now) {
            changed = false;
        } else {
            if (remaining <= 0 || remaining > duration * 1000) {
                remaining = duration * 1000;
            }
            write("countdownEnd", now + remaining);
            write("countdownRemaining", remaining);
            write("countdownPaused", 0);
        }
    } else if (action == "countdownPause") {
        const qint64 end = read("countdownEnd").toLongLong();
        if (end <= 0) {
            changed = false;
        } else {
            const qint64 remaining = std::max<qint64>(0, end - now);
            write("countdownEnd", 0);
            write("countdownRemaining", remaining);
            write("countdownPaused", 1);
        }
    } else if (action == "countdownReset") {
        qint64 duration = read("countdownSeconds").toLongLong();
        if (duration <= 0) {
            duration = 300;
        }
        write("countdownEnd", 0);
        write("countdownRemaining", duration * 1000);
        write("countdownPaused", 0);
    } else if (action == "homePlus" || action == "homeMinus" || action == "awayPlus"
        || action == "awayMinus") {
        const bool home = action.startsWith("home");
        const bool plus = action.endsWith("Plus");
        const char* key = home ? "scoreHome" : "scoreAway";
        const int score = std::max(0, read(key).toInt() + (plus ? 1 : -1));
        write(key, score);
    } else if (action == "captionSet") {
        bool accepted = false;
        const QString text = QInputDialog::getMultiLineText(this, tr("Subtitle Text"),
            tr("Text shown on program:"), read("text"), &accepted);
        if (accepted) {
            copy.params["text"] = text.toStdString();
        } else {
            changed = false;
        }
    } else if (action == "captionNext" || action == "captionPrev") {
        const QStringList lines = read("captions").split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        if (lines.isEmpty()) {
            changed = false;
        } else {
            const int count = static_cast<int>(lines.size());
            int index = read("captionIndex").toInt();
            index = (index + (action == "captionNext" ? 1 : -1) + count) % count;
            write("captionIndex", index);
            copy.params["text"] = lines[index].trimmed().toStdString();
        }
    } else if (action == "captionClear") {
        copy.params["text"].clear();
    } else {
        changed = false;
    }

    if (!changed) {
        return;
    }
    impl_->inputService->update(copy);
    refreshPanels();
    schedulePersist();
}

void MainWindow::onSnapshot()
{
    QImage frame = impl_->lastProgramFrame;
    if (frame.isNull()) {
        const auto all = impl_->inputService->inputs();
        const auto& state = impl_->switcher->state();
        frame = impl_->compositor->renderInput(all, state.programInputId);
        frame = impl_->compositor->applyOverlays(frame, all, impl_->project.overlays);
        if (impl_->ftb) {
            frame = impl_->compositor->fadeToBlack(frame, 1.0F);
        }
    }
    if (frame.isNull()) {
        return;
    }

    const QString directory = outputDirectory();
    QDir().mkpath(directory);
    const QString file = QDir(directory).filePath(
        QString("Mixvera_snapshot_%1.png")
            .arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")));
    if (!frame.save(file, "PNG")) {
        QMessageBox::warning(this, tr("Snapshot"),
            tr("The snapshot could not be saved to %1.").arg(file));
        return;
    }
    statusBar()->showMessage(tr("Snapshot saved: %1").arg(file), 6000);
}

void MainWindow::resetTransition()
{
    impl_->position = 0.0F;
    impl_->transition->setPosition(0.0F);
    impl_->transitionBar->setPosition(0.0F);
    if (impl_->stinger) {
        impl_->stinger->close();
    }
}

void MainWindow::onSceneSelected(const QString& id)
{
    impl_->selectedSceneId = id.toStdString();
    impl_->selectedSourceId.clear();
    impl_->scenes->setSources(impl_->inputService->find(impl_->selectedSceneId),
        impl_->inputService->inputs());
    previewInput(impl_->selectedSceneId);
}

void MainWindow::onSceneActivated(const QString& id)
{
    cutTo(id.toStdString());
}

void MainWindow::onSceneAdd()
{
    core::InputDescriptor scene;
    scene.id = impl_->inputService->uniqueId("scene");
    scene.kind = core::InputKind::Scene;
    const QString number = QString::fromStdString(scene.id).section('-', 1);
    scene.name = tr("Scene %1").arg(number).toStdString();
    impl_->inputService->add(scene);
    impl_->selectedSceneId = scene.id;
    previewInput(scene.id);
    refreshPanels();
    persistProject();
}

void MainWindow::onSceneDuplicate()
{
    const auto* current = impl_->inputService->find(impl_->selectedSceneId);
    if (!current) {
        return;
    }
    core::InputDescriptor copy = *current;
    copy.id = impl_->inputService->uniqueId("scene");
    copy.name = tr("%1 copy").arg(QString::fromStdString(current->name)).toStdString();
    impl_->inputService->add(copy);
    impl_->selectedSceneId = copy.id;
    refreshPanels();
    persistProject();
}

void MainWindow::onSceneRemove()
{
    std::size_t sceneCount = 0;
    for (const auto& input : impl_->inputService->inputs()) {
        if (input.isScene()) {
            ++sceneCount;
        }
    }
    if (sceneCount <= 1) {
        QMessageBox::information(this, tr("Remove Scene"),
            tr("A project needs at least one scene."));
        return;
    }
    const std::string id = impl_->selectedSceneId;
    if (id.empty()) {
        return;
    }
    impl_->inputService->remove(id);
    impl_->selectedSceneId.clear();
    for (const auto& input : impl_->inputService->inputs()) {
        if (input.isScene()) {
            impl_->selectedSceneId = input.id;
            break;
        }
    }
    previewInput(impl_->selectedSceneId);
    impl_->switcher->cut();
    resetTransition();
    refreshPanels();
    persistProject();
}

void MainWindow::onSceneRenamed(const QString& id, const QString& name)
{
    impl_->inputService->rename(id.toStdString(), name.toStdString());
    refreshPanels();
    persistProject();
}

void MainWindow::onSourceSelected(const QString& id)
{
    impl_->selectedSourceId = id.toStdString();
}

void MainWindow::onSourceAdd()
{
    std::vector<core::InputDescriptor> candidates;
    QStringList names;
    for (const auto& input : impl_->inputService->inputs()) {
        if (input.isScene()) {
            continue;
        }
        const auto* current = impl_->inputService->find(impl_->selectedSceneId);
        bool alreadyInside = false;
        if (current) {
            for (const auto& item : current->items) {
                if (item.inputId == input.id) {
                    alreadyInside = true;
                    break;
                }
            }
        }
        if (alreadyInside) {
            continue;
        }
        candidates.push_back(input);
        names << QString::fromStdString(input.name);
    }
    if (candidates.empty()) {
        QMessageBox::information(this, tr("Add Source"),
            tr("Every input is already used by this scene."));
        return;
    }

    bool accepted = false;
    const QString chosen = QInputDialog::getItem(this, tr("Add Source"),
        tr("Input to add to the current scene:"), names, 0, false, &accepted);
    if (!accepted) {
        return;
    }
    const int index = names.indexOf(chosen);
    if (index < 0) {
        return;
    }

    auto* scene = impl_->inputService->find(impl_->selectedSceneId);
    if (!scene) {
        return;
    }
    auto copy = *scene;
    copy.items.push_back({candidates[index].id, 0.0F, 0.0F, 1.0F, 1.0F, 1.0F, true});
    impl_->inputService->update(copy);
    refreshPanels();
    persistProject();
}

void MainWindow::onSourceRemove()
{
    auto* scene = impl_->inputService->find(impl_->selectedSceneId);
    if (!scene || impl_->selectedSourceId.empty()) {
        return;
    }
    auto copy = *scene;
    copy.items.erase(std::remove_if(copy.items.begin(), copy.items.end(),
                         [this](const auto& item) {
                             return item.inputId == impl_->selectedSourceId;
                         }),
        copy.items.end());
    impl_->inputService->update(copy);
    impl_->selectedSourceId.clear();
    refreshPanels();
    persistProject();
}

void MainWindow::onSourceMove(const QString& id, int delta)
{
    auto* scene = impl_->inputService->find(impl_->selectedSceneId);
    if (!scene) {
        return;
    }
    auto copy = *scene;
    for (std::size_t index = 0; index < copy.items.size(); ++index) {
        if (copy.items[index].inputId != id.toStdString()) {
            continue;
        }
        const int target = static_cast<int>(index) + delta;
        if (target < 0 || target >= static_cast<int>(copy.items.size())) {
            return;
        }
        std::swap(copy.items[index], copy.items[static_cast<std::size_t>(target)]);
        break;
    }
    impl_->inputService->update(copy);
    refreshPanels();
    persistProject();
}

void MainWindow::onSourceVisibility(const QString& id, bool visible)
{
    auto* scene = impl_->inputService->find(impl_->selectedSceneId);
    if (!scene) {
        return;
    }
    auto copy = *scene;
    for (auto& item : copy.items) {
        if (item.inputId == id.toStdString()) {
            item.visible = visible;
        }
    }
    impl_->inputService->update(copy);
    refreshPanels();
    persistProject();
}

void MainWindow::onAddInput()
{
    AddInputDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const core::InputDescriptor base = dialog.descriptor();
    const QString prefix = kindPrefix(base.kind);
    const QString baseName = QString::fromStdString(base.name).trimmed().isEmpty()
        ? InputPanel::kindLabel(base.kind)
        : QString::fromStdString(base.name).trimmed();
    const int copies = std::max(1, dialog.count());
    std::string lastId;

    const auto uniqueName = [this](const QString& wanted) {
        const auto taken = [this](const QString& candidate) {
            for (const auto& input : impl_->inputService->inputs()) {
                if (QString::fromStdString(input.name) == candidate) {
                    return true;
                }
            }
            return false;
        };
        if (!taken(wanted)) {
            return wanted;
        }
        for (int suffix = 2;; ++suffix) {
            const QString candidate = wanted + QLatin1Char(' ') + QString::number(suffix);
            if (!taken(candidate)) {
                return candidate;
            }
        }
    };

    for (int index = 0; index < copies; ++index) {
        core::InputDescriptor descriptor = base;
        descriptor.id = impl_->inputService->uniqueId(prefix.toStdString());
        descriptor.name = uniqueName(baseName).toStdString();
        lastId = descriptor.id;

        impl_->inputService->add(descriptor);
        if (descriptor.hasAudio) {
            impl_->audio->addChannel(descriptor.id);
        }

        if (impl_->settings.autoAddToScene) {
            auto* scene = impl_->inputService->find(impl_->selectedSceneId);
            if (scene) {
                auto copy = *scene;
                copy.items.push_back({descriptor.id, 0.0F, 0.0F, 1.0F, 1.0F, 1.0F, true});
                impl_->inputService->update(copy);
            }
        }
        triggerEvent(QStringLiteral("input.added"), descriptor.id);
        if (descriptor.kind == core::InputKind::Replay) {
            triggerEvent(QStringLiteral("replay.started"), descriptor.id);
        }
    }

    if (!lastId.empty()) {
        impl_->inputsPanel->selectInput(lastId);
        if (impl_->settings.autoPreviewOnAdd) {
            previewInput(lastId);
        }
    }
    refreshPanels();
    persistProject();
}

void MainWindow::onInputActivated(const QString& id)
{
    previewInput(id.toStdString());
}

void MainWindow::onInputPreview(const QString& id)
{
    previewInput(id.toStdString());
}

void MainWindow::onInputCut(const QString& id)
{
    cutTo(id.toStdString());
}

void MainWindow::onInputAddToScene(const QString& id)
{
    auto* scene = impl_->inputService->find(impl_->selectedSceneId);
    const auto* input = impl_->inputService->find(id.toStdString());
    if (!scene || !input || input->isScene()) {
        return;
    }
    auto copy = *scene;
    for (const auto& item : copy.items) {
        if (item.inputId == input->id) {
            return;
        }
    }
    copy.items.push_back({input->id, 0.0F, 0.0F, 1.0F, 1.0F, 1.0F, true});
    impl_->inputService->update(copy);
    refreshPanels();
    persistProject();
}

void MainWindow::onInputRemove(const QString& id)
{
    const std::string inputId = id.toStdString();
    const auto& state = impl_->switcher->state();
    if (inputId == state.programInputId || inputId == state.previewInputId) {
        QMessageBox::information(this, tr("Remove Input"),
            tr("An input that is on program or preview cannot be removed. "
               "Switch it away first."));
        return;
    }

    for (const auto& input : impl_->inputService->inputs()) {
        if (!input.isScene()) {
            continue;
        }
        auto copy = input;
        const auto before = copy.items.size();
        copy.items.erase(std::remove_if(copy.items.begin(), copy.items.end(),
                             [&](const auto& item) { return item.inputId == inputId; }),
            copy.items.end());
        if (copy.items.size() != before) {
            impl_->inputService->update(copy);
        }
    }

    bool overlayChanged = false;
    for (auto& overlay : impl_->project.overlays) {
        if (overlay.inputId == inputId) {
            overlay.inputId.clear();
            overlay.enabled = false;
            overlayChanged = true;
        }
    }
    if (overlayChanged) {
        refreshOverlayButtons();
    }

    impl_->inputService->remove(inputId);
    refreshPanels();
    persistProject();
}

void MainWindow::onInputProperties(const QString& id)
{
    const auto* input = impl_->inputService->find(id.toStdString());
    if (!input) {
        return;
    }

    if (input->isScene()) {
        bool accepted = false;
        const QString name = QInputDialog::getText(this, tr("Rename Scene"),
            tr("Scene name"), QLineEdit::Normal, QString::fromStdString(input->name),
            &accepted);
        if (accepted && !name.trimmed().isEmpty()) {
            impl_->inputService->rename(input->id, name.trimmed().toStdString());
            refreshPanels();
            persistProject();
        }
        return;
    }

    AddInputDialog dialog(this);
    dialog.loadFrom(*input);
    dialog.lockKind(true);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    core::InputDescriptor updated = dialog.descriptor();
    updated.id = input->id;
    updated.items = input->items;
    if (updated.name.empty()) {
        updated.name = input->name;
    }
    impl_->inputService->update(updated);
    refreshPanels();
    persistProject();
}

void MainWindow::previewInput(const std::string& id)
{
    if (id.empty()) {
        return;
    }
    if (id == impl_->switcher->state().programInputId
        || id == impl_->switcher->state().previewInputId) {
        return;
    }
    if (impl_->switcher->setPreview(id)) {
        refreshPanels();
    }
}

void MainWindow::cutTo(const std::string& id)
{
    if (id.empty() || id == impl_->switcher->state().programInputId) {
        return;
    }
    impl_->switcher->setPreview(id);
    impl_->switcher->cut();
    resetTransition();
    refreshPanels();
    persistProject();
}

void MainWindow::onRecordToggled(bool start)
{
    if (start) {
        const QString directory = outputDirectory();
        QDir().mkpath(directory);
        const QString container = QString::fromStdString(
            impl_->project.outputs.recordingContainer);
        const QString extension = container == "mkv" ? QStringLiteral("mkv")
                                                     : QStringLiteral("mp4");
        const QString file = QDir(directory).filePath(QString("Mixvera_%1.%2")
                .arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss"), extension));
        RecordingOptions options;
        options.bitrateKbps = impl_->project.outputs.recordingBitrateKbps;
        options.fragmented = impl_->project.outputs.recordingFragmented;
        options.container = container;
        if (impl_->settings.recordAudio && impl_->audioEngine) {
            impl_->recordingAudioPort = impl_->audioEngine->openBusFeed(
                impl_->project.recordingBus);
            options.audioPort = impl_->recordingAudioPort;
            options.audioBitrateKbps = impl_->project.outputs.audioBitrateKbps;
        }
        QString error;
        if (!impl_->recorder->startRecording(file,
                QSize(impl_->project.canvasWidth, impl_->project.canvasHeight),
                impl_->project.fps, options, &error)) {
            QMessageBox::warning(this, tr("Record"), error);
            QSignalBlocker blocker(impl_->recordButton);
            impl_->recordButton->setChecked(false);
            return;
        }
        impl_->recordingFile = file;
        impl_->recordClock.restart();
    } else {
        // Ending the audio feed first lets ffmpeg finalise the container
        // instead of being killed mid-write.
        if (impl_->audioEngine && impl_->recordingAudioPort != 0) {
            impl_->audioEngine->closeProgramFeed(impl_->recordingAudioPort);
            impl_->recordingAudioPort = 0;
        }
        impl_->recorder->stopRecording();
        impl_->recordingFile.clear();
    }
    refreshStatus();
    triggerEvent(start ? QStringLiteral("recording.started")
                       : QStringLiteral("recording.stopped"));
}

void MainWindow::onStreamToggled(bool start)
{
    if (start) {
        std::vector<core::ProjectStreamTarget> enabled;
        for (const auto& target : impl_->project.outputs.streamTargets) {
            if (target.enabled) {
                enabled.push_back(target);
            }
        }
        if (enabled.empty()) {
            QMessageBox::information(this, tr("Stream"),
                tr("Add at least one stream target in Settings before streaming."));
            QSignalBlocker blocker(impl_->streamButton);
            impl_->streamButton->setChecked(false);
            onSettings();
            return;
        }
        impl_->recorder->setStreamTargets(enabled);

        // One loopback feed per distinct bus. Targets that share a bus share a
        // feed, so the mix is rendered once no matter how many destinations use
        // it.
        const bool audio = impl_->settings.recordAudio && impl_->audioEngine;
        std::map<core::AudioBus, quint16> feeds;
        const Recorder::AudioFeedResolver resolve = [&](core::AudioBus bus) -> quint16 {
            if (!audio) {
                return 0;
            }
            const auto found = feeds.find(bus);
            if (found != feeds.end()) {
                return found->second;
            }
            const quint16 port = impl_->audioEngine->openBusFeed(bus);
            feeds.emplace(bus, port);
            if (port != 0) {
                impl_->streamingAudioPorts.push_back(port);
            }
            return port;
        };

        QString error;
        if (!impl_->recorder->startStreaming(
                QSize(impl_->project.canvasWidth, impl_->project.canvasHeight),
                impl_->project.fps, resolve, &error)) {
            for (const quint16 port : impl_->streamingAudioPorts) {
                impl_->audioEngine->closeProgramFeed(port);
            }
            impl_->streamingAudioPorts.clear();
            QMessageBox::warning(this, tr("Stream"), error);
            QSignalBlocker blocker(impl_->streamButton);
            impl_->streamButton->setChecked(false);
            return;
        }
    } else {
        // Ending the audio feeds first lets ffmpeg finalise the container
        // instead of being killed mid-write.
        if (impl_->audioEngine) {
            for (const quint16 port : impl_->streamingAudioPorts) {
                impl_->audioEngine->closeProgramFeed(port);
            }
        }
        impl_->streamingAudioPorts.clear();
        impl_->recorder->stopStreaming();
    }
    refreshStatus();
    triggerEvent(start ? QStringLiteral("streaming.started")
                       : QStringLiteral("streaming.stopped"));
}

void MainWindow::onPlaylist()
{
    if (impl_->playlistRunning) {
        stopPlaylist();
    }
    PlaylistDialog dialog(impl_->inputService->inputs(), impl_->project.playlist, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    impl_->project.playlist = dialog.playlist();
    if (dialog.startRequested()) {
        startPlaylist();
    }
    persistProject();
    refreshStatus();
}

void MainWindow::startPlaylist()
{
    if (impl_->project.playlist.items.empty()) {
        QMessageBox::information(this, tr("PlayList"),
            tr("Add at least one input to the playlist first."));
        return;
    }
    impl_->playlistRunning = true;
    impl_->playlistIndex = -1;
    playlistActivate(0, true);
    refreshStatus();
}

void MainWindow::stopPlaylist()
{
    impl_->playlistRunning = false;
    impl_->playlistIndex = -1;
    refreshStatus();
}

void MainWindow::playlistNext()
{
    if (!impl_->playlistRunning) {
        return;
    }
    const int count = static_cast<int>(impl_->project.playlist.items.size());
    if (count == 0) {
        stopPlaylist();
        return;
    }
    int next = impl_->playlistIndex + 1;
    if (next >= count) {
        if (!impl_->project.playlist.loop) {
            stopPlaylist();
            return;
        }
        next = 0;
    }
    playlistActivate(next, false);
}

void MainWindow::playlistPrevious()
{
    if (!impl_->playlistRunning) {
        return;
    }
    const int count = static_cast<int>(impl_->project.playlist.items.size());
    if (count == 0) {
        stopPlaylist();
        return;
    }
    int previous = impl_->playlistIndex - 1;
    if (previous < 0) {
        previous = impl_->project.playlist.loop ? count - 1 : 0;
    }
    playlistActivate(previous, false);
}

void MainWindow::playlistActivate(int index, bool first)
{
    if (index < 0 || index >= static_cast<int>(impl_->project.playlist.items.size())) {
        return;
    }
    const core::PlaylistItem item = impl_->project.playlist.items[index];
    impl_->playlistIndex = index;
    impl_->playlistClock.restart();

    if (impl_->project.playlist.clearOverlays) {
        for (auto& overlay : impl_->project.overlays) {
            overlay.enabled = false;
        }
        refreshOverlayButtons();
    }

    impl_->transition->setKind(item.transition);
    impl_->transition->setDuration(item.transitionDurationMs);
    impl_->transitionBar->setKind(item.transition);
    impl_->transitionBar->setDurationMs(item.transitionDurationMs);
    impl_->project.transitionKind = item.transition;
    impl_->project.transitionDurationMs = item.transitionDurationMs;

    if (first || item.transition == core::TransitionKind::Cut) {
        cutTo(item.inputId);
    } else {
        previewInput(item.inputId);
        onAuto();
    }
    statusBar()->showMessage(tr("PlayList %1/%2 · %3")
            .arg(index + 1)
            .arg(impl_->project.playlist.items.size())
            .arg(nameOf(item.inputId)),
        3000);
    refreshStatus();
}

void MainWindow::toggleExternalOutput()
{
    if (impl_->outputWindow && impl_->outputWindow->isVisible()) {
        closeExternalOutput();
    } else {
        openExternalOutput();
    }
}

void MainWindow::openExternalOutput()
{
    if (impl_->outputWindow) {
        impl_->outputWindow->showFullScreen();
        impl_->outputWindow->raise();
        return;
    }

    auto* window = new ProgramOutputWindow(this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    impl_->outputWindow = window;
    window->setHideCursor(impl_->project.outputs.externalHideCursor);
    window->setAlwaysOnTop(impl_->project.outputs.externalAlwaysOnTop);
    window->setDrawingEnabled(impl_->telestratorActive);
    connect(window, &ProgramOutputWindow::strokeStarted, this, &MainWindow::onStrokeStarted);
    connect(window, &ProgramOutputWindow::strokeMoved, this, &MainWindow::onStrokeMoved);
    connect(window, &ProgramOutputWindow::strokeEnded, this, &MainWindow::onStrokeEnded);

    const auto screens = QGuiApplication::screens();
    QScreen* target = nullptr;
    const int requested = impl_->project.outputs.externalScreen;
    if (requested >= 0 && requested < screens.size()) {
        target = screens[requested];
    } else if (screens.size() > 1) {
        target = screens[1];
    } else {
        target = QGuiApplication::primaryScreen();
    }
    if (target) {
        window->setScreen(target);
    }
    window->showFullScreen();
    window->raise();
    window->activateWindow();

    connect(window, &QObject::destroyed, this, [this] {
        impl_->outputWindow = nullptr;
        if (impl_->externalButton) {
            QSignalBlocker blocker(impl_->externalButton);
            impl_->externalButton->setChecked(false);
        }
        if (impl_->externalAction) {
            QSignalBlocker blocker(impl_->externalAction);
            impl_->externalAction->setChecked(false);
        }
    });
    if (impl_->externalButton) {
        QSignalBlocker blocker(impl_->externalButton);
        impl_->externalButton->setChecked(true);
    }
    if (impl_->externalAction) {
        QSignalBlocker blocker(impl_->externalAction);
        impl_->externalAction->setChecked(true);
    }
}

void MainWindow::closeExternalOutput()
{
    if (impl_->outputWindow) {
        impl_->outputWindow->close();
    }
    if (impl_->externalButton) {
        QSignalBlocker blocker(impl_->externalButton);
        impl_->externalButton->setChecked(false);
    }
    if (impl_->externalAction) {
        QSignalBlocker blocker(impl_->externalAction);
        impl_->externalAction->setChecked(false);
    }
}

void MainWindow::refreshMultiview(const QImage& program, const QImage& preview)
{
    if (!impl_->multiviewWindow || !impl_->multiviewWindow->isVisible()) {
        return;
    }
    QVector<MultiviewTile> tiles;
    tiles.append({tr("Program"), program, true, false});
    tiles.append({tr("Preview"), preview, false, true});
    const auto all = impl_->inputService->inputs();
    const auto& state = impl_->switcher->state();
    for (const auto& input : all) {
        if (tiles.size() >= 10) {
            break;
        }
        if (input.id == state.programInputId || input.id == state.previewInputId) {
            continue;
        }
        QImage image;
        const auto it = impl_->thumbnails.find(input.id);
        if (it != impl_->thumbnails.end()) {
            image = it->second;
        }
        tiles.append({QString::fromStdString(input.name), image});
    }
    impl_->multiviewWindow->setTiles(tiles);
}

void MainWindow::onSettings()
{
    QSettings settings;
    const QString storedLanguage = settings.value("ui/language").toString();
    const theme::ThemeId originalTheme = theme::currentTheme();

    SettingsDialog dialog(this);
    dialog.setValues(impl_->project.canvasWidth, impl_->project.canvasHeight,
        impl_->project.fps, QString::fromStdString(impl_->project.outputs.recordingDirectory),
        QString::fromStdString(impl_->project.outputs.streamUrl),
        QString::fromStdString(impl_->project.outputs.streamKey),
        impl_->project.outputs.recordingBitrateKbps,
        QString::fromStdString(impl_->project.outputs.recordingContainer),
        impl_->project.outputs.recordingFragmented);
    dialog.setExternalOutput(impl_->project.outputs.externalScreen,
        impl_->project.outputs.externalAlwaysOnTop,
        impl_->project.outputs.externalHideCursor);
    dialog.setShortcuts(impl_->shortcuts);
    dialog.setLanguage(storedLanguage);
    dialog.setTheme(originalTheme);
    dialog.setAppSettings(impl_->settings);
    dialog.setRecordingBus(impl_->project.recordingBus);
    dialog.setStreamTargets(impl_->project.outputs.streamTargets);
    dialog.setServices(impl_->ptz.get(), impl_->dataSources.get());
    dialog.setPtzCamera(impl_->project.ptz);
    dialog.setDataSources(impl_->project.dataSources);
    connect(&dialog, &SettingsDialog::themePreviewRequested, this,
        [this](theme::ThemeId id) { applyTheme(id); });
    connect(&dialog, &SettingsDialog::tallyTestRequested, this,
        [this](const QString& message) {
            if (impl_->tally->enabled()) {
                impl_->tally->sendMessage(message);
            }
        });
    connect(&dialog, &SettingsDialog::scriptRunRequested, this,
        [this](const QString& script) {
            QString error;
            if (!impl_->script->run(script, &error)) {
                QMessageBox::warning(this, tr("Script Error"), error);
            } else {
                const QStringList log = impl_->script->log();
                QMessageBox::information(this, tr("Script"),
                    log.isEmpty() ? tr("Script completed.") : log.join('\n'));
            }
        });
    connect(&dialog, &SettingsDialog::alertTestRequested, this,
        [this](const QString& text, int duration, int layer, const QColor& colour) {
            showAlert(text, duration, layer, colour);
        });

    if (dialog.exec() != QDialog::Accepted) {
        applyTheme(originalTheme);
        return;
    }

    const theme::ThemeId chosenTheme = dialog.theme();
    settings.setValue("ui/theme", theme::themeKey(chosenTheme));
    settings.setValue("ui/restoreSession", dialog.restoreSession());
    applyTheme(chosenTheme);
    applyShortcutBindings(dialog.shortcuts());

    impl_->settings = dialog.appSettings();
    impl_->settings.save();
    applyAppSettings();

    const QString newLanguage = dialog.language();
    if (newLanguage != storedLanguage) {
        if (newLanguage.isEmpty()) {
            settings.remove("ui/language");
        } else {
            settings.setValue("ui/language", newLanguage);
        }
        QMessageBox::information(this, tr("Interface Language"),
            tr("The interface language will change the next time Mixvera starts."));
    }

    setCanvasSize(dialog.canvasWidth(), dialog.canvasHeight(), false);
    impl_->project.fps = dialog.fps();
    impl_->project.outputs.recordingDirectory = dialog.recordingDirectory().toStdString();
    impl_->project.outputs.recordingBitrateKbps = dialog.recordingBitrateKbps();
    impl_->project.outputs.recordingContainer = dialog.recordingContainer().toStdString();
    impl_->project.outputs.recordingFragmented = dialog.recordingFragmented();
    impl_->project.recordingBus = dialog.recordingBus();
    impl_->project.outputs.externalScreen = dialog.externalScreen();
    impl_->project.outputs.externalAlwaysOnTop = dialog.externalAlwaysOnTop();
    impl_->project.outputs.externalHideCursor = dialog.externalHideCursor();
    impl_->project.outputs.streamUrl = dialog.streamUrl().toStdString();
    impl_->project.outputs.streamKey = dialog.streamKey().toStdString();
    impl_->project.outputs.streamTargets = dialog.streamTargets();
    impl_->project.ptz = dialog.ptzCamera();
    impl_->project.dataSources = dialog.dataSources();
    if (impl_->ptz) {
        impl_->ptz->setCamera(impl_->project.ptz);
    }
    if (impl_->dataSources) {
        impl_->dataSources->setSources(impl_->project.dataSources);
    }

    if (impl_->outputWindow) {
        impl_->outputWindow->setHideCursor(impl_->project.outputs.externalHideCursor);
        impl_->outputWindow->setAlwaysOnTop(impl_->project.outputs.externalAlwaysOnTop);
        const auto screens = QGuiApplication::screens();
        const int requested = impl_->project.outputs.externalScreen;
        if (requested >= 0 && requested < screens.size()) {
            impl_->outputWindow->setScreen(screens[requested]);
        } else if (screens.size() > 1) {
            impl_->outputWindow->setScreen(screens[1]);
        } else if (auto* primary = QGuiApplication::primaryScreen()) {
            impl_->outputWindow->setScreen(primary);
        }
    }

    impl_->compositor->setFrameRate(impl_->project.fps);
    if (impl_->tickTimer) {
        impl_->tickTimer->setInterval(1000 / std::max(1, impl_->project.fps));
    }

    refreshStatus();
    persistProject();
}

void MainWindow::applyAppSettings()
{
    if (impl_->tickTimer) {
        impl_->tickTimer->setInterval(1000 / std::max(1, impl_->project.fps));
    }
    impl_->previewCounter = 0;

    if (impl_->meter) {
        if (impl_->meter->start(impl_->settings.audioInputDevice)) {
            impl_->mixer->setAudioDeviceStatus(
                tr("LIVE · %1").arg(impl_->meter->deviceName()), true);
        } else {
            impl_->mixer->setAudioDeviceStatus(tr("NO AUDIO INPUT"), false);
        }
    }

    if (impl_->audioEngine) {
        impl_->audioEngine->setMasterGain(impl_->settings.masterGainDb);
        impl_->audioEngine->setMasterMuted(impl_->settings.masterMuted);
        impl_->audioEngine->setBusStates(impl_->audio->buses());
        impl_->audioEngine->setChannels(impl_->audio->channels());
        impl_->mixer->setBusStates(impl_->audio->buses());
        QString error;
        if (!impl_->audioEngine->start(&error)) {
            statusBar()->showMessage(tr("Audio engine: %1").arg(error), 8000);
        }
        if (!impl_->audioEngine->setMonitorDevice(impl_->settings.audioOutputDevice,
                impl_->settings.audioMonitor, &error)) {
            statusBar()->showMessage(tr("Audio monitor: %1").arg(error), 6000);
        }
    }

    if (impl_->tally) {
        impl_->tally->configure(impl_->settings.tallyEnabled, impl_->settings.tallyProtocol,
            impl_->settings.tallyHost, impl_->settings.tallyPort,
            impl_->settings.tallySerialPort, impl_->settings.tallyBaud);
    }

    if (impl_->webController) {
        impl_->webController->stop();
        if (impl_->settings.webControllerEnabled) {
            QString error;
            if (!impl_->webController->start(impl_->settings.webControllerAllowLan,
                    impl_->settings.webControllerPort, impl_->settings.webControllerToken,
                    &error)) {
                statusBar()->showMessage(tr("Web controller: %1").arg(error), 8000);
            }
        }
    }

    if (impl_->script) {
        impl_->script->setHandler([this](const QString& action, const QString& input,
                                      const QString& text, int number) {
            return performCommand(action, input, text, number);
        });
    }

    // Stream and DVD inputs read the decoder choice when ffmpeg starts, so a
    // changed setting restarts only those providers instead of the whole show.
    if (impl_->appliedDecoder != impl_->settings.decoderHwAccel) {
        impl_->appliedDecoder = impl_->settings.decoderHwAccel;
        for (const auto& input : impl_->inputService->inputs()) {
            if (input.kind == core::InputKind::Stream || input.kind == core::InputKind::Dvd) {
                impl_->compositor->restart(input.id);
            }
        }
    }

    refreshStatus();
}

std::string MainWindow::resolveInput(const QString& nameOrId) const
{
    const QString wanted = nameOrId.trimmed();
    if (wanted.isEmpty()) {
        return {};
    }
    const auto inputs = impl_->inputService->inputs();
    for (const auto& input : inputs) {
        if (QString::fromStdString(input.id) == wanted) {
            return input.id;
        }
    }
    for (const auto& input : inputs) {
        if (QString::fromStdString(input.name).compare(wanted, Qt::CaseInsensitive) == 0) {
            return input.id;
        }
    }
    for (const auto& input : inputs) {
        if (QString::fromStdString(input.name).contains(wanted, Qt::CaseInsensitive)) {
            return input.id;
        }
    }
    return {};
}

bool MainWindow::performCommand(const QString& action, const QString& input, const QString& text,
    int number)
{
    const std::string id = resolveInput(input);
    if (action == QLatin1String("cut")) {
        const std::string target = id.empty() ? impl_->switcher->state().previewInputId : id;
        if (target.empty()) {
            return false;
        }
        cutTo(target);
        return true;
    }
    if (action == QLatin1String("auto")) {
        if (!id.empty()) {
            previewInput(id);
        }
        if (impl_->switcher->state().previewInputId.empty()) {
            return false;
        }
        onAuto();
        return true;
    }
    if (action == QLatin1String("preview")) {
        if (id.empty()) {
            return false;
        }
        previewInput(id);
        return true;
    }
    if (action == QLatin1String("snapshot")) {
        onSnapshot();
        return true;
    }
    if (action == QLatin1String("transition")) {
        const QString name = text.isEmpty() ? input : text;
        const core::TransitionKind kind = core::transitionKindFromKey(name.toStdString());
        impl_->transition->setKind(kind);
        impl_->transitionBar->setKind(kind);
        impl_->project.transitionKind = kind;
        persistProject();
        return true;
    }
    if (action == QLatin1String("record") || action == QLatin1String("startRecording")
        || action == QLatin1String("stopRecording")) {
        const bool start = action != QLatin1String("stopRecording")
            && (action != QLatin1String("record") || (text != "0" && text != "false"));
        if (impl_->recorder->recording() != start) {
            QSignalBlocker blocker(impl_->recordButton);
            impl_->recordButton->setChecked(start);
            onRecordToggled(start);
        }
        return true;
    }
    if (action == QLatin1String("stream") || action == QLatin1String("startStreaming")
        || action == QLatin1String("stopStreaming")) {
        const bool start = action != QLatin1String("stopStreaming")
            && (action != QLatin1String("stream") || (text != "0" && text != "false"));
        if (impl_->recorder->streaming() != start) {
            QSignalBlocker blocker(impl_->streamButton);
            impl_->streamButton->setChecked(start);
            onStreamToggled(start);
        }
        return true;
    }
    if (action == QLatin1String("overlayOn") || action == QLatin1String("overlayOff")) {
        if (id.empty()) {
            return false;
        }
        setOverlay(std::clamp(number, 1, 4), id, action == QLatin1String("overlayOn"));
        return true;
    }
    if (action == QLatin1String("alert") || action == QLatin1String("showAlert")) {
        showAlert(text.isEmpty() ? impl_->settings.alertText : text,
            impl_->settings.alertDurationMs, impl_->settings.alertLayer,
            QColor(impl_->settings.alertColor));
        return true;
    }
    if (action == QLatin1String("replay")) {
        if (id.empty()) {
            return false;
        }
        impl_->compositor->restart(id);
        cutTo(id);
        triggerEvent(QStringLiteral("replay.started"), id);
        return true;
    }
    if (action == QLatin1String("setTitle")) {
        auto* inputPtr = impl_->inputService->find(id);
        if (!inputPtr || inputPtr->kind != core::InputKind::Title) {
            return false;
        }
        auto copy = *inputPtr;
        copy.params["text"] = text.toStdString();
        impl_->inputService->update(copy);
        refreshPanels();
        schedulePersist();
        return true;
    }
    return false;
}

void MainWindow::showAlert(const QString& text, int durationMs, int layer, const QColor& colour)
{
    impl_->alert.show(text, durationMs, colour, layer);
    statusBar()->showMessage(tr("Alert: %1").arg(text), std::max(2000, durationMs));
}

void MainWindow::triggerEvent(const QString& event, const std::string& inputId)
{
    if (impl_->activatorRunning) {
        return;
    }
    impl_->activatorRunning = true;
    const QVector<ActivatorRule> rules = impl_->settings.activators;
    for (const ActivatorRule& rule : rules) {
        if (!rule.enabled || rule.event != event) {
            continue;
        }
        if (!rule.triggerInput.trimmed().isEmpty()
            && resolveInput(rule.triggerInput) != inputId) {
            continue;
        }
        const QString target = rule.targetInput.trimmed().isEmpty()
            ? QString::fromStdString(inputId)
            : rule.targetInput;
        if (rule.action == QLatin1String("snapshot")) {
            performCommand(QStringLiteral("snapshot"), {}, {}, 0);
        } else if (rule.action == QLatin1String("cut")) {
            performCommand(QStringLiteral("cut"), target, {}, 0);
        } else if (rule.action == QLatin1String("auto")) {
            performCommand(QStringLiteral("auto"), target, {}, 0);
        } else if (rule.action == QLatin1String("overlayOn")
            || rule.action == QLatin1String("overlayOff")) {
            performCommand(rule.action, target, {}, rule.layer);
        } else if (rule.action == QLatin1String("startRecording")
            || rule.action == QLatin1String("stopRecording")
            || rule.action == QLatin1String("startStreaming")
            || rule.action == QLatin1String("stopStreaming")) {
            performCommand(rule.action, {}, {}, 0);
        } else if (rule.action == QLatin1String("replay")) {
            performCommand(QStringLiteral("replay"), target, {}, 0);
        } else if (rule.action == QLatin1String("showAlert")) {
            showAlert(impl_->settings.alertText.isEmpty() ? tr("Mixvera alert")
                                                          : impl_->settings.alertText,
                impl_->settings.alertDurationMs, impl_->settings.alertLayer,
                QColor(impl_->settings.alertColor));
        }
    }
    impl_->activatorRunning = false;
}

QJsonObject MainWindow::webStatus() const
{
    const auto& state = impl_->switcher->state();
    QJsonArray inputs;
    const bool multicorderActive = !impl_->multiCorders.empty();
    for (const auto& input : impl_->inputService->inputs()) {
        inputs.append(QString::fromStdString(input.name));
    }
    QJsonObject status;
    status.insert("program", nameOf(state.programInputId));
    status.insert("preview", nameOf(state.previewInputId));
    status.insert("inputs", inputs);
    status.insert("recording", impl_->recorder->recording());
    status.insert("streaming", impl_->recorder->streaming());
    status.insert("multicorder", multicorderActive);
    status.insert("alert", impl_->alert.active());
    status.insert("clock", QDateTime::currentDateTime().toString("HH:mm:ss"));
    return status;
}

void MainWindow::openMultiCorder()
{
    if (!impl_->multiCorderDialog) {
        impl_->multiCorderDialog = new MultiCorderDialog(this);
        impl_->multiCorderDialog->setAttribute(Qt::WA_DeleteOnClose, false);
        connect(impl_->multiCorderDialog, &MultiCorderDialog::startRequested, this,
            &MainWindow::startMultiCorder);
        connect(impl_->multiCorderDialog, &MultiCorderDialog::stopRequested, this,
            &MainWindow::stopMultiCorder);
    }
    impl_->multiCorderDialog->setInputs(impl_->inputService->inputs());
    impl_->multiCorderDialog->setFolder(
        QDir(outputDirectory()).filePath(QStringLiteral("MultiCorder")));
    updateMultiCorderStatus();
    impl_->multiCorderDialog->show();
    impl_->multiCorderDialog->raise();
    impl_->multiCorderDialog->activateWindow();
}

void MainWindow::startMultiCorder(const QStringList& ids, const QString& folder)
{
    stopMultiCorder();
    QDir().mkpath(folder);
    const QSize size(impl_->project.canvasWidth, impl_->project.canvasHeight);
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss");
    RecordingOptions options;
    options.bitrateKbps = impl_->project.outputs.recordingBitrateKbps;
    options.fragmented = impl_->project.outputs.recordingFragmented;
    options.container = QString::fromStdString(impl_->project.outputs.recordingContainer);
    QStringList errors;
    for (const QString& id : ids) {
        const auto* input = impl_->inputService->find(id.toStdString());
        if (!input) {
            continue;
        }
        QString safeName = QString::fromStdString(input->name);
        safeName.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]+")), "_");
        const QString path = QDir(folder).filePath(
            QStringLiteral("%1_%2_%3.%4")
                .arg(safeName, stamp, QString::fromStdString(input->id),
                    options.container == "mkv" ? QStringLiteral("mkv") : QStringLiteral("mp4")));
        auto recorder = std::make_unique<Recorder>(this);
        QString error;
        if (!recorder->startRecording(path, size, impl_->project.fps, options, &error)) {
            errors.append(error);
            continue;
        }
        impl_->multiCorders[input->id] = std::move(recorder);
    }
    impl_->multiCorderFolder = folder;
    updateMultiCorderStatus();
    if (!errors.isEmpty()) {
        QMessageBox::warning(this, tr("MultiCorder"), errors.join('\n'));
    }
    if (impl_->multiCorders.empty()) {
        statusBar()->showMessage(tr("MultiCorder did not start"), 5000);
    } else {
        statusBar()->showMessage(tr("MultiCorder: %1 input(s) recording to %2")
                .arg(impl_->multiCorders.size())
                .arg(folder),
            8000);
    }
}

void MainWindow::stopMultiCorder()
{
    for (auto& [id, recorder] : impl_->multiCorders) {
        Q_UNUSED(id);
        if (recorder) {
            recorder->stopRecording();
        }
    }
    impl_->multiCorders.clear();
    updateMultiCorderStatus();
}

void MainWindow::updateMultiCorderStatus()
{
    const int count = static_cast<int>(impl_->multiCorders.size());
    if (impl_->multiCorderButton) {
        impl_->multiCorderButton->setText(count > 0 ? tr("MultiCorder ●") : tr("MultiCorder"));
    }
    if (impl_->multiCorderDialog) {
        impl_->multiCorderDialog->setRunning(count > 0,
            count > 0 ? tr("Recording %1 input(s) to %2").arg(count).arg(impl_->multiCorderFolder)
                      : tr("Idle"));
    }
}

QString MainWindow::outputDirectory() const
{
    QString directory = QString::fromStdString(
        impl_->project.outputs.recordingDirectory);
    if (directory.isEmpty()) {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation))
            .filePath("Mixvera");
    }
    if (QDir::isRelativePath(directory)) {
        return QDir(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation))
            .filePath(directory);
    }
    return directory;
}

QString MainWindow::nameOf(const std::string& id) const
{
    const auto* input = impl_->inputService->find(id);
    return input ? QString::fromStdString(input->name) : QString::fromStdString(id);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (!maybeSavePreset()) {
        event->ignore();
        return;
    }
    writeSession();
    impl_->tickTimer->stop();
    impl_->secondTimer->stop();
    impl_->recorder->stopRecording();
    impl_->recorder->stopStreaming();
    stopMultiCorder();
    if (impl_->audioEngine) {
        impl_->audioEngine->stop();
    }
    if (impl_->webController) {
        impl_->webController->stop();
    }
    if (impl_->tally) {
        impl_->tally->configure(false, QString(), QString(), 0, QString(), 9600);
    }
    impl_->meter->stop();
    if (impl_->outputWindow) {
        impl_->outputWindow->close();
    }
    if (impl_->multiviewWindow) {
        impl_->multiviewWindow->close();
    }
    QMainWindow::closeEvent(event);
}

} // namespace mixvera::ui