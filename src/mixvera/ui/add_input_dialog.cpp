#include "mixvera/ui/add_input_dialog.hpp"

#include "mixvera/ui/app_settings.hpp"
#include "mixvera/ui/media/chroma_key.hpp"
#include "mixvera/ui/media/chroma_region.hpp"
#include "mixvera/ui/media/ndi_runtime.hpp"
#include "mixvera/ui/media/title_package.hpp"
#include "mixvera/ui/platform/win_capture.hpp"
#include "mixvera/ui/title_element_dialog.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QColorDialog>
#include <QCameraDevice>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaDevices>
#include <QPainter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QTabWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <array>

namespace mixvera::ui {

namespace {

QIcon categoryIcon(const QColor& colour, const QString& glyph)
{
    QPixmap pixmap(18, 18);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(colour);
    painter.drawRoundedRect(QRectF(0.5, 0.5, 17.0, 17.0), 3.0, 3.0);
    painter.setPen(Qt::white);
    QFont font;
    font.setPixelSize(10);
    font.setBold(true);
    painter.setFont(font);
    painter.drawText(pixmap.rect(), Qt::AlignCenter, glyph);
    return QIcon(pixmap);
}

QStringList recentMediaFiles()
{
    QSettings settings;
    return settings.value("inputs/recentFiles").toStringList();
}

} // namespace

AddInputDialog::AddInputDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Add Input"));
    setMinimumWidth(780);
    buildUi();
    const AppSettings settings = AppSettings::load();
    alpha_->setChecked(settings.defaultAlpha);
    interlaced_->setChecked(settings.defaultInterlaced);
}

void AddInputDialog::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(14, 12, 14, 12);
    root->setSpacing(10);

    auto* body = new QHBoxLayout;
    body->setSpacing(12);

    categoryList_ = new QListWidget(this);
    categoryList_->setObjectName("inputCategoryList");
    categoryList_->setFixedWidth(184);
    categoryList_->setFocusPolicy(Qt::NoFocus);
    categoryList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    body->addWidget(categoryList_);

    auto* right = new QVBoxLayout;
    right->setSpacing(8);
    hint_ = new QLabel(tr("Choose an input type, then pick a source."), this);
    hint_->setObjectName("inputPageHint");
    hint_->setWordWrap(true);
    right->addWidget(hint_);

    pages_ = new QStackedWidget(this);
    pages_->setObjectName("inputPages");

    auto* screenPage = new QWidget(pages_);
    auto* screenForm = new QFormLayout(screenPage);
    monitor_ = new QComboBox(screenPage);
    const auto screens = QGuiApplication::screens();
    for (int index = 0; index < screens.size(); ++index) {
        monitor_->addItem(tr("Display %1 · %2x%3")
                              .arg(index + 1)
                              .arg(screens[index]->geometry().width())
                              .arg(screens[index]->geometry().height()),
            index);
    }
    screenForm->addRow(tr("Display"), monitor_);
    pages_->addWidget(screenPage);

    auto* windowPage = new QWidget(pages_);
    auto* windowForm = new QFormLayout(windowPage);
    window_ = new QComboBox(windowPage);
    for (const auto& window : listCaptureWindows()) {
        window_->addItem(window.title, QVariant::fromValue<qulonglong>(window.handle));
    }
    if (window_->count() == 0) {
        window_->addItem(tr("No capturable window found"), QVariant::fromValue<qulonglong>(0));
    }
    windowForm->addRow(tr("Window"), window_);
    auto* refresh = new QPushButton(tr("Refresh List"), windowPage);
    windowForm->addRow(QString(), refresh);
    connect(refresh, &QPushButton::clicked, this, [this] {
        window_->clear();
        for (const auto& window : listCaptureWindows()) {
            window_->addItem(window.title, QVariant::fromValue<qulonglong>(window.handle));
        }
        if (window_->count() == 0) {
            window_->addItem(tr("No capturable window found"), QVariant::fromValue<qulonglong>(0));
        }
    });
    pages_->addWidget(windowPage);

    auto* cameraPage = new QWidget(pages_);
    auto* cameraForm = new QFormLayout(cameraPage);
    camera_ = new QComboBox(cameraPage);
    for (const auto& device : QMediaDevices::videoInputs()) {
        camera_->addItem(device.description(), QString::fromUtf8(device.id()));
    }
    if (camera_->count() == 0) {
        camera_->addItem(tr("No camera detected"), QString());
    }
    cameraForm->addRow(tr("Device"), camera_);
    pages_->addWidget(cameraPage);

    auto* filePage = new QWidget(pages_);
    auto* fileLayout = new QVBoxLayout(filePage);
    fileLayout->setContentsMargins(10, 10, 10, 10);
    fileLayout->setSpacing(7);
    auto* fileRow = new QHBoxLayout;
    file_ = new QLineEdit(filePage);
    file_->setObjectName("inputFile");
    file_->setPlaceholderText(tr("Select a video or image file"));
    browse_ = new QPushButton(tr("Browse…"), filePage);
    browse_->setObjectName("inputBrowse");
    fileRow->addWidget(file_, 1);
    fileRow->addWidget(browse_);
    fileLayout->addLayout(fileRow);
    fileLayout->addWidget(new QLabel(tr("Recent files"), filePage));
    recentList_ = new QListWidget(filePage);
    recentList_->setObjectName("inputRecentList");
    recentList_->setMaximumHeight(150);
    for (const QString& path : recentMediaFiles()) {
        auto* item = new QListWidgetItem(QFileInfo(path).fileName() + QStringLiteral("  —  ")
                + QDir::toNativeSeparators(path),
            recentList_);
        item->setData(Qt::UserRole, path);
        item->setToolTip(QDir::toNativeSeparators(path));
    }
    recentList_->setMaximumHeight(112);
    fileLayout->addWidget(recentList_);
    auto* fileOptions = new QHBoxLayout;
    alpha_ = new QCheckBox(tr("Video contains alpha channel"), filePage);
    alpha_->setObjectName("inputAlpha");
    interlaced_ = new QCheckBox(tr("Video is interlaced"), filePage);
    interlaced_->setObjectName("inputInterlaced");
    fileOptions->addWidget(alpha_);
    fileOptions->addWidget(interlaced_);
    fileOptions->addStretch();
    fileLayout->addLayout(fileOptions);
    fileLayout->addStretch();
    pages_->addWidget(filePage);

    auto* titlePage = new QWidget(pages_);
    auto* titleForm = new QFormLayout(titlePage);
    titleStyle_ = new QComboBox(titlePage);
    titleStyle_->setObjectName("titleStyle");
    titleStyle_->addItem(tr("Full Screen"), "full");
    titleStyle_->addItem(tr("Lower Third"), "lower");
    titleStyle_->addItem(tr("Countdown"), "countdown");
    titleStyle_->addItem(tr("Scoreboard"), "scoreboard");
    titleStyle_->addItem(tr("Subtitle"), "caption");
    titleStyle_->addItem(tr("Rolling Ticker"), "ticker");
    titleStyle_->addItem(tr("Title Package"), "package");
    titleForm->addRow(tr("Style"), titleStyle_);

    packageRow_ = new QWidget(titlePage);
    packageRow_->setObjectName("titlePackageRow");
    auto* packageLayout = new QVBoxLayout(packageRow_);
    packageLayout->setContentsMargins(0, 0, 0, 0);
    packageLayout->setSpacing(4);
    auto* packageLine = new QHBoxLayout;
    packageLine->setContentsMargins(0, 0, 0, 0);
    packagePath_ = new QLineEdit(packageRow_);
    packagePath_->setObjectName("titlePackagePath");
    packagePath_->setPlaceholderText(tr("Select a .gtzip or .xaml title package"));
    packageBrowse_ = new QPushButton(tr("Browse…"), packageRow_);
    editElements_ = new QPushButton(tr("Elements…"), packageRow_);
    editElements_->setObjectName("titleElementsButton");
    packageLine->addWidget(packagePath_, 1);
    packageLine->addWidget(packageBrowse_);
    packageLine->addWidget(editElements_);
    packageLayout->addLayout(packageLine);
    packageInfo_ = new QLabel(packageRow_);
    packageInfo_->setObjectName("packageInfo");
    packageInfo_->setWordWrap(true);
    packageLayout->addWidget(packageInfo_);
    titleForm->addRow(tr("Package"), packageRow_);
    titleForm_ = titleForm;
    packageRow_->setVisible(false);
    if (auto* label = titleForm_->labelForField(packageRow_)) {
        label->setVisible(false);
    }

    text_ = new QPlainTextEdit(titlePage);
    text_->setPlaceholderText(tr("Title text, one line per row"));
    text_->setFixedHeight(84);
    titleForm->addRow(tr("Text"), text_);
    subtitle_ = new QLineEdit(titlePage);
    subtitle_->setPlaceholderText(tr("Optional second line for lower thirds"));
    titleForm->addRow(tr("Subtitle"), subtitle_);
    captions_ = new QPlainTextEdit(titlePage);
    captions_->setPlaceholderText(tr("Subtitle lines for Next / Previous, one per line"));
    captions_->setFixedHeight(64);
    titleForm->addRow(tr("Subtitle Lines"), captions_);
    tickerSpeed_ = new QSpinBox(titlePage);
    tickerSpeed_->setRange(20, 800);
    tickerSpeed_->setValue(120);
    tickerSpeed_->setSuffix(" px/s");
    titleForm->addRow(tr("Ticker Speed"), tickerSpeed_);
    textSize_ = new QSpinBox(titlePage);
    textSize_->setRange(12, 200);
    textSize_->setValue(64);
    titleForm->addRow(tr("Size"), textSize_);
    align_ = new QComboBox(titlePage);
    align_->addItem(tr("Left"), "left");
    align_->addItem(tr("Center"), "center");
    align_->addItem(tr("Right"), "right");
    align_->setCurrentIndex(1);
    titleForm->addRow(tr("Align"), align_);
    colour_ = new QPushButton(tr("Choose Colour…"), titlePage);
    titleForm->addRow(tr("Accent Colour"), colour_);
    countdownSeconds_ = new QSpinBox(titlePage);
    countdownSeconds_->setRange(1, 86400);
    countdownSeconds_->setValue(300);
    countdownSeconds_->setSuffix(" s");
    titleForm->addRow(tr("Countdown Length"), countdownSeconds_);
    competition_ = new QLineEdit(titlePage);
    competition_->setPlaceholderText(tr("Competition or round"));
    titleForm->addRow(tr("Competition"), competition_);
    auto* homeRow = new QWidget(titlePage);
    auto* homeLayout = new QHBoxLayout(homeRow);
    homeLayout->setContentsMargins(0, 0, 0, 0);
    homeLayout->setSpacing(6);
    homeName_ = new QLineEdit(homeRow);
    homeName_->setPlaceholderText(tr("Home team"));
    homeScore_ = new QSpinBox(homeRow);
    homeScore_->setRange(0, 999);
    homeLayout->addWidget(homeName_, 1);
    homeLayout->addWidget(homeScore_);
    titleForm->addRow(tr("Home Team"), homeRow);
    auto* awayRow = new QWidget(titlePage);
    auto* awayLayout = new QHBoxLayout(awayRow);
    awayLayout->setContentsMargins(0, 0, 0, 0);
    awayLayout->setSpacing(6);
    awayName_ = new QLineEdit(awayRow);
    awayName_->setPlaceholderText(tr("Away team"));
    awayScore_ = new QSpinBox(awayRow);
    awayScore_->setRange(0, 999);
    awayLayout->addWidget(awayName_, 1);
    awayLayout->addWidget(awayScore_);
    titleForm->addRow(tr("Away Team"), awayRow);
    connect(titleStyle_, &QComboBox::currentIndexChanged, this,
        [this] { updateTitleStyleControls(); });
    connect(packagePath_, &QLineEdit::textChanged, this,
        [this] { updateTitleStyleControls(); });
    connect(packageBrowse_, &QPushButton::clicked, this, [this] {
        const QString start = packagePath_->text().isEmpty()
            ? QString()
            : QFileInfo(packagePath_->text()).absolutePath();
        const QString path = QFileDialog::getOpenFileName(this, tr("Select Title Package"),
            start, tr("GT title packages (*.gtzip *.xaml);;All files (*)"));
        if (!path.isEmpty()) {
            if (path != packagePath_->text()) {
                elementTexts_.clear();
                elementColours_.clear();
                elementImages_.clear();
            }
            packagePath_->setText(path);
            if (name_->text().isEmpty() || name_->text() == tr("Title")) {
                name_->setText(QFileInfo(path).completeBaseName());
            }
        }
    });
    connect(editElements_, &QPushButton::clicked, this, [this] {
        const QString path = packagePath_->text().trimmed();
        const mixvera::ui::TitlePackage package = mixvera::ui::TitlePackage::load(path);
        if (!package.isValid()) {
            return;
        }
        mixvera::ui::TitleElementDialog dialog(package, elementTexts_, elementColours_,
            elementImages_, QSize(), this);
        if (dialog.exec() == QDialog::Accepted) {
            elementTexts_ = dialog.textValues();
            elementColours_ = dialog.colourValues();
            elementImages_ = dialog.imageValues();
        }
    });
    auto* titleScroll = new QScrollArea(pages_);
    titleScroll->setWidgetResizable(true);
    titleScroll->setFrameShape(QFrame::NoFrame);
    titleScroll->setWidget(titlePage);
    pages_->addWidget(titleScroll);

    auto* colourPage = new QWidget(pages_);
    auto* colourForm = new QFormLayout(colourPage);
    auto* colourPick = new QPushButton(tr("Choose Colour…"), colourPage);
    colourForm->addRow(tr("Colour"), colourPick);
    pages_->addWidget(colourPage);

    auto* patternPage = new QWidget(pages_);
    auto* patternForm = new QFormLayout(patternPage);
    pattern_ = new QComboBox(patternPage);
    pattern_->addItem(tr("SMPTE Bars"), "bars");
    pattern_->addItem(tr("Colour Bars"), "colour");
    patternForm->addRow(tr("Pattern"), pattern_);
    pages_->addWidget(patternPage);

    auto* photosPage = new QWidget(pages_);
    auto* photosForm = new QFormLayout(photosPage);
    auto* photosRow = new QHBoxLayout;
    photosFolder_ = new QLineEdit(photosPage);
    photosFolder_->setPlaceholderText(tr("Folder containing photos"));
    photosBrowse_ = new QPushButton(tr("Browse…"), photosPage);
    photosRow->addWidget(photosFolder_, 1);
    photosRow->addWidget(photosBrowse_);
    photosForm->addRow(tr("Folder"), photosRow);
    photosInterval_ = new QSpinBox(photosPage);
    photosInterval_->setRange(1, 3600);
    photosInterval_->setValue(5);
    photosInterval_->setSuffix(" s");
    photosForm->addRow(tr("Slide Interval"), photosInterval_);
    photosLoop_ = new QCheckBox(tr("Start again after the last photo"), photosPage);
    photosLoop_->setChecked(true);
    photosForm->addRow(QString(), photosLoop_);
    photosShuffle_ = new QCheckBox(tr("Play in random order"), photosPage);
    photosForm->addRow(QString(), photosShuffle_);
    pages_->addWidget(photosPage);

    auto* sequencePage = new QWidget(pages_);
    auto* sequenceForm = new QFormLayout(sequencePage);
    auto* sequenceRow = new QHBoxLayout;
    sequenceFolder_ = new QLineEdit(sequencePage);
    sequenceFolder_->setPlaceholderText(tr("Folder containing numbered frames"));
    sequenceBrowse_ = new QPushButton(tr("Browse…"), sequencePage);
    sequenceRow->addWidget(sequenceFolder_, 1);
    sequenceRow->addWidget(sequenceBrowse_);
    sequenceForm->addRow(tr("Folder"), sequenceRow);
    sequenceFps_ = new QSpinBox(sequencePage);
    sequenceFps_->setRange(1, 60);
    sequenceFps_->setValue(25);
    sequenceFps_->setSuffix(" fps");
    sequenceForm->addRow(tr("Frame Rate"), sequenceFps_);
    sequenceLoop_ = new QCheckBox(tr("Loop the sequence"), sequencePage);
    sequenceLoop_->setChecked(true);
    sequenceForm->addRow(QString(), sequenceLoop_);
    pages_->addWidget(sequencePage);

    auto* playlistPage = new QWidget(pages_);
    auto* playlistForm = new QFormLayout(playlistPage);
    auto* playlistRow = new QHBoxLayout;
    playlistFiles_ = new QPlainTextEdit(playlistPage);
    playlistFiles_->setPlaceholderText(tr("One video file per line"));
    playlistFiles_->setFixedHeight(92);
    playlistBrowse_ = new QPushButton(tr("Add Files…"), playlistPage);
    playlistRow->addWidget(playlistFiles_, 1);
    playlistRow->addWidget(playlistBrowse_);
    playlistForm->addRow(tr("Videos"), playlistRow);
    playlistLoop_ = new QCheckBox(tr("Repeat the playlist"), playlistPage);
    playlistLoop_->setChecked(true);
    playlistForm->addRow(QString(), playlistLoop_);
    playlistShuffle_ = new QCheckBox(tr("Shuffle the playlist"), playlistPage);
    playlistForm->addRow(QString(), playlistShuffle_);
    pages_->addWidget(playlistPage);

    auto* delayPage = new QWidget(pages_);
    auto* delayForm = new QFormLayout(delayPage);
    auto* delayRow = new QHBoxLayout;
    delayFile_ = new QLineEdit(delayPage);
    delayFile_->setPlaceholderText(tr("Video file to delay"));
    delayBrowse_ = new QPushButton(tr("Browse…"), delayPage);
    delayRow->addWidget(delayFile_, 1);
    delayRow->addWidget(delayBrowse_);
    delayForm->addRow(tr("File"), delayRow);
    delaySeconds_ = new QSpinBox(delayPage);
    delaySeconds_->setRange(0, 60);
    delaySeconds_->setSuffix(" s");
    delayForm->addRow(tr("Delay"), delaySeconds_);
    pages_->addWidget(delayPage);

    auto* dvdPage = new QWidget(pages_);
    auto* dvdForm = new QFormLayout(dvdPage);
    auto* dvdRow = new QHBoxLayout;
    dvdPath_ = new QLineEdit(dvdPage);
    dvdPath_->setObjectName("inputDvdPath");
    dvdPath_->setPlaceholderText(tr("Disc image (.iso) or VIDEO_TS folder"));
    dvdBrowse_ = new QPushButton(tr("Browse…"), dvdPage);
    dvdRow->addWidget(dvdPath_, 1);
    dvdRow->addWidget(dvdBrowse_);
    dvdForm->addRow(tr("Disc"), dvdRow);
    dvdLoop_ = new QCheckBox(tr("Restart the title when it ends"), dvdPage);
    dvdLoop_->setChecked(true);
    dvdForm->addRow(QString(), dvdLoop_);
    dvdForm->addRow(QString(), new QLabel(
        tr("DVD menus are skipped; playback starts at the first title."), dvdPage));
    pages_->addWidget(dvdPage);

    auto* ndiPage = new QWidget(pages_);
    auto* ndiForm = new QFormLayout(ndiPage);
    auto* ndiRow = new QHBoxLayout;
    ndiSource_ = new QComboBox(ndiPage);
    ndiSource_->setObjectName("inputNdiSource");
    ndiSource_->setEditable(true);
    ndiSource_->setMinimumWidth(260);
    ndiSource_->addItem(tr("Discover NDI sources…"), QString());
    auto* ndiRefresh = new QPushButton(tr("Refresh"), ndiPage);
    ndiRow->addWidget(ndiSource_, 1);
    ndiRow->addWidget(ndiRefresh);
    ndiForm->addRow(tr("Source"), ndiRow);
    auto* ndiHint = new QLabel(ndiPage);
    ndiHint->setObjectName("inputPageHint");
    ndiHint->setWordWrap(true);
    ndiForm->addRow(QString(), ndiHint);
    connect(ndiRefresh, &QPushButton::clicked, this, [this, ndiHint] {
        ndiHint->setText(tr("Searching…"));
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        QString error;
        const QStringList sources = ndiSourceNames(1200, &error);
        const QString current = ndiSource_->currentText();
        ndiSource_->clear();
        if (sources.isEmpty()) {
            ndiSource_->addItem(error.isEmpty() ? tr("No NDI sources found") : error, QString());
        } else {
            for (const QString& source : sources) {
                ndiSource_->addItem(source, source);
            }
            const int index = ndiSource_->findText(current);
            if (index >= 0) {
                ndiSource_->setCurrentIndex(index);
            }
        }
        ndiHint->setText("NDI 5/6 runtime · Processing.NDI.Lib.x64.dll");
    });
    pages_->addWidget(ndiPage);

    auto* streamPage = new QWidget(pages_);
    auto* streamForm = new QFormLayout(streamPage);
    streamUrl_ = new QLineEdit(streamPage);
    streamUrl_->setObjectName("inputStreamUrl");
    streamUrl_->setPlaceholderText(
        tr("rtsp://, srt://, rtmp://, udp:// or http(s):// stream address"));
    streamForm->addRow(tr("URL"), streamUrl_);
    streamFps_ = new QSpinBox(streamPage);
    streamFps_->setRange(1, 120);
    streamFps_->setValue(30);
    streamFps_->setSuffix(" fps");
    streamForm->addRow(tr("Decode Rate"), streamFps_);
    streamLoop_ = new QCheckBox(tr("Reconnect when the stream drops"), streamPage);
    streamLoop_->setChecked(true);
    streamForm->addRow(QString(), streamLoop_);
    pages_->addWidget(streamPage);

    auto* replayPage = new QWidget(pages_);
    auto* replayForm = new QFormLayout(replayPage);
    replaySeconds_ = new QSpinBox(replayPage);
    replaySeconds_->setRange(1, 30);
    replaySeconds_->setValue(10);
    replaySeconds_->setSuffix(" s");
    replayForm->addRow(tr("Replay Window"), replaySeconds_);
    replaySpeed_ = new QSpinBox(replayPage);
    replaySpeed_->setRange(10, 400);
    replaySpeed_->setValue(100);
    replaySpeed_->setSingleStep(10);
    replaySpeed_->setSuffix(" %");
    replayForm->addRow(tr("Speed"), replaySpeed_);
    replayLoop_ = new QCheckBox(tr("Loop the replay"), replayPage);
    replayForm->addRow(QString(), replayLoop_);
    replayForm->addRow(QString(), new QLabel(
        tr("Continuously records the programme bus; double-click the input or use "
           "Reset to take a fresh replay."), replayPage));
    pages_->addWidget(replayPage);

    auto* pptPage = new QWidget(pages_);
    auto* pptForm = new QFormLayout(pptPage);
    auto* pptRow = new QHBoxLayout;
    pptFile_ = new QLineEdit(pptPage);
    pptFile_->setObjectName("inputPowerPointFile");
    pptFile_->setPlaceholderText(tr("PowerPoint presentation (.pptx/.ppt)"));
    pptBrowse_ = new QPushButton(tr("Browse…"), pptPage);
    pptRow->addWidget(pptFile_, 1);
    pptRow->addWidget(pptBrowse_);
    pptForm->addRow(tr("Presentation"), pptRow);
    pptInterval_ = new QSpinBox(pptPage);
    pptInterval_->setRange(1, 3600);
    pptInterval_->setValue(5);
    pptInterval_->setSuffix(" s");
    pptForm->addRow(tr("Slide Interval"), pptInterval_);
    pptLoop_ = new QCheckBox(tr("Restart after the last slide"), pptPage);
    pptLoop_->setChecked(true);
    pptForm->addRow(QString(), pptLoop_);
    pages_->addWidget(pptPage);

    auto* virtualPage = new QWidget(pages_);
    auto* virtualForm = new QFormLayout(virtualPage);
    virtualCamera_ = new QComboBox(virtualPage);
    for (const auto& device : QMediaDevices::videoInputs()) {
        virtualCamera_->addItem(device.description(), QString::fromUtf8(device.id()));
    }
    if (virtualCamera_->count() == 0) {
        virtualCamera_->addItem(tr("No camera detected"), QString());
    }
    virtualForm->addRow(tr("Presenter"), virtualCamera_);
    auto* virtualRow = new QHBoxLayout;
    virtualBackground_ = new QLineEdit(virtualPage);
    virtualBackground_->setPlaceholderText(tr("Studio background image"));
    virtualBrowse_ = new QPushButton(tr("Browse…"), virtualPage);
    virtualRow->addWidget(virtualBackground_, 1);
    virtualRow->addWidget(virtualBrowse_);
    virtualForm->addRow(tr("Background"), virtualRow);
    virtualScale_ = new QSpinBox(virtualPage);
    virtualScale_->setRange(10, 200);
    virtualScale_->setValue(72);
    virtualScale_->setSuffix(" %");
    virtualForm->addRow(tr("Presenter Size"), virtualScale_);
    auto* virtualHint = new QLabel(
        tr("The camera is keyed over the background. Use the Chroma Key tab for the "
           "green screen colour."), virtualPage);
    virtualHint->setWordWrap(true);
    virtualForm->addRow(QString(), virtualHint);
    pages_->addWidget(virtualPage);

    auto* browserPage = new QWidget(pages_);
    auto* browserForm = new QFormLayout(browserPage);
    browserUrl_ = new QLineEdit(browserPage);
    browserUrl_->setObjectName("inputBrowserUrl");
    browserUrl_->setPlaceholderText(tr("https://example.com or a meeting join link"));
    browserForm->addRow(tr("Address"), browserUrl_);
    auto* browserSize = new QWidget(browserPage);
    auto* browserSizeRow = new QHBoxLayout(browserSize);
    browserSizeRow->setContentsMargins(0, 0, 0, 0);
    browserWidth_ = new QSpinBox(browserSize);
    browserWidth_->setRange(320, 3840);
    browserWidth_->setValue(1280);
    browserWidth_->setPrefix(tr("W "));
    browserHeight_ = new QSpinBox(browserSize);
    browserHeight_->setRange(240, 2160);
    browserHeight_->setValue(720);
    browserHeight_->setPrefix(tr("H "));
    browserSizeRow->addWidget(browserWidth_);
    browserSizeRow->addWidget(browserHeight_);
    browserSizeRow->addStretch();
    browserForm->addRow(tr("Window"), browserSize);
    auto* browserHint = new QLabel(
        tr("Opens a dedicated Microsoft Edge app window and captures its client area. "
           "Keep that window visible; closing it stops the input."), browserPage);
    browserHint->setWordWrap(true);
    browserForm->addRow(QString(), browserHint);
    pages_->addWidget(browserPage);

    auto* unsupportedPage = new QWidget(pages_);
    auto* unsupportedLayout = new QVBoxLayout(unsupportedPage);
    unsupportedLayout->setContentsMargins(16, 24, 16, 24);
    auto* unsupportedTitle = new QLabel(
        tr("This input type is not implemented in Mixvera yet."), unsupportedPage);
    unsupportedTitle->setObjectName("inputUnsupported");
    unsupportedTitle->setWordWrap(true);
    unsupportedReason_ = new QLabel(unsupportedPage);
    unsupportedReason_->setObjectName("inputUnsupportedReason");
    unsupportedReason_->setWordWrap(true);
    unsupportedLayout->addWidget(unsupportedTitle);
    unsupportedLayout->addWidget(unsupportedReason_);
    unsupportedLayout->addStretch();
    pages_->addWidget(unsupportedPage);
    pages_->setMinimumHeight(250);
    pages_->setMaximumHeight(290);

    right->addWidget(pages_, 1);
    auto* nameForm = new QFormLayout;
    nameForm->setContentsMargins(0, 0, 0, 0);
    nameForm->setSpacing(6);
    name_ = new QLineEdit(this);
    name_->setObjectName("inputName");
    nameForm->addRow(tr("Name"), name_);
    right->addLayout(nameForm);

    chromaPanel_ = new QWidget(this);
    auto* chromaLayout = new QVBoxLayout(chromaPanel_);
    chromaLayout->setContentsMargins(0, 2, 0, 0);
    chromaLayout->setSpacing(6);
    auto* chromaTitle = new QLabel(tr("CHROMA KEY"), chromaPanel_);
    chromaTitle->setObjectName("cardTitle");
    chromaLayout->addWidget(chromaTitle);

    auto* chromaForm = new QFormLayout;
    chromaForm->setSpacing(6);
    chromaEnabled_ = new QCheckBox(tr("Remove a green or blue screen"), chromaPanel_);
    chromaEnabled_->setObjectName("chromaEnabled");
    chromaForm->addRow(QString(), chromaEnabled_);

    chromaPreset_ = new QComboBox(chromaPanel_);
    chromaPreset_->setObjectName("chromaPreset");
    chromaPreset_->addItem(tr("Green Screen"), "green");
    chromaPreset_->addItem(tr("Blue Screen"), "blue");
    chromaPreset_->addItem(tr("Custom Colour"), "custom");
    chromaForm->addRow(tr("Key Colour"), chromaPreset_);

    chromaColour_ = new QPushButton(chromaValue_.name().toUpper(), chromaPanel_);
    chromaColour_->setObjectName("chromaColourButton");
    chromaForm->addRow(tr("Custom Colour"), chromaColour_);

    chromaSimilarity_ = new QSpinBox(chromaPanel_);
    chromaSimilarity_->setRange(0, 100);
    chromaSimilarity_->setValue(35);
    chromaSimilarity_->setSuffix(" %");
    chromaForm->addRow(tr("Similarity"), chromaSimilarity_);

    chromaSmoothness_ = new QSpinBox(chromaPanel_);
    chromaSmoothness_->setRange(0, 100);
    chromaSmoothness_->setValue(18);
    chromaSmoothness_->setSuffix(" %");
    chromaForm->addRow(tr("Smoothness"), chromaSmoothness_);

    chromaSpill_ = new QSpinBox(chromaPanel_);
    chromaSpill_->setRange(0, 100);
    chromaSpill_->setValue(60);
    chromaSpill_->setSuffix(" %");
    chromaForm->addRow(tr("Spill Suppression"), chromaSpill_);

    chromaRegionMode_ = new QComboBox(chromaPanel_);
    chromaRegionMode_->setObjectName("chromaRegionMode");
    chromaRegionMode_->addItem(tr("Whole frame"), "full");
    chromaRegionMode_->addItem(tr("Rectangle"), "rect");
    chromaRegionMode_->addItem(tr("Polygon"), "polygon");
    chromaRegionMode_->setToolTip(
        tr("Key only inside a region, for a fixed camera aimed at one screen."));
    chromaForm->addRow(tr("Region"), chromaRegionMode_);

    auto* regionRow = new QWidget(chromaPanel_);
    auto* regionLayout = new QHBoxLayout(regionRow);
    regionLayout->setContentsMargins(0, 0, 0, 0);
    regionLayout->setSpacing(4);
    const auto makeRegionSpin = [this](const QString& prefix, int value) {
        auto* spin = new QSpinBox(chromaPanel_);
        spin->setRange(0, 100);
        spin->setValue(value);
        spin->setPrefix(prefix);
        spin->setSuffix(" %");
        spin->setMaximumWidth(92);
        return spin;
    };
    chromaRegionX_ = makeRegionSpin(tr("X "), 0);
    chromaRegionY_ = makeRegionSpin(tr("Y "), 0);
    chromaRegionW_ = makeRegionSpin(tr("W "), 100);
    chromaRegionH_ = makeRegionSpin(tr("H "), 100);
    regionLayout->addWidget(chromaRegionX_);
    regionLayout->addWidget(chromaRegionY_);
    regionLayout->addWidget(chromaRegionW_);
    regionLayout->addWidget(chromaRegionH_);
    chromaForm->addRow(tr("Rectangle"), regionRow);

    chromaRegionPoints_ = new QLineEdit(chromaPanel_);
    chromaRegionPoints_->setObjectName("chromaRegionPoints");
    chromaRegionPoints_->setPlaceholderText(QStringLiteral("10,10; 90,10; 90,90; 10,90"));
    chromaRegionPoints_->setToolTip(
        tr("Normalised points as x,y pairs separated by semicolons; at least three."));
    chromaForm->addRow(tr("Polygon points"), chromaRegionPoints_);

    chromaLayout->addLayout(chromaForm);
    chromaLayout->addStretch();

    auto* effectsPanel = new QWidget(this);
    effectsPanel->setObjectName("inputEffectsPanel");
    auto* effectsLayout = new QVBoxLayout(effectsPanel);
    effectsLayout->setContentsMargins(0, 2, 0, 0);
    effectsLayout->setSpacing(6);
    auto* effectsTitle = new QLabel(tr("INPUT EFFECTS"), effectsPanel);
    effectsTitle->setObjectName("cardTitle");
    effectsLayout->addWidget(effectsTitle);

    auto* effectsForm = new QFormLayout;
    effectsForm->setSpacing(6);
    const auto makeSpin = [effectsPanel](int minimum, int maximum, int value,
                              const QString& suffix) {
        auto* spin = new QSpinBox(effectsPanel);
        spin->setRange(minimum, maximum);
        spin->setValue(value);
        spin->setSuffix(suffix);
        spin->setMaximumWidth(124);
        return spin;
    };

    auto* positionRow = new QWidget(effectsPanel);
    auto* positionLayout = new QHBoxLayout(positionRow);
    positionLayout->setContentsMargins(0, 0, 0, 0);
    positionLayout->setSpacing(6);
    fxPanX_ = makeSpin(-100, 100, 0, " %");
    fxPanX_->setPrefix(tr("Pan X "));
    fxPanX_->setToolTip(tr("Horizontal pan as a percentage of the source width"));
    fxPanY_ = makeSpin(-100, 100, 0, " %");
    fxPanY_->setPrefix(tr("Pan Y "));
    fxPanY_->setToolTip(tr("Vertical pan as a percentage of the source height"));
    fxZoomX_ = makeSpin(10, 400, 100, " %");
    fxZoomX_->setPrefix(tr("Zx "));
    fxZoomX_->setToolTip(tr("Horizontal zoom"));
    fxZoomY_ = makeSpin(10, 400, 100, " %");
    fxZoomY_->setPrefix(tr("Zy "));
    fxZoomY_->setToolTip(tr("Vertical zoom"));
    positionLayout->addWidget(fxPanX_);
    positionLayout->addWidget(fxPanY_);
    positionLayout->addWidget(fxZoomX_);
    positionLayout->addWidget(fxZoomY_);
    effectsForm->addRow(tr("Position"), positionRow);

    auto* rotateRow = new QWidget(effectsPanel);
    auto* rotateLayout = new QHBoxLayout(rotateRow);
    rotateLayout->setContentsMargins(0, 0, 0, 0);
    rotateLayout->setSpacing(6);
    fxRotate_ = makeSpin(-180, 180, 0, QStringLiteral("°"));
    fxMirror_ = new QCheckBox(tr("Mirror"), rotateRow);
    rotateLayout->addWidget(fxRotate_, 1);
    rotateLayout->addWidget(fxMirror_);
    effectsForm->addRow(tr("Rotate"), rotateRow);

    auto* cropRow = new QWidget(effectsPanel);
    auto* cropLayout = new QHBoxLayout(cropRow);
    cropLayout->setContentsMargins(0, 0, 0, 0);
    cropLayout->setSpacing(6);
    fxCropLeft_ = makeSpin(0, 45, 0, " %");
    fxCropLeft_->setPrefix(tr("L "));
    fxCropLeft_->setToolTip(tr("Crop from the left"));
    fxCropTop_ = makeSpin(0, 45, 0, " %");
    fxCropTop_->setPrefix(tr("T "));
    fxCropTop_->setToolTip(tr("Crop from the top"));
    fxCropRight_ = makeSpin(0, 45, 0, " %");
    fxCropRight_->setPrefix(tr("R "));
    fxCropRight_->setToolTip(tr("Crop from the right"));
    fxCropBottom_ = makeSpin(0, 45, 0, " %");
    fxCropBottom_->setPrefix(tr("B "));
    fxCropBottom_->setToolTip(tr("Crop from the bottom"));
    cropLayout->addWidget(fxCropLeft_);
    cropLayout->addWidget(fxCropTop_);
    cropLayout->addWidget(fxCropRight_);
    cropLayout->addWidget(fxCropBottom_);
    effectsForm->addRow(tr("Crop"), cropRow);

    auto* borderRow = new QWidget(effectsPanel);
    auto* borderLayout = new QHBoxLayout(borderRow);
    borderLayout->setContentsMargins(0, 0, 0, 0);
    borderLayout->setSpacing(6);
    fxBorderWidth_ = makeSpin(0, 200, 0, " px");
    fxBorderWidth_->setPrefix(tr("W "));
    fxBorderWidth_->setToolTip(tr("Border width in source pixels"));
    fxBorderRadius_ = makeSpin(0, 400, 0, " px");
    fxBorderRadius_->setPrefix(tr("R "));
    fxBorderRadius_->setToolTip(tr("Corner radius in source pixels"));
    fxBorderColour_ = new QPushButton(fxBorderValue_.name().toUpper(), borderRow);
    borderLayout->addWidget(fxBorderWidth_);
    borderLayout->addWidget(fxBorderRadius_);
    borderLayout->addWidget(fxBorderColour_);
    effectsForm->addRow(tr("Border"), borderRow);

    auto* colourRow = new QWidget(effectsPanel);
    auto* colourLayout = new QGridLayout(colourRow);
    colourLayout->setContentsMargins(0, 0, 0, 0);
    colourLayout->setHorizontalSpacing(4);
    colourLayout->setVerticalSpacing(4);
    fxBrightness_ = makeSpin(-100, 100, 0, QString());
    fxBrightness_->setPrefix(tr("Bri "));
    fxBrightness_->setToolTip(tr("Brightness"));
    fxContrast_ = makeSpin(-100, 100, 0, QString());
    fxContrast_->setPrefix(tr("Con "));
    fxContrast_->setToolTip(tr("Contrast"));
    fxSaturation_ = makeSpin(-100, 100, 0, QString());
    fxSaturation_->setPrefix(tr("Sat "));
    fxSaturation_->setToolTip(tr("Saturation"));
    fxHue_ = makeSpin(-180, 180, 0, QStringLiteral("°"));
    fxHue_->setPrefix(tr("Hue "));
    fxHue_->setToolTip(tr("Hue rotation"));
    fxGamma_ = makeSpin(10, 300, 100, QString());
    fxGamma_->setPrefix(tr("Gam "));
    fxGamma_->setToolTip(tr("Gamma percentage"));
    fxSharpen_ = makeSpin(0, 100, 0, QString());
    fxSharpen_->setPrefix(tr("Shp "));
    fxSharpen_->setToolTip(tr("Sharpen amount"));
    const std::array<QSpinBox*, 6> colourSpins = {fxBrightness_, fxContrast_, fxSaturation_,
        fxHue_, fxGamma_, fxSharpen_};
    for (std::size_t index = 0; index < colourSpins.size(); ++index) {
        colourLayout->addWidget(colourSpins[index], static_cast<int>(index) / 3,
            static_cast<int>(index) % 3);
    }
    effectsForm->addRow(tr("Colour"), colourRow);

    fxCategory_ = new QLineEdit(effectsPanel);
    fxCategory_->setPlaceholderText(tr("Optional group shown in the input list"));
    effectsForm->addRow(tr("Category"), fxCategory_);
    effectsLayout->addLayout(effectsForm);
    effectsLayout->addStretch();

    auto* chromaScroll = new QScrollArea(this);
    chromaScroll->setObjectName("chromaKeyPage");
    chromaScroll->setWidgetResizable(true);
    chromaScroll->setFrameShape(QFrame::NoFrame);
    chromaScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    chromaScroll->setWidget(chromaPanel_);

    auto* effectsScroll = new QScrollArea(this);
    effectsScroll->setObjectName("inputEffectsPage");
    effectsScroll->setWidgetResizable(true);
    effectsScroll->setFrameShape(QFrame::NoFrame);
    effectsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    effectsScroll->setWidget(effectsPanel);

    detailsTabs_ = new QTabWidget(this);
    detailsTabs_->setObjectName("inputDetailsTabs");
    detailsTabs_->setFixedHeight(356);
    detailsTabs_->addTab(chromaScroll, tr("Chroma Key"));
    detailsTabs_->addTab(effectsScroll, tr("Input Effects"));
    right->addWidget(detailsTabs_);

    body->addLayout(right, 1);
    root->addLayout(body, 1);

    auto* footer = new QHBoxLayout;
    footer->setSpacing(8);
    footer->addWidget(new QLabel(tr("Count"), this));
    count_ = new QSpinBox(this);
    count_->setObjectName("inputCountSpin");
    count_->setRange(1, 99);
    footer->addWidget(count_);
    clear_ = new QPushButton(tr("Clear"), this);
    clear_->setObjectName("inputClear");
    footer->addWidget(clear_);
    footer->addStretch();
    buttons_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    okButton_ = buttons_->button(QDialogButtonBox::Ok);
    okButton_->setObjectName("primaryButton");
    okButton_->setText(tr("OK"));
    okButton_->setMinimumWidth(92);
    auto* cancelButton = buttons_->button(QDialogButtonBox::Cancel);
    cancelButton->setObjectName("ghostButton");
    cancelButton->setText(tr("Cancel"));
    cancelButton->setMinimumWidth(92);
    for (QPushButton* button : {okButton_, cancelButton}) {
        button->style()->unpolish(button);
        button->style()->polish(button);
    }
    footer->addWidget(buttons_);
    root->addLayout(footer);

    populateCategories();
    connect(categoryList_, &QListWidget::currentRowChanged, this, [this] {
        updatePage();
        refreshName();
    });
    connect(name_, &QLineEdit::textEdited, this, [this] { nameEdited_ = true; });
    for (QLineEdit* edit : {streamUrl_, dvdPath_, pptFile_, browserUrl_}) {
        connect(edit, &QLineEdit::textChanged, this, [this] { refreshName(); });
    }
    connect(ndiSource_, &QComboBox::currentTextChanged, this, [this] { refreshName(); });
    connect(clear_, &QPushButton::clicked, this, [this] {
        file_->clear();
        recentList_->clearSelection();
    });
    connect(recentList_, &QListWidget::itemDoubleClicked, this,
        [this](QListWidgetItem* item) {
            if (!item) {
                return;
            }
            const QString path = item->data(Qt::UserRole).toString();
            file_->setText(path);
            if (name_->text().isEmpty()) {
                name_->setText(QFileInfo(path).baseName());
            }
            rememberRecent(path);
        });

    connect(fxBorderColour_, &QPushButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(fxBorderValue_, this, tr("Border Colour"));
        if (chosen.isValid()) {
            fxBorderValue_ = chosen;
            fxBorderColour_->setText(chosen.name().toUpper());
        }
    });

    connect(browse_, &QPushButton::clicked, this, &AddInputDialog::browseFile);
    connect(photosBrowse_, &QPushButton::clicked, this, &AddInputDialog::browseFolder);
    connect(sequenceBrowse_, &QPushButton::clicked, this, &AddInputDialog::browseFolder);
    connect(playlistBrowse_, &QPushButton::clicked, this, &AddInputDialog::browsePlaylist);
    connect(delayBrowse_, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Select Video"),
            QFileInfo(delayFile_->text()).absolutePath(),
            tr("Video (*.mp4 *.mov *.mkv *.avi *.webm *.flv);;All files (*)"));
        if (path.isEmpty()) {
            return;
        }
        delayFile_->setText(path);
        if (name_->text().isEmpty() || name_->text() == tr("Video Delay")) {
            name_->setText(QFileInfo(path).baseName());
        }
    });
    connect(dvdBrowse_, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Select DVD Image"),
            QFileInfo(dvdPath_->text()).absolutePath(),
            tr("Disc images (*.iso *.img);;All files (*)"));
        if (!path.isEmpty()) {
            dvdPath_->setText(path);
            if (name_->text().isEmpty() || name_->text() == tr("DVD")) {
                name_->setText(QFileInfo(path).baseName());
            }
        }
    });
    connect(pptBrowse_, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Select Presentation"),
            QFileInfo(pptFile_->text()).absolutePath(),
            tr("PowerPoint (*.pptx *.ppt *.ppsx *.pptm);;All files (*)"));
        if (path.isEmpty()) {
            return;
        }
        pptFile_->setText(path);
        if (name_->text().isEmpty() || name_->text() == tr("PowerPoint")) {
            name_->setText(QFileInfo(path).completeBaseName());
        }
    });
    connect(virtualBrowse_, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(this, tr("Select Studio Background"),
            QFileInfo(virtualBackground_->text()).absolutePath(),
            tr("Images (*.png *.jpg *.jpeg *.bmp *.webp);;All files (*)"));
        if (!path.isEmpty()) {
            virtualBackground_->setText(path);
        }
    });
    connect(colour_, &QPushButton::clicked, this, &AddInputDialog::pickColour);
    connect(colourPick, &QPushButton::clicked, this, &AddInputDialog::pickColour);
    connect(chromaEnabled_, &QCheckBox::toggled, this,
        [this] { updateChromaControls(); });
    connect(chromaRegionMode_, &QComboBox::currentIndexChanged, this,
        [this] { updateChromaControls(); });
    connect(chromaPreset_, &QComboBox::currentIndexChanged, this, [this] {
        const QString preset = chromaPreset_->currentData().toString();
        if (preset == "green") {
            chromaValue_ = QColor("#00ff00");
        } else if (preset == "blue") {
            chromaValue_ = QColor("#0000ff");
        }
        updateChromaControls();
    });
    connect(chromaColour_, &QPushButton::clicked, this, &AddInputDialog::pickChromaColour);
    connect(buttons_, &QDialogButtonBox::accepted, this, [this] {
        const auto* item = categoryList_->currentItem();
        if (!item || !item->data(Qt::UserRole + 2).toBool()) {
            return;
        }
        if ((kind_ == core::InputKind::MediaFile || kind_ == core::InputKind::Image)
            && file_->text().trimmed().isEmpty()) {
            file_->setFocus();
            return;
        }
        if (kind_ == core::InputKind::MediaFile || kind_ == core::InputKind::Image) {
            rememberRecent(file_->text().trimmed());
        }
        if (kind_ == core::InputKind::Stream && streamUrl_->text().trimmed().isEmpty()) {
            streamUrl_->setFocus();
            return;
        }
        if (kind_ == core::InputKind::Browser && browserUrl_->text().trimmed().isEmpty()) {
            browserUrl_->setFocus();
            return;
        }
        if (kind_ == core::InputKind::Dvd && dvdPath_->text().trimmed().isEmpty()) {
            dvdPath_->setFocus();
            return;
        }
        if (kind_ == core::InputKind::PowerPoint && pptFile_->text().trimmed().isEmpty()) {
            pptFile_->setFocus();
            return;
        }
        accept();
    });
    connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);

    updatePage();
    refreshName();
    updateChromaControls();
}

void AddInputDialog::pickChromaColour()
{
    const QColor chosen = QColorDialog::getColor(chromaValue_, this, tr("Choose Key Colour"));
    if (!chosen.isValid()) {
        return;
    }
    chromaValue_ = chosen;
    const int custom = chromaPreset_->findData("custom");
    if (custom >= 0) {
        chromaPreset_->setCurrentIndex(custom);
    }
    updateChromaControls();
}

void AddInputDialog::updateChromaControls()
{
    if (!chromaEnabled_) {
        return;
    }
    const bool enabled = chromaEnabled_->isChecked();
    const bool custom = chromaPreset_->currentData().toString() == "custom";
    chromaPreset_->setEnabled(enabled);
    chromaColour_->setEnabled(enabled && custom);
    chromaSimilarity_->setEnabled(enabled);
    chromaSmoothness_->setEnabled(enabled);
    chromaSpill_->setEnabled(enabled);
    chromaColour_->setText(chromaValue_.name().toUpper());
    const QString region = chromaRegionMode_->currentData().toString();
    chromaRegionMode_->setEnabled(enabled);
    const bool rect = enabled && region == QLatin1String("rect");
    const bool polygon = enabled && region == QLatin1String("polygon");
    for (QSpinBox* spin : {chromaRegionX_, chromaRegionY_, chromaRegionW_, chromaRegionH_}) {
        spin->setEnabled(rect);
    }
    chromaRegionPoints_->setEnabled(polygon);
}

void AddInputDialog::populateCategories()
{
    const auto add = [this](const QString& title, const QString& hint, int page,
                         core::InputKind kind, bool supported, const QColor& colour,
                         const QString& glyph, const QString& reason = QString()) {
        auto* item = new QListWidgetItem(categoryIcon(colour, glyph), title, categoryList_);
        item->setData(Qt::UserRole, page);
        item->setData(Qt::UserRole + 1, static_cast<int>(kind));
        item->setData(Qt::UserRole + 2, supported);
        item->setData(Qt::UserRole + 3, hint);
        item->setToolTip(supported ? hint : reason);
        if (!supported) {
            item->setForeground(QColor("#8b929c"));
        }
    };

    add(tr("Video"),
        tr("Play a movie, clip or audio file. Alpha and interlaced sources are supported."), 3,
        core::InputKind::MediaFile, true, QColor("#2f7de1"), "V");
    add(tr("Camera"), tr("Use a webcam, capture card or virtual camera."), 2,
        core::InputKind::Camera, true, QColor("#2aa07a"), "C");
    add(tr("Screen Capture"), tr("Capture a whole display, including presentation output."), 0,
        core::InputKind::ScreenCapture, true, QColor("#5867d8"), "S");
    add(tr("Window Capture"), tr("Capture one application window."), 1,
        core::InputKind::WindowCapture, true, QColor("#3d8f9c"), "W");
    add(tr("Image"), tr("Add a still image with optional alpha."), 3,
        core::InputKind::Image, true, QColor("#c08a2e"), "I");
    add(tr("Photos"), tr("Play a folder of photos as a slideshow."), 7,
        core::InputKind::Photos, true, QColor("#c76b9b"), "P");
    add(tr("Image Sequence"), tr("Play numbered PNG or JPEG frames as animation."), 8,
        core::InputKind::ImageSequence, true, QColor("#9166c9"), "Q");
    add(tr("Video Playlist"), tr("Play several clips in order with optional shuffle."), 9,
        core::InputKind::VideoPlaylist, true, QColor("#bf5b45"), "L");
    add(tr("Video Delay"), tr("Repeat a clip on a delay for instant replays."), 10,
        core::InputKind::VideoDelay, true, QColor("#7d8794"), "D");
    add(tr("Title"), tr("Add text, lower thirds, scoreboards, captions or a title package."), 4,
        core::InputKind::Title, true, QColor("#d0a13c"), "T");
    add(tr("Colour"), tr("Fill the frame with a solid colour."), 5, core::InputKind::Color, true,
        QColor("#4c86c8"), "●");
    add(tr("Test Pattern"), tr("Generate SMPTE or colour bars for setup and testing."), 6,
        core::InputKind::TestPattern, true, QColor("#5e9e59"), "#");

    add(tr("DVD"), tr("Play a disc image or VIDEO_TS folder through ffmpeg."), 11,
        core::InputKind::Dvd, true, QColor("#8a6f4c"), "DV");
    add(tr("NDI"), tr("Receive a network video source over NDI."), 12,
        core::InputKind::Ndi, true, QColor("#3d8f52"), "N");
    add(tr("Stream / SRT"), tr("Pull an RTSP, SRT, RTMP, UDP or HTTP stream into the mixer."),
        13, core::InputKind::Stream, true, QColor("#3f6fa8"), "SR");
    add(tr("Instant Replay"), tr("Replay the last seconds of the programme bus."), 14,
        core::InputKind::Replay, true, QColor("#a8663e"), "RP");
    add(tr("PowerPoint"), tr("Present slides directly as an input."), 15,
        core::InputKind::PowerPoint, true, QColor("#b45a3c"), "PP");
    add(tr("Virtual Set"), tr("Place a presenter inside a rendered studio set."), 16,
        core::InputKind::VirtualSet, true, QColor("#7560a8"), "VS");
    add(tr("Web Browser"), tr("Render a web page as a live input."), 17,
        core::InputKind::Browser, true, QColor("#3d8f9c"), "WB");
    add(tr("Video Call"), tr("Bring a browser-based call guest into the production."), 17,
        core::InputKind::Browser, true, QColor("#3d8f9c"), "VC");
    add(tr("Zoom"), tr("Join a Zoom web meeting and capture it as a source."), 17,
        core::InputKind::Browser, true, QColor("#3d8f9c"), "Z");

    if (categoryList_->count() > 0) {
        categoryList_->setCurrentRow(0);
    }
}

void AddInputDialog::updatePage()
{
    auto* item = categoryList_->currentItem();
    if (!item) {
        return;
    }
    kind_ = static_cast<core::InputKind>(item->data(Qt::UserRole + 1).toInt());
    const bool supported = item->data(Qt::UserRole + 2).toBool();
    pages_->setCurrentIndex(supported ? item->data(Qt::UserRole).toInt() : 18);
    if (browserUrl_ && kind_ == core::InputKind::Browser) {
        const QString category = item->text();
        if (category == tr("Video Call") && browserUrl_->text().isEmpty()) {
            browserUrl_->setPlaceholderText(
                tr("Paste the guest or host meeting link (Meet, Teams, Jitsi, Whereby…)"));
        } else if (category == tr("Zoom") && browserUrl_->text().isEmpty()) {
            browserUrl_->setPlaceholderText(
                tr("Paste the Zoom web-client join link (https://zoom.us/wc/join/…)"));
        } else if (category == tr("Web Browser")) {
            browserUrl_->setPlaceholderText(tr("https://example.com"));
        }
    }
    hint_->setText(item->data(Qt::UserRole + 3).toString());
    if (!supported) {
        unsupportedReason_->setText(item->toolTip());
    }
    if (okButton_) {
        okButton_->setEnabled(supported);
    }
    if (count_) {
        count_->setEnabled(supported && id_.isEmpty());
    }
    if (name_) {
        name_->setEnabled(supported);
    }
    if (clear_) {
        clear_->setEnabled(supported);
    }
    if (detailsTabs_) {
        detailsTabs_->setVisible(supported);
        const bool chroma = supported && inputSupportsChromaKey(kind_);
        detailsTabs_->setTabEnabled(0, chroma);
        if (!chroma && detailsTabs_->currentIndex() == 0) {
            detailsTabs_->setCurrentIndex(1);
        }
    }
}

void AddInputDialog::updateTitleStyleControls()
{
    if (!titleStyle_ || !packageRow_ || !titleForm_) {
        return;
    }
    const bool package = titleStyle_->currentData().toString() == "package";
    packageRow_->setVisible(package);
    if (auto* label = titleForm_->labelForField(packageRow_)) {
        label->setVisible(package);
    }
    if (auto* label = qobject_cast<QLabel*>(titleForm_->labelForField(captions_))) {
        label->setText(package ? tr("Caption Texts") : tr("Subtitle Lines"));
    }
    captions_->setPlaceholderText(package
            ? tr("Caption texts, one per line (Next Caption cycles them)")
            : tr("Subtitle lines for Next / Previous, one per line"));
    editElements_->setEnabled(false);
    if (!package) {
        return;
    }
    const QString path = packagePath_->text().trimmed();
    if (path.isEmpty()) {
        packageInfo_->setText(tr("Choose a .gtzip or .xaml title package."));
        return;
    }
    const auto elements = titlePackageElements(path);
    if (elements.isEmpty()) {
        packageInfo_->setText(tr("Could not read this title package."));
        return;
    }
    editElements_->setEnabled(true);
    QStringList names;
    for (int index = 0; index < elements.size() && index < 8; ++index) {
        names.append(elements.at(index).name);
    }
    if (elements.size() > names.size()) {
        names.append(QStringLiteral("…"));
    }
    packageInfo_->setText(tr("%1 editable elements: %2")
            .arg(elements.size())
            .arg(names.join(QStringLiteral(", "))));
}

void AddInputDialog::refreshName()
{
    if (nameEdited_) {
        return;
    }
    const auto* item = categoryList_->currentItem();
    if (item && !item->data(Qt::UserRole + 2).toBool()) {
        name_->setText(item->text());
        return;
    }
    switch (kind_) {
    case core::InputKind::ScreenCapture:
        name_->setText(tr("Screen %1").arg(monitor_->currentIndex() + 1));
        break;
    case core::InputKind::WindowCapture:
        name_->setText(window_->count() > 0 ? window_->currentText() : tr("Window Capture"));
        break;
    case core::InputKind::Camera:
        name_->setText(camera_->count() > 0 ? camera_->currentText() : tr("Camera"));
        break;
    case core::InputKind::Image:
        name_->setText(file_->text().isEmpty() ? tr("Image")
                                               : QFileInfo(file_->text()).baseName());
        break;
    case core::InputKind::MediaFile:
        name_->setText(file_->text().isEmpty() ? tr("Video")
                                               : QFileInfo(file_->text()).baseName());
        break;
    case core::InputKind::Photos:
        name_->setText(photosFolder_->text().isEmpty()
                ? tr("Photos")
                : QFileInfo(photosFolder_->text()).fileName());
        break;
    case core::InputKind::ImageSequence:
        name_->setText(sequenceFolder_->text().isEmpty()
                ? tr("Image Sequence")
                : QFileInfo(sequenceFolder_->text()).fileName());
        break;
    case core::InputKind::VideoPlaylist: {
        const QString first = playlistFiles_->toPlainText().split('\n').value(0).trimmed();
        name_->setText(first.isEmpty() ? tr("Video Playlist") : QFileInfo(first).baseName());
        break;
    }
    case core::InputKind::VideoDelay:
        name_->setText(delayFile_->text().isEmpty() ? tr("Video Delay")
                                                    : QFileInfo(delayFile_->text()).baseName());
        break;
    case core::InputKind::Dvd:
        name_->setText(dvdPath_->text().isEmpty() ? tr("DVD")
                                                  : QFileInfo(dvdPath_->text()).baseName());
        break;
    case core::InputKind::Ndi:
        name_->setText(ndiSource_->currentData().toString().isEmpty()
                ? tr("NDI")
                : ndiSource_->currentText().section('(', 0, 0).trimmed());
        break;
    case core::InputKind::Stream:
        if (streamUrl_->text().trimmed().isEmpty()) {
            name_->setText(tr("Stream"));
        } else {
            name_->setText(tr("Stream · %1").arg(QUrl(streamUrl_->text().trimmed()).host()));
        }
        break;
    case core::InputKind::Replay:
        name_->setText(tr("Instant Replay"));
        break;
    case core::InputKind::PowerPoint:
        name_->setText(pptFile_->text().isEmpty() ? tr("PowerPoint")
                                                  : QFileInfo(pptFile_->text()).completeBaseName());
        break;
    case core::InputKind::VirtualSet:
        name_->setText(tr("Virtual Set"));
        break;
    case core::InputKind::Browser: {
        const auto* category = categoryList_->currentItem();
        const QString fallback = category ? category->text() : tr("Web Browser");
        name_->setText(browserUrl_->text().trimmed().isEmpty()
                ? fallback
                : tr("%1 · %2").arg(fallback, QUrl(browserUrl_->text().trimmed()).host()));
        break;
    }
    case core::InputKind::Title:
        if (titleStyle_->currentData().toString() == "package"
            && !packagePath_->text().isEmpty()) {
            name_->setText(QFileInfo(packagePath_->text()).completeBaseName());
        } else {
            name_->setText(tr("Title"));
        }
        break;
    case core::InputKind::Color:
        name_->setText(tr("Colour"));
        break;
    default:
        name_->setText(tr("Test Pattern"));
        break;
    }
}

void AddInputDialog::selectKind(core::InputKind kind)
{
    for (int row = 0; row < categoryList_->count(); ++row) {
        const auto* item = categoryList_->item(row);
        if (item->data(Qt::UserRole + 2).toBool()
            && item->data(Qt::UserRole + 1).toInt() == static_cast<int>(kind)) {
            categoryList_->setCurrentRow(row);
            return;
        }
    }
}

void AddInputDialog::browseFile()
{
    const QString filter = kind_ == core::InputKind::Image
        ? tr("Images (*.png *.jpg *.jpeg *.bmp *.webp *.gif *.tif *.tiff);;All files (*)")
        : tr("Media (*.mp4 *.mov *.mkv *.avi *.webm *.flv *.wmv *.m4v *.ts *.mts *.m2ts "
             "*.mpg *.mpeg *.mp3 *.wav *.aac *.m4a *.flac *.ogg);;"
             "Video (*.mp4 *.mov *.mkv *.avi *.webm *.flv *.wmv *.m4v *.ts *.mts *.m2ts "
             "*.mpg *.mpeg);;Audio (*.mp3 *.wav *.aac *.m4a *.flac *.ogg);;All files (*)");
    const QString start = file_->text().isEmpty() ? QString() : QFileInfo(file_->text()).absolutePath();
    const QString path
        = QFileDialog::getOpenFileName(this, tr("Select File"), start, filter);
    if (path.isEmpty()) {
        return;
    }
    file_->setText(path);
    if (!nameEdited_ || name_->text().isEmpty()) {
        name_->setText(QFileInfo(path).baseName());
        nameEdited_ = false;
    }
    rememberRecent(path);
}

void AddInputDialog::rememberRecent(const QString& path)
{
    if (path.trimmed().isEmpty()) {
        return;
    }
    const QString absolute = QFileInfo(path).absoluteFilePath();
    QSettings settings;
    QStringList recent = settings.value("inputs/recentFiles").toStringList();
    recent.removeAll(absolute);
    recent.prepend(absolute);
    while (recent.size() > 12) {
        recent.removeLast();
    }
    settings.setValue("inputs/recentFiles", recent);
    recentList_->clear();
    for (const QString& entry : recent) {
        auto* item = new QListWidgetItem(
            QFileInfo(entry).fileName() + QStringLiteral("  —  ") + QDir::toNativeSeparators(entry),
            recentList_);
        item->setData(Qt::UserRole, entry);
        item->setToolTip(QDir::toNativeSeparators(entry));
    }
}

int AddInputDialog::count() const
{
    return count_ ? count_->value() : 1;
}

void AddInputDialog::browseFolder()
{
    const bool photos = sender() == photosBrowse_;
    const QString current = photos ? photosFolder_->text() : sequenceFolder_->text();
    const QString path = QFileDialog::getExistingDirectory(this,
        photos ? tr("Select Photo Folder") : tr("Select Image Sequence Folder"), current);
    if (path.isEmpty()) {
        return;
    }
    if (photos) {
        photosFolder_->setText(path);
        if (name_->text().isEmpty() || name_->text() == tr("Photos")) {
            name_->setText(QFileInfo(path).fileName());
        }
    } else {
        sequenceFolder_->setText(path);
        if (name_->text().isEmpty() || name_->text() == tr("Image Sequence")) {
            name_->setText(QFileInfo(path).fileName());
        }
    }
}

void AddInputDialog::browsePlaylist()
{
    const QStringList files = QFileDialog::getOpenFileNames(this, tr("Add Videos"), QString(),
        tr("Video (*.mp4 *.mov *.mkv *.avi *.webm *.flv);;All files (*)"));
    if (files.isEmpty()) {
        return;
    }
    QStringList existing;
    for (const QString& line : playlistFiles_->toPlainText().split('\n')) {
        const QString trimmed = line.trimmed();
        if (!trimmed.isEmpty()) {
            existing.append(trimmed);
        }
    }
    existing.append(files);
    playlistFiles_->setPlainText(existing.join('\n'));
    if (name_->text().isEmpty() || name_->text() == tr("Video Playlist")) {
        name_->setText(QFileInfo(files.first()).baseName());
    }
}

void AddInputDialog::pickColour()
{
    const QColor chosen = QColorDialog::getColor(colourValue_, this, tr("Choose Colour"));
    if (chosen.isValid()) {
        colourValue_ = chosen;
        colour_->setText(colourValue_.name().toUpper());
    }
}

void AddInputDialog::loadFrom(const core::InputDescriptor& input)
{
    id_ = QString::fromStdString(input.id);
    baseParams_ = input.params;
    setWindowTitle(tr("Input Properties"));

    kind_ = input.kind;
    selectKind(input.kind);
    name_->setText(QString::fromStdString(input.name));
    nameEdited_ = true;
    count_->setValue(1);
    count_->setEnabled(false);

    const auto value = [&input](const char* key) {
        const auto it = input.params.find(key);
        return it == input.params.end() ? QString() : QString::fromStdString(it->second);
    };

    if (input.kind == core::InputKind::ScreenCapture) {
        monitor_->setCurrentIndex(value("monitor").toInt());
    } else if (input.kind == core::InputKind::WindowCapture) {
        const auto handle = value("window").toULongLong();
        for (int row = 0; row < window_->count(); ++row) {
            if (window_->itemData(row).toULongLong() == handle) {
                window_->setCurrentIndex(row);
                break;
            }
        }
    } else if (input.kind == core::InputKind::Camera) {
        const QString deviceId = value("device");
        for (int row = 0; row < camera_->count(); ++row) {
            if (camera_->itemData(row).toString() == deviceId) {
                camera_->setCurrentIndex(row);
                break;
            }
        }
    } else if (input.kind == core::InputKind::Image
        || input.kind == core::InputKind::MediaFile) {
        file_->setText(value("file"));
        alpha_->setChecked(value("alpha") == "1");
        interlaced_->setChecked(value("interlaced") == "1");
    } else if (input.kind == core::InputKind::Title) {
        const int styleIndex = titleStyle_->findData(value("style"));
        titleStyle_->setCurrentIndex(styleIndex < 0 ? 0 : styleIndex);
        packagePath_->setText(value("package"));
        elementTexts_.clear();
        elementColours_.clear();
        elementImages_.clear();
        for (const auto& entry : input.params) {
            const QString key = QString::fromStdString(entry.first);
            const QString entryValue = QString::fromStdString(entry.second);
            if (key.startsWith(QLatin1String(title_params::kTextPrefix))) {
                elementTexts_.insert(key.mid(10), entryValue);
            } else if (key.startsWith(QLatin1String(title_params::kColourPrefix))) {
                const QColor colour(entryValue);
                if (colour.isValid()) {
                    elementColours_.insert(key.mid(11), colour);
                }
            } else if (key.startsWith(QLatin1String(title_params::kImagePrefix))) {
                elementImages_.insert(key.mid(11), entryValue);
            }
        }
        text_->setPlainText(value("text"));
        subtitle_->setText(value("subtitle"));
        captions_->setPlainText(value("captions"));
        const int tickerSpeed = value("tickerSpeed").toInt();
        tickerSpeed_->setValue(tickerSpeed > 0 ? tickerSpeed : 120);
        textSize_->setValue(value("size").toInt());
        const int alignIndex = align_->findData(value("align"));
        align_->setCurrentIndex(alignIndex < 0 ? 1 : alignIndex);
        colourValue_ = QColor(value("color"));
        colour_->setText(colourValue_.name().toUpper());
        const int countdown = value("countdownSeconds").toInt();
        countdownSeconds_->setValue(countdown > 0 ? countdown : 300);
        competition_->setText(value("competition"));
        homeName_->setText(value("homeName"));
        awayName_->setText(value("awayName"));
        homeScore_->setValue(value("scoreHome").toInt());
        awayScore_->setValue(value("scoreAway").toInt());
    } else if (input.kind == core::InputKind::Color) {
        colourValue_ = QColor(value("color"));
        setStyleSheet(QString());
    } else if (input.kind == core::InputKind::Photos) {
        photosFolder_->setText(value("folder"));
        photosInterval_->setValue(value("interval").isEmpty() ? 5 : value("interval").toInt());
        photosLoop_->setChecked(value("loop") != "0");
        photosShuffle_->setChecked(value("shuffle") == "1");
    } else if (input.kind == core::InputKind::ImageSequence) {
        sequenceFolder_->setText(value("folder"));
        sequenceFps_->setValue(value("fps").isEmpty() ? 25 : value("fps").toInt());
        sequenceLoop_->setChecked(value("loop") != "0");
    } else if (input.kind == core::InputKind::VideoPlaylist) {
        playlistFiles_->setPlainText(value("files"));
        playlistLoop_->setChecked(value("loop") != "0");
        playlistShuffle_->setChecked(value("shuffle") == "1");
    } else if (input.kind == core::InputKind::VideoDelay) {
        delayFile_->setText(value("file"));
        delaySeconds_->setValue(value("delaySeconds").toInt());
    } else if (input.kind == core::InputKind::Dvd) {
        dvdPath_->setText(value("file"));
        dvdLoop_->setChecked(value("loop") != "0");
    } else if (input.kind == core::InputKind::Ndi) {
        ndiSource_->setEditText(value("source"));
    } else if (input.kind == core::InputKind::Stream) {
        streamUrl_->setText(value("url"));
        streamFps_->setValue(value("fps").isEmpty() ? 30 : value("fps").toInt());
        streamLoop_->setChecked(value("loop") != "0");
    } else if (input.kind == core::InputKind::Replay) {
        replaySeconds_->setValue(value("replaySeconds").isEmpty()
                ? 10
                : value("replaySeconds").toInt());
        replaySpeed_->setValue(value("replaySpeed").isEmpty()
                ? 100
                : value("replaySpeed").toInt());
        replayLoop_->setChecked(value("loop") == "1");
    } else if (input.kind == core::InputKind::PowerPoint) {
        pptFile_->setText(value("file"));
        pptInterval_->setValue(value("interval").isEmpty() ? 5 : value("interval").toInt());
        pptLoop_->setChecked(value("loop") != "0");
    } else if (input.kind == core::InputKind::VirtualSet) {
        const QString deviceId = value("device");
        for (int row = 0; row < virtualCamera_->count(); ++row) {
            if (virtualCamera_->itemData(row).toString() == deviceId) {
                virtualCamera_->setCurrentIndex(row);
                break;
            }
        }
        virtualBackground_->setText(value("background"));
        virtualScale_->setValue(value("scale").isEmpty() ? 72 : value("scale").toInt());
    } else if (input.kind == core::InputKind::Browser) {
        browserUrl_->setText(value("url"));
        browserWidth_->setValue(value("width").isEmpty() ? 1280 : value("width").toInt());
        browserHeight_->setValue(value("height").isEmpty() ? 720 : value("height").toInt());
    }

    const auto setSpin = [&value](QSpinBox* spin, const char* key, int fallback) {
        bool ok = false;
        const int number = value(key).toInt(&ok);
        spin->setValue(ok ? number : fallback);
    };
    setSpin(fxPanX_, "fxPanX", 0);
    setSpin(fxPanY_, "fxPanY", 0);
    setSpin(fxZoomX_, "fxZoomX", 100);
    setSpin(fxZoomY_, "fxZoomY", 100);
    setSpin(fxRotate_, "fxRotate", 0);
    fxMirror_->setChecked(value("fxMirror") == "1");
    setSpin(fxCropLeft_, "fxCropLeft", 0);
    setSpin(fxCropTop_, "fxCropTop", 0);
    setSpin(fxCropRight_, "fxCropRight", 0);
    setSpin(fxCropBottom_, "fxCropBottom", 0);
    setSpin(fxBorderWidth_, "fxBorderWidth", 0);
    setSpin(fxBorderRadius_, "fxBorderRadius", 0);
    const QColor border(value("fxBorderColor"));
    if (border.isValid()) {
        fxBorderValue_ = border;
    }
    fxBorderColour_->setText(fxBorderValue_.name().toUpper());
    setSpin(fxBrightness_, "fxBrightness", 0);
    setSpin(fxContrast_, "fxContrast", 0);
    setSpin(fxSaturation_, "fxSaturation", 0);
    setSpin(fxHue_, "fxHue", 0);
    setSpin(fxGamma_, "fxGamma", 100);
    setSpin(fxSharpen_, "fxSharpen", 0);
    fxCategory_->setText(value("category"));

    chromaEnabled_->setChecked(value("chromaEnabled") == "1");
    const QColor storedChroma(value("chromaColor"));
    if (storedChroma.isValid()) {
        chromaValue_ = storedChroma;
    }
    QString preset = value("chromaPreset");
    if (preset.isEmpty()) {
        if (chromaValue_.green() > chromaValue_.red() + 60
            && chromaValue_.green() > chromaValue_.blue() + 60) {
            preset = "green";
        } else if (chromaValue_.blue() > chromaValue_.red() + 60
            && chromaValue_.blue() > chromaValue_.green() + 60) {
            preset = "blue";
        } else {
            preset = "custom";
        }
    }
    const int presetIndex = chromaPreset_->findData(preset);
    chromaPreset_->setCurrentIndex(presetIndex < 0 ? 0 : presetIndex);
    chromaSimilarity_->setValue(value("chromaSimilarity").isEmpty()
            ? 35
            : value("chromaSimilarity").toInt());
    chromaSmoothness_->setValue(value("chromaSmoothness").isEmpty()
            ? 18
            : value("chromaSmoothness").toInt());
    chromaSpill_->setValue(value("chromaSpill").isEmpty() ? 60 : value("chromaSpill").toInt());

    const int regionIndex = chromaRegionMode_->findData(value("chromaRegionMode"));
    chromaRegionMode_->setCurrentIndex(regionIndex < 0 ? 0 : regionIndex);
    const auto regionPart = [&value](int index, int fallback) {
        const QStringList parts = value("chromaRegionRect").split(QLatin1Char(','));
        if (parts.size() <= index) {
            return fallback;
        }
        bool ok = false;
        const double parsed = parts.at(index).trimmed().toDouble(&ok);
        return ok ? qRound(parsed * 100.0) : fallback;
    };
    chromaRegionX_->setValue(std::clamp(regionPart(0, 0), 0, 100));
    chromaRegionY_->setValue(std::clamp(regionPart(1, 0), 0, 100));
    chromaRegionW_->setValue(std::clamp(regionPart(2, 100), 0, 100));
    chromaRegionH_->setValue(std::clamp(regionPart(3, 100), 0, 100));
    chromaRegionPoints_->setText(value("chromaRegionPoints"));

    updatePage();
    updateChromaControls();
    updateTitleStyleControls();
}

void AddInputDialog::lockKind(bool locked)
{
    categoryList_->setEnabled(!locked);
}

core::InputDescriptor AddInputDialog::descriptor() const
{
    core::InputDescriptor input;
    input.id = id_.toStdString();
    input.name = name_->text().trimmed().toStdString();
    input.kind = kind_;
    // Keep runtime parameters the dialog does not edit (countdown end time,
    // remaining time and pause state) so opening properties never restarts a
    // live countdown.
    input.params = baseParams_;

    switch (input.kind) {
    case core::InputKind::ScreenCapture:
        input.params["monitor"] = std::to_string(monitor_->currentIndex());
        break;
    case core::InputKind::WindowCapture:
        input.params["window"] = std::to_string(window_->currentData().toULongLong());
        input.params["windowTitle"] = window_->currentText().toStdString();
        break;
    case core::InputKind::Camera:
        input.params["device"] = camera_->currentData().toString().toStdString();
        break;
    case core::InputKind::Image:
    case core::InputKind::MediaFile: {
        input.params["file"] = file_->text().toStdString();
        const bool media = input.kind == core::InputKind::MediaFile;
        input.params["alpha"] = media && alpha_->isChecked() ? "1" : "0";
        input.params["interlaced"] = media && interlaced_->isChecked() ? "1" : "0";
        if (!media) {
            input.params.erase("alpha");
            input.params.erase("interlaced");
        }
        break;
    }
    case core::InputKind::Photos:
        input.params["folder"] = photosFolder_->text().trimmed().toStdString();
        input.params["interval"] = std::to_string(photosInterval_->value());
        input.params["loop"] = photosLoop_->isChecked() ? "1" : "0";
        input.params["shuffle"] = photosShuffle_->isChecked() ? "1" : "0";
        break;
    case core::InputKind::ImageSequence:
        input.params["folder"] = sequenceFolder_->text().trimmed().toStdString();
        input.params["fps"] = std::to_string(sequenceFps_->value());
        input.params["loop"] = sequenceLoop_->isChecked() ? "1" : "0";
        break;
    case core::InputKind::VideoPlaylist: {
        QStringList files;
        for (const QString& line : playlistFiles_->toPlainText().split('\n')) {
            const QString trimmed = line.trimmed();
            if (!trimmed.isEmpty()) {
                files.append(trimmed);
            }
        }
        input.params["files"] = files.join('\n').toStdString();
        input.params["loop"] = playlistLoop_->isChecked() ? "1" : "0";
        input.params["shuffle"] = playlistShuffle_->isChecked() ? "1" : "0";
        break;
    }
    case core::InputKind::VideoDelay:
        input.params["file"] = delayFile_->text().trimmed().toStdString();
        input.params["delaySeconds"] = std::to_string(delaySeconds_->value());
        break;
    case core::InputKind::Dvd:
        input.params["file"] = dvdPath_->text().trimmed().toStdString();
        input.params["loop"] = dvdLoop_->isChecked() ? "1" : "0";
        break;
    case core::InputKind::Ndi:
        input.params["source"] = ndiSource_->currentData().toString().isEmpty()
            ? ndiSource_->currentText().trimmed().toStdString()
            : ndiSource_->currentData().toString().toStdString();
        break;
    case core::InputKind::Stream:
        input.params["url"] = streamUrl_->text().trimmed().toStdString();
        input.params["fps"] = std::to_string(streamFps_->value());
        input.params["loop"] = streamLoop_->isChecked() ? "1" : "0";
        break;
    case core::InputKind::Replay:
        input.params["replaySeconds"] = std::to_string(replaySeconds_->value());
        input.params["replaySpeed"] = std::to_string(replaySpeed_->value());
        input.params["loop"] = replayLoop_->isChecked() ? "1" : "0";
        break;
    case core::InputKind::PowerPoint:
        input.params["file"] = pptFile_->text().trimmed().toStdString();
        input.params["interval"] = std::to_string(pptInterval_->value());
        input.params["loop"] = pptLoop_->isChecked() ? "1" : "0";
        break;
    case core::InputKind::VirtualSet:
        input.params["device"] = virtualCamera_->currentData().toString().toStdString();
        input.params["background"] = virtualBackground_->text().trimmed().toStdString();
        input.params["scale"] = std::to_string(virtualScale_->value());
        break;
    case core::InputKind::Browser:
        input.params["url"] = browserUrl_->text().trimmed().toStdString();
        input.params["width"] = std::to_string(browserWidth_->value());
        input.params["height"] = std::to_string(browserHeight_->value());
        break;
    case core::InputKind::Title:
        input.params["text"] = text_->toPlainText().toStdString();
        input.params["style"] = titleStyle_->currentData().toString().toStdString();
        input.params["subtitle"] = subtitle_->text().trimmed().toStdString();
        input.params["captions"] = captions_->toPlainText().toStdString();
        input.params["tickerSpeed"] = std::to_string(tickerSpeed_->value());
        input.params["size"] = std::to_string(textSize_->value());
        input.params["align"] = align_->currentData().toString().toStdString();
        input.params["color"] = colourValue_.name().toStdString();
        input.params["countdownSeconds"] = std::to_string(countdownSeconds_->value());
        input.params["competition"] = competition_->text().trimmed().toStdString();
        input.params["homeName"] = homeName_->text().trimmed().toStdString();
        input.params["awayName"] = awayName_->text().trimmed().toStdString();
        input.params["scoreHome"] = std::to_string(homeScore_->value());
        input.params["scoreAway"] = std::to_string(awayScore_->value());
        input.params["package"] = packagePath_->text().trimmed().toStdString();
        for (auto it = input.params.begin(); it != input.params.end();) {
            const QString key = QString::fromStdString(it->first);
            if (key.startsWith(QLatin1String(title_params::kTextPrefix))
                || key.startsWith(QLatin1String(title_params::kColourPrefix))
                || key.startsWith(QLatin1String(title_params::kImagePrefix))) {
                it = input.params.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = elementTexts_.constBegin(); it != elementTexts_.constEnd(); ++it) {
            input.params[title_params::textKey(it.key()).toStdString()]
                = it.value().toStdString();
        }
        for (auto it = elementColours_.constBegin(); it != elementColours_.constEnd(); ++it) {
            input.params[title_params::colourKey(it.key()).toStdString()]
                = it.value().name(QColor::HexRgb).toStdString();
        }
        for (auto it = elementImages_.constBegin(); it != elementImages_.constEnd(); ++it) {
            input.params[title_params::imageKey(it.key()).toStdString()]
                = it.value().toStdString();
        }
        break;
    case core::InputKind::Color:
        input.params["color"] = colourValue_.name().toStdString();
        break;
    default:
        input.params["pattern"] = pattern_->currentData().toString().toStdString();
        break;
    }

    input.params["fxPanX"] = std::to_string(fxPanX_->value());
    input.params["fxPanY"] = std::to_string(fxPanY_->value());
    input.params["fxZoomX"] = std::to_string(fxZoomX_->value());
    input.params["fxZoomY"] = std::to_string(fxZoomY_->value());
    input.params["fxRotate"] = std::to_string(fxRotate_->value());
    input.params["fxMirror"] = fxMirror_->isChecked() ? "1" : "0";
    input.params["fxCropLeft"] = std::to_string(fxCropLeft_->value());
    input.params["fxCropTop"] = std::to_string(fxCropTop_->value());
    input.params["fxCropRight"] = std::to_string(fxCropRight_->value());
    input.params["fxCropBottom"] = std::to_string(fxCropBottom_->value());
    input.params["fxBorderWidth"] = std::to_string(fxBorderWidth_->value());
    input.params["fxBorderRadius"] = std::to_string(fxBorderRadius_->value());
    input.params["fxBorderColor"] = fxBorderValue_.name().toStdString();
    input.params["fxBrightness"] = std::to_string(fxBrightness_->value());
    input.params["fxContrast"] = std::to_string(fxContrast_->value());
    input.params["fxSaturation"] = std::to_string(fxSaturation_->value());
    input.params["fxHue"] = std::to_string(fxHue_->value());
    input.params["fxGamma"] = std::to_string(fxGamma_->value());
    input.params["fxSharpen"] = std::to_string(fxSharpen_->value());
    input.params["category"] = fxCategory_->text().trimmed().toStdString();

    if (inputSupportsChromaKey(input.kind)) {
        input.params["chromaEnabled"] = chromaEnabled_->isChecked() ? "1" : "0";
        input.params["chromaPreset"] = chromaPreset_->currentData().toString().toStdString();
        input.params["chromaColor"] = chromaValue_.name().toStdString();
        input.params["chromaSimilarity"] = std::to_string(chromaSimilarity_->value());
        input.params["chromaSmoothness"] = std::to_string(chromaSmoothness_->value());
        input.params["chromaSpill"] = std::to_string(chromaSpill_->value());
        ChromaRegion region;
        const QString mode = chromaRegionMode_->currentData().toString();
        if (mode == QLatin1String("rect")) {
            region.mode = ChromaRegionMode::Rect;
        } else if (mode == QLatin1String("polygon")) {
            region.mode = ChromaRegionMode::Polygon;
        }
        region.rect = QRectF(chromaRegionX_->value() / 100.0, chromaRegionY_->value() / 100.0,
            chromaRegionW_->value() / 100.0, chromaRegionH_->value() / 100.0);
        region.points = chromaRegionPointsFromString(chromaRegionPoints_->text());
        if (region.mode == ChromaRegionMode::Polygon && region.points.isEmpty()) {
            // Keep the operator's intent rather than silently keying the whole
            // frame: an unusable point list falls back to the rectangle.
            region.mode = ChromaRegionMode::Rect;
        }
        writeChromaRegion(region, input.params);
    } else {
        for (const char* key : {"chromaEnabled", "chromaPreset", "chromaColor",
                 "chromaSimilarity", "chromaSmoothness", "chromaSpill",
                 "chromaRegionMode", "chromaRegionRect", "chromaRegionPoints"}) {
            input.params.erase(key);
        }
    }

    input.hasAudio = core::inputKindHasAudio(input.kind);
    return input;
}

} // namespace mixvera::ui