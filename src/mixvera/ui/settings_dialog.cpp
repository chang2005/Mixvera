#include "mixvera/ui/settings_dialog.hpp"

#include "mixvera/ui/media/ndi_runtime.hpp"
#include "mixvera/ui/media/recorder.hpp"
#include "mixvera/ui/media/stream_output.hpp"
#include "mixvera/ui/data_source_dialog.hpp"
#include "mixvera/ui/ptz_dialog.hpp"
#include "mixvera/ui/stream_targets_dialog.hpp"

#include <QAbstractItemView>
#include <QAudioDevice>

#include <cmath>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMediaDevices>
#include <QMessageBox>
#include <QMouseEvent>
#include <QNetworkInterface>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSerialPortInfo>
#include <QSettings>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QSysInfo>
#include <QTableWidget>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>
#include <numeric>

namespace mixvera::ui {

namespace {

QFrame* makeCard(const QString& title, QWidget* parent, QVBoxLayout** body)
{
    auto* card = new QFrame(parent);
    card->setObjectName("settingsCard");
    auto* layout = new QVBoxLayout(card);
    layout->setContentsMargins(14, 12, 14, 14);
    layout->setSpacing(10);
    auto* label = new QLabel(title, card);
    label->setObjectName("cardTitle");
    layout->addWidget(label);
    *body = layout;
    return card;
}

QFormLayout* makeForm()
{
    auto* form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(9);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return form;
}

QLabel* note(const QString& text, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName("settingsPageHint");
    label->setWordWrap(true);
    return label;
}

/// Miniature of the three-pane workspace, painted with the palette of the
/// theme it represents so the card never depends on the active theme.
class ThemePreview final : public QWidget {
public:
    ThemePreview(theme::ThemeId id, QWidget* parent)
        : QWidget(parent)
        , id_(id)
    {
        setFixedSize(168, 86);
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const theme::Palette& p = theme::palette(id_);
        QPainter painter(this);
        painter.fillRect(rect(), QColor(p.window));

        painter.fillRect(QRectF(0, 0, width(), 12), QColor(p.surface));
        painter.fillRect(QRectF(6, 4, 22, 4), QColor(p.accent));
        painter.fillRect(QRectF(width() - 32, 4, 12, 4), QColor(p.surfaceAlt));
        painter.fillRect(QRectF(width() - 16, 4, 10, 4), QColor(p.surfaceAlt));

        painter.fillRect(QRectF(0, 12, 30, height() - 32), QColor(p.surface));
        painter.fillRect(QRectF(4, 19, 22, 4), QColor(p.selection));
        painter.fillRect(QRectF(4, 27, 18, 4), QColor(p.raised));
        painter.fillRect(QRectF(4, 35, 20, 4), QColor(p.raised));

        const QRectF preview(38, 18, 58, 34);
        const QRectF program(104, 18, 58, 34);
        painter.fillRect(preview, QColor(p.monitor));
        painter.fillRect(QRectF(preview.left(), preview.top(), preview.width(), 6),
            QColor(p.preview));
        painter.fillRect(program, QColor(p.monitor));
        painter.fillRect(QRectF(program.left(), program.top(), program.width(), 6),
            QColor(p.program));
        painter.fillRect(QRectF(96, 20, 5, 30), QColor(p.raised));

        painter.fillRect(QRectF(0, height() - 20, width(), 20), QColor(p.surfaceAlt));
        painter.fillRect(QRectF(6, height() - 15, 22, 10), QColor(p.field));
        painter.fillRect(QRectF(32, height() - 15, 22, 10), QColor(p.field));
        painter.fillRect(QRectF(58, height() - 15, 22, 10), QColor(p.accent));

        painter.setPen(QPen(QColor(p.border), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }

private:
    theme::ThemeId id_;
};

class ThemeCard final : public QFrame {
public:
    ThemeCard(theme::ThemeId id, QWidget* parent)
        : QFrame(parent)
    {
        setObjectName("themeCard");
        setCursor(Qt::PointingHandCursor);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(8, 8, 8, 9);
        layout->setSpacing(5);

        auto* preview = new ThemePreview(id, this);
        layout->addWidget(preview, 0, Qt::AlignHCenter);

        auto* name = new QLabel(theme::themeName(id), this);
        name->setObjectName("themeName");
        name->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(name);

        auto* hint = new QLabel(theme::themeDescription(id), this);
        hint->setObjectName("themeHint");
        hint->setWordWrap(true);
        hint->setMinimumHeight(30);
        hint->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(hint);
    }

    std::function<void()> onSelected;

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && onSelected) {
            onSelected();
        }
        QFrame::mousePressEvent(event);
    }
};

QString firstLanAddress()
{
    for (const QNetworkInterface& interface : QNetworkInterface::allInterfaces()) {
        const auto flags = interface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp)
            || !flags.testFlag(QNetworkInterface::IsRunning)
            || flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }
        for (const QNetworkAddressEntry& entry : interface.addressEntries()) {
            const QHostAddress address = entry.ip();
            if (address.protocol() == QAbstractSocket::IPv4Protocol && !address.isLoopback()
                && !address.isLinkLocal()) {
                return address.toString();
            }
        }
    }
    return QStringLiteral("127.0.0.1");
}

QString compilerName()
{
#if defined(__clang__)
    return QStringLiteral("Clang %1").arg(QStringLiteral(__clang_version__));
#elif defined(__GNUC__)
    return QStringLiteral("GCC %1.%2").arg(__GNUC__).arg(__GNUC_MINOR__);
#elif defined(_MSC_VER)
    return QStringLiteral("MSVC %1").arg(_MSC_VER);
#else
    return QStringLiteral("unknown");
#endif
}

} // namespace

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
{
    setObjectName("settingsDialog");
    setWindowTitle(tr("Mixvera Settings"));
    resize(1000, 660);
    setMinimumSize(880, 560);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto* heading = new QWidget(this);
    auto* headingLayout = new QVBoxLayout(heading);
    headingLayout->setContentsMargins(22, 18, 22, 12);
    headingLayout->setSpacing(2);
    auto* title = new QLabel(tr("Settings"), heading);
    title->setObjectName("settingsTitle");
    auto* subtitle = new QLabel(tr("Display, outputs, input handling and shortcuts"), heading);
    subtitle->setObjectName("settingsSubtitle");
    headingLayout->addWidget(title);
    headingLayout->addWidget(subtitle);
    root->addWidget(heading);

    auto* body = new QHBoxLayout;
    body->setContentsMargins(18, 6, 18, 16);
    body->setSpacing(14);

    nav_ = new QListWidget(this);
    nav_->setObjectName("settingsNav");
    nav_->setFixedWidth(178);
    nav_->setFocusPolicy(Qt::NoFocus);
    nav_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pages_ = new QStackedWidget(this);
    pages_->setObjectName("settingsPages");

    const struct {
        QString label;
        QWidget* page;
    } entries[] = {
        {tr("Display"), buildDisplayPage()},
        {tr("Output / I / SRT"), buildVideoPage()},
        {tr("Options"), buildOptionsPage()},
        {tr("Performance"), buildPerformancePage()},
        {tr("Decoders"), buildDecodersPage()},
        {tr("PTZ"), buildPtzPage()},
        {tr("Data Sources"), buildDataSourcePage()},
        {tr("Recording"), buildRecordingPage()},
        {tr("External Output"), buildExternalPage()},
        {tr("Audio"), buildAudioPage()},
        {tr("Audio DSP"), buildAudioDspPage()},
        {tr("Audio Output"), buildAudioOutputPage()},
        {tr("Stream Targets"), buildStreamTargetsPage()},
        {tr("Web Controller"), buildWebControllerPage()},
        {tr("Tally Lights"), buildTallyPage()},
        {tr("Shortcuts"), buildShortcutsPage()},
        {tr("Activators"), buildActivatorsPage()},
        {tr("Scripting"), buildScriptingPage()},
        {tr("Alerts"), buildAlertsPage()},
        {tr("About"), buildAboutPage()},
    };
    for (const auto& entry : entries) {
        nav_->addItem(entry.label);
        pages_->addWidget(entry.page);
    }
    connect(nav_, &QListWidget::currentRowChanged, pages_, &QStackedWidget::setCurrentIndex);
    nav_->setCurrentRow(0);

    body->addWidget(nav_);
    body->addWidget(pages_, 1);
    root->addLayout(body, 1);

    auto* footer = new QFrame(this);
    footer->setObjectName("settingsFooter");
    auto* footerLayout = new QHBoxLayout(footer);
    footerLayout->setContentsMargins(20, 12, 20, 12);
    footerLayout->setSpacing(8);
    auto* version = new QLabel(tr("Mixvera %1").arg(QCoreApplication::applicationVersion()),
        footer);
    version->setObjectName("settingsSubtitle");
    footerLayout->addWidget(version);
    footerLayout->addSpacing(10);

    auto* import = new QPushButton(tr("Import…"), footer);
    import->setObjectName("settingsImport");
    import->setToolTip(tr("Load display, output, recording and shortcut settings from JSON"));
    footerLayout->addWidget(import);
    auto* exportButton = new QPushButton(tr("Export…"), footer);
    exportButton->setObjectName("settingsExport");
    exportButton->setToolTip(tr("Save the current dialog settings to JSON"));
    footerLayout->addWidget(exportButton);
    auto* defaults = new QPushButton(tr("Defaults"), footer);
    defaults->setObjectName("settingsDefaults");
    defaults->setToolTip(tr("Restore the default display, output and shortcut values"));
    footerLayout->addWidget(defaults);

    settingsStatus_ = new QLabel(footer);
    settingsStatus_->setObjectName("settingsStatus");
    footerLayout->addWidget(settingsStatus_);
    footerLayout->addStretch();

    advanced_ = new QCheckBox(tr("Show advanced settings"), footer);
    advanced_->setObjectName("settingsAdvanced");
    footerLayout->addWidget(advanced_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, footer);
    auto* ok = buttons->button(QDialogButtonBox::Ok);
    ok->setObjectName("primaryButton");
    ok->setText(tr("OK"));
    ok->setMinimumWidth(96);
    auto* cancel = buttons->button(QDialogButtonBox::Cancel);
    cancel->setObjectName("ghostButton");
    cancel->setText(tr("Cancel"));
    cancel->setMinimumWidth(96);
    // QDialogButtonBox polishes its standard buttons before the names above
    // exist; re-polish so QPushButton#primaryButton / #ghostButton match.
    for (QPushButton* button : {ok, cancel}) {
        button->style()->unpolish(button);
        button->style()->polish(button);
    }
    footerLayout->addWidget(buttons);
    root->addWidget(footer);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(import, &QPushButton::clicked, this, &SettingsDialog::importSettings);
    connect(exportButton, &QPushButton::clicked, this, &SettingsDialog::exportSettings);
    connect(defaults, &QPushButton::clicked, this, &SettingsDialog::resetDefaults);
    connect(advanced_, &QCheckBox::toggled, this, &SettingsDialog::setAdvancedVisible);

    setAdvancedVisible(false);
    selectTheme(theme_, false);
}

QWidget* SettingsDialog::pageShell(const QString& title, const QString& hint, QWidget* content)
{
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 4, 8, 8);
    layout->setSpacing(6);
    auto* titleLabel = new QLabel(title, page);
    titleLabel->setObjectName("settingsPageTitle");
    layout->addWidget(titleLabel);
    auto* hintLabel = new QLabel(hint, page);
    hintLabel->setObjectName("settingsPageHint");
    hintLabel->setWordWrap(true);
    layout->addWidget(hintLabel);
    layout->addSpacing(4);
    layout->addWidget(content);
    layout->addStretch();

    auto* scroll = new QScrollArea(pages_);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(page);
    return scroll;
}

QWidget* SettingsDialog::buildDisplayPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* themeBody = nullptr;
    auto* themeCard = makeCard(tr("THEME"), content, &themeBody);
    auto* cards = new QHBoxLayout;
    cards->setSpacing(10);
    const theme::ThemeId ids[] = {
        theme::ThemeId::Charcoal, theme::ThemeId::Yami, theme::ThemeId::Daylight,
    };
    for (theme::ThemeId id : ids) {
        auto* card = new ThemeCard(id, themeCard);
        card->onSelected = [this, id] { selectTheme(id, true); };
        themeCards_.push_back({id, card});
        cards->addWidget(card);
    }
    cards->addStretch();
    themeBody->addLayout(cards);
    themeBody->addWidget(note(tr("The theme applies to the running window. Cancel restores "
                                 "the previous theme."),
        themeCard));
    layout->addWidget(themeCard);

    QVBoxLayout* displayBody = nullptr;
    auto* displayCard = makeCard(tr("DISPLAY"), content, &displayBody);
    auto* displayForm = makeForm();
    const theme::Palette& palette = theme::palette(theme_);
    const auto swatch = [displayCard](const QString& colour) {
        auto* label = new QLabel(displayCard);
        label->setFixedSize(58, 22);
        label->setStyleSheet(QStringLiteral("background:%1;border:1px solid #000000;")
                                 .arg(colour));
        return label;
    };
    auto* busRow = new QWidget(displayCard);
    auto* busLayout = new QHBoxLayout(busRow);
    busLayout->setContentsMargins(0, 0, 0, 0);
    busLayout->setSpacing(8);
    previewSwatch_ = swatch(palette.preview);
    programSwatch_ = swatch(palette.program);
    busLayout->addWidget(previewSwatch_);
    busLayout->addWidget(new QLabel(tr("Preview"), busRow));
    busLayout->addSpacing(14);
    busLayout->addWidget(programSwatch_);
    busLayout->addWidget(new QLabel(tr("Program"), busRow));
    busLayout->addStretch();
    displayForm->addRow(tr("Bus colours"), busRow);

    inputSize_ = new QComboBox(displayCard);
    inputSize_->setObjectName("inputSize");
    inputSize_->addItem(tr("208 × 190 (follows the input strip)"));
    inputSize_->setEnabled(false);
    displayForm->addRow(tr("Input size"), inputSize_);
    displayBody->addLayout(displayForm);
    displayBody->addWidget(note(tr("Bus colours follow the active theme. The input tile "
                                   "size is fixed by the workspace layout in this build."),
        displayCard));
    layout->addWidget(displayCard);

    QVBoxLayout* languageBody = nullptr;
    auto* languageCard = makeCard(tr("LANGUAGE"), content, &languageBody);
    auto* languageForm = makeForm();
    language_ = new QComboBox(languageCard);
    language_->addItem(tr("Follow system"), QString());
    language_->addItem(QStringLiteral("简体中文"), QStringLiteral("zh_CN"));
    language_->addItem(QStringLiteral("English"), QStringLiteral("en"));
    languageForm->addRow(tr("Interface language"), language_);
    languageBody->addLayout(languageForm);
    languageBody->addWidget(note(tr("Language changes take effect the next time Mixvera "
                                    "starts."),
        languageCard));
    layout->addWidget(languageCard);

    QVBoxLayout* startupBody = nullptr;
    auto* startupCard = makeCard(tr("STARTUP"), content, &startupBody);
    restoreSession_ = new QCheckBox(tr("Restore the last project on start"), startupCard);
    restoreSession_->setChecked(QSettings().value("ui/restoreSession", true).toBool());
    startupBody->addWidget(restoreSession_);
    startupBody->addWidget(note(tr("Turn this off to start with the bundled welcome project "
                                   "every time."),
        startupCard));
    layout->addWidget(startupCard);

    return pageShell(tr("Display"),
        tr("Theme, bus colours, language and startup behaviour."), content);
}

QWidget* SettingsDialog::buildVideoPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);

    QVBoxLayout* body = nullptr;
    auto* card = makeCard(tr("CANVAS"), content, &body);
    auto* form = makeForm();

    mode_ = new QComboBox(card);
    mode_->setObjectName("canvasMode");
    mode_->addItem(tr("Landscape"), "landscape");
    mode_->addItem(tr("Portrait"), "portrait");
    form->addRow(tr("Display mode"), mode_);

    preset_ = new QComboBox(card);
    preset_->addItem("1920 × 1080 (Full HD)", QSize(1920, 1080));
    preset_->addItem("1280 × 720 (HD)", QSize(1280, 720));
    preset_->addItem("2560 × 1440 (QHD)", QSize(2560, 1440));
    preset_->addItem("3840 × 2160 (4K UHD)", QSize(3840, 2160));
    preset_->addItem("1080 × 1920 (Portrait FHD)", QSize(1080, 1920));
    preset_->addItem("720 × 1280 (Portrait HD)", QSize(720, 1280));
    preset_->addItem("1080 × 1080 (Square)", QSize(1080, 1080));
    form->addRow(tr("Preset"), preset_);

    auto* sizeRow = new QHBoxLayout;
    width_ = new QSpinBox(card);
    width_->setRange(320, 7680);
    width_->setValue(1920);
    height_ = new QSpinBox(card);
    height_->setRange(180, 4320);
    height_->setValue(1080);
    aspect_ = new QLabel(card);
    aspect_->setObjectName("settingsPageHint");
    sizeRow->addWidget(width_);
    sizeRow->addWidget(new QLabel(QStringLiteral("×"), card));
    sizeRow->addWidget(height_);
    sizeRow->addSpacing(8);
    sizeRow->addWidget(aspect_);
    sizeRow->addStretch();
    form->addRow(tr("Resolution"), sizeRow);

    fps_ = new QComboBox(card);
    for (int value : {24, 25, 30, 50, 60}) {
        fps_->addItem(QString::number(value), value);
    }
    fps_->setCurrentIndex(fps_->findData(30));
    form->addRow(tr("Frame rate"), fps_);
    outputSize_ = new QLabel(card);
    outputSize_->setObjectName("aboutValue");
    form->addRow(tr("Output size"), outputSize_);
    body->addLayout(form);
    body->addWidget(note(tr("The canvas size drives the compositor and the recording "
                            "resolution. Portrait and square canvases are supported; "
                            "changes apply when you press OK."),
        card));
    layout->addWidget(card);

    connect(mode_, &QComboBox::currentIndexChanged, this, [this] {
        const bool portrait = mode_->currentData().toString() == "portrait";
        int width = width_->value();
        int height = height_->value();
        if (width == height) {
            // A square canvas has no orientation of its own; expand the other
            // side so switching modes produces a real landscape or portrait.
            if (portrait) {
                height = std::clamp(qRound(width * 16.0 / 9.0), 180, 4320);
            } else {
                width = std::clamp(qRound(height * 16.0 / 9.0), 320, 7680);
            }
        } else if (portrait != (height > width)) {
            std::swap(width, height);
        }
        {
            const QSignalBlocker blockWidth(width_);
            const QSignalBlocker blockHeight(height_);
            width_->setValue(width);
            height_->setValue(height);
        }
        syncPresetFromSize();
        updateAspectLabel();
    });
    connect(preset_, &QComboBox::currentIndexChanged, this, [this] {
        const QSize size = preset_->currentData().toSize();
        if (!size.isValid()) {
            return;
        }
        width_->setValue(size.width());
        height_->setValue(size.height());
    });
    connect(width_, &QSpinBox::valueChanged, this, [this] {
        syncModeFromSize();
        updateAspectLabel();
    });
    connect(height_, &QSpinBox::valueChanged, this, [this] {
        syncModeFromSize();
        updateAspectLabel();
    });
    updateAspectLabel();

    QVBoxLayout* streamBody = nullptr;
    auto* streamCard = makeCard(tr("STREAMING / SRT"), content, &streamBody);
    auto* streamForm = makeForm();
    streamUrl_ = new QLineEdit(streamCard);
    streamUrl_->setPlaceholderText("rtmp://live.example.com/app/streamkey");
    streamForm->addRow(tr("RTMP / SRT URL"), streamUrl_);
    streamKey_ = new QLineEdit(streamCard);
    streamKey_->setEchoMode(QLineEdit::Password);
    streamKey_->setPlaceholderText(tr("Merged into the URL when set"));
    streamForm->addRow(tr("Stream key"), streamKey_);
    streamBody->addLayout(streamForm);
    streamBody->addWidget(note(tr("The URL and key are stored in the project file. Use a "
                                  "dedicated key when the project is shared."),
        streamCard));
    layout->addWidget(streamCard);

    return pageShell(tr("Output / I / SRT"),
        tr("Canvas, frame rate and the live stream destination."), content);
}

QWidget* SettingsDialog::buildAudioPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* deviceBody = nullptr;
    auto* deviceCard = makeCard(tr("INPUT DEVICE"), content, &deviceBody);
    auto* form = makeForm();
    const QAudioDevice device = QMediaDevices::defaultAudioInput();
    auto* name = new QLabel(device.isNull() ? tr("No audio input device")
                                            : device.description(),
        deviceCard);
    name->setWordWrap(true);
    form->addRow(tr("Default input"), name);
    auto* rate = new QLabel(device.isNull() ? QStringLiteral("—")
                                            : tr("%1 Hz · %2 ch")
                                                  .arg(device.preferredFormat().sampleRate())
                                                  .arg(device.preferredFormat().channelCount()),
        deviceCard);
    rate->setObjectName("aboutValue");
    form->addRow(tr("Preferred format"), rate);
    auto* inputs = new QLabel(tr("%1 input(s) available").arg(QMediaDevices::audioInputs().size()),
        deviceCard);
    inputs->setObjectName("aboutValue");
    form->addRow(tr("Devices"), inputs);
    deviceBody->addLayout(form);
    deviceBody->addWidget(note(tr("Every audible input feeds the 48 kHz stereo programme bus. "
                                  "The master meter and the channel meters read that bus, not "
                                  "the device chosen here."),
        deviceCard));
    layout->addWidget(deviceCard);

    QVBoxLayout* mixBody = nullptr;
    auto* mixCard = makeCard(tr("CHANNEL BEHAVIOUR"), content, &mixBody);
    auto* mixForm = makeForm();
    mixForm->addRow(tr("Gain"), note(tr("-60 to +12 dB per input, double-click a fader to reset."),
                            mixCard));
    mixForm->addRow(tr("Mute"), note(tr("Silences the channel and is saved with the project."),
                            mixCard));
    mixForm->addRow(tr("Solo"), note(tr("Monitoring state: dims every channel that is not "
                                        "soloed. Not saved with the project."),
                            mixCard));
    mixBody->addLayout(mixForm);
    layout->addWidget(mixCard);

    QVBoxLayout* limitBody = nullptr;
    auto* limitCard = makeCard(tr("SIGNAL PATH"), content, &limitBody);
    limitBody->addWidget(note(tr("Each input runs high-pass, low-pass, four bands of "
                                 "parametric EQ, a noise gate and a compressor before its pan "
                                 "and fader. Every input then feeds the master bus and any of "
                                 "the five aux buses it is routed to. Open DSP on a mixer strip "
                                 "to edit that chain, and see the Audio DSP page for the buses."),
        limitCard));
    limitBody->addWidget(note(tr("Input audio is taken from the media player tap or the chosen "
                                 "capture device; the engine runs at 48 kHz and the master bus "
                                 "is held below full scale by a limiter."),
        limitCard));
    layout->addWidget(limitCard);

    return pageShell(tr("Audio"),
        tr("Programme bus sources, per-channel gain and where the signal goes next."),
        content);
}

QWidget* SettingsDialog::buildAudioDspPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* chainBody = nullptr;
    auto* chainCard = makeCard(tr("INPUT CHAIN"), content, &chainBody);
    auto* chainForm = makeForm();
    chainForm->addRow(tr("Order"), note(tr("High-pass → low-pass → four parametric EQ bands → "
                                           "noise gate → compressor → pan → fader → bus send. "
                                           "The order is fixed; each stage can be bypassed on its "
                                           "own."),
                                chainCard));
    chainForm->addRow(tr("Filters"), note(tr("High-pass and low-pass are 12 dB/octave. A cutoff of "
                                             "Off disables the stage entirely, so an unused filter "
                                             "costs no CPU."),
                                  chainCard));
    chainForm->addRow(tr("EQ"), note(tr("Four bands, ±18 dB, Q 0.2 to 8. The engine recomputes "
                                        "coefficients only when a parameter actually changes."),
                            chainCard));
    chainBody->addLayout(chainForm);
    chainBody->addWidget(note(tr("Open a channel's DSP editor from the DSP button on its mixer "
                                 "strip. The button stays lit while the chain is active."),
        chainCard));
    layout->addWidget(chainCard);

    QVBoxLayout* dynamicBody = nullptr;
    auto* dynamicCard = makeCard(tr("GATE AND COMPRESSOR"), content, &dynamicBody);
    auto* dynamicForm = makeForm();
    dynamicForm->addRow(tr("Gate"), note(tr("Downward expander. Threshold -80 to 0 dBFS, range 0 to "
                                            "80 dB. Opens within 5 ms of the signal crossing the "
                                            "threshold."),
                                dynamicCard));
    dynamicForm->addRow(tr("Compressor"), note(tr("Soft knee of 6 dB. Threshold -60 to 0 dBFS, ratio "
                                                  "1:1 to 20:1, make-up 0 to 24 dB. Gain reduction "
                                                  "is shown on the channel strip."),
                                      dynamicCard));
    dynamicBody->addLayout(dynamicForm);
    layout->addWidget(dynamicCard);

    QVBoxLayout* busBody = nullptr;
    auto* busCard = makeCard(tr("BUSES"), content, &busBody);
    auto* busForm = makeForm();
    busForm->addRow(tr("Count"), note(tr("Six buses: the master programme bus and AUX 1–5. An input "
                                         "can feed any combination of them from the PGM / AUX "
                                         "routing row on its strip."),
                              busCard));
    busForm->addRow(tr("Sends"), note(tr("Every send is post-fader and, for the AUX buses, before "
                                         "the master fader. Each AUX has its own level and mute in "
                                         "the send rack."),
                              busCard));
    busForm->addRow(tr("Limiter"), note(tr("The master bus runs a zero-latency feedback peak limiter "
                                           "at -0.5 dBFS. There is no look-ahead: look-ahead would "
                                           "delay the mix against the picture, so the limiter "
                                           "reacts on the sample that overshoots rather than "
                                           "before it."),
                             busCard));
    busBody->addLayout(busForm);
    layout->addWidget(busCard);

    QVBoxLayout* recBody = nullptr;
    auto* recCard = makeCard(tr("RECORDING SOURCE"), content, &recBody);
    auto* recForm = makeForm();
    recordingBus_ = new QComboBox(recCard);
    recordingBus_->setObjectName("recordingBus");
    for (int index = 0; index < core::kAudioBusCount; ++index) {
        recordingBus_->addItem(QString::fromLatin1(core::audioBusName(
                                   static_cast<core::AudioBus>(index))),
            index);
    }
    recordingBus_->setToolTip(tr("Which bus the recorder and the streamer carry."));
    recForm->addRow(tr("Bus"), recordingBus_);
    recBody->addLayout(recForm);
    recBody->addWidget(note(tr("The recorder and the streamer each open their own feed on the "
                               "chosen bus, so stopping one does not interrupt the other."),
        recCard));
    layout->addWidget(recCard);

    return pageShell(tr("Audio DSP"),
        tr("Per-input processing, the six buses and the bus the recorder takes."), content);
}

QWidget* SettingsDialog::buildRecordingPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* recordBody = nullptr;
    auto* recordCard = makeCard(tr("RECORDING"), content, &recordBody);
    auto* recordForm = makeForm();
    auto* directoryRow = new QHBoxLayout;
    recordingDirectory_ = new QLineEdit(recordCard);
    recordingDirectory_->setPlaceholderText(tr("recordings"));
    auto* browse = new QPushButton(tr("Browse…"), recordCard);
    directoryRow->addWidget(recordingDirectory_, 1);
    directoryRow->addWidget(browse);
    recordForm->addRow(tr("Folder"), directoryRow);

    recordingContainer_ = new QComboBox(recordCard);
    recordingContainer_->addItem(tr("MP4 (H.264)"), "mp4");
    recordingContainer_->addItem(tr("Matroska (H.264)"), "mkv");
    recordForm->addRow(tr("Container"), recordingContainer_);

    recordingBitrate_ = new QSpinBox(recordCard);
    recordingBitrate_->setRange(500, 100000);
    recordingBitrate_->setSingleStep(500);
    recordingBitrate_->setValue(6000);
    recordingBitrate_->setSuffix(" kbps");
    recordForm->addRow(tr("Video Bitrate"), recordingBitrate_);
    if (auto* label = recordForm->labelForField(recordingBitrate_)) {
        addAdvanced(label);
    }
    addAdvanced(recordingBitrate_);

    recordingFragmented_ = new QCheckBox(tr("Fault tolerant MP4 (survives an unclean stop)"),
        recordCard);
    recordForm->addRow(QString(), recordingFragmented_);
    addAdvanced(recordingFragmented_);
    connect(recordingContainer_, &QComboBox::currentIndexChanged, this, [this] {
        recordingFragmented_->setEnabled(
            recordingContainer_->currentData().toString() == "mp4");
    });
    recordBody->addLayout(recordForm);

    const QString ffmpeg = Recorder::ffmpegPath();
    auto* ffmpegLabel = new QLabel(ffmpeg.isEmpty()
            ? tr("ffmpeg not found — recording and streaming are disabled")
            : tr("ffmpeg: %1").arg(ffmpeg),
        recordCard);
    ffmpegLabel->setObjectName(ffmpeg.isEmpty() ? "settingsPageHint" : "aboutValue");
    ffmpegLabel->setWordWrap(true);
    recordBody->addWidget(ffmpegLabel);
    recordBody->addWidget(note(tr("Recordings are H.264 at the canvas resolution and frame "
                                  "rate. Turn on advanced settings to change the bitrate or "
                                  "use a fault tolerant MP4."),
        recordCard));
    layout->addWidget(recordCard);

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString directory = QFileDialog::getExistingDirectory(this,
            tr("Recording Folder"), recordingDirectory_->text());
        if (!directory.isEmpty()) {
            recordingDirectory_->setText(directory);
        }
    });

    return pageShell(tr("Recording"),
        tr("Where recordings land and how the H.264 file is written."), content);
}

QWidget* SettingsDialog::buildExternalPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* externalBody = nullptr;
    auto* externalCard = makeCard(tr("EXTERNAL OUTPUT"), content, &externalBody);
    auto* externalForm = makeForm();
    externalScreen_ = new QComboBox(externalCard);
    externalScreen_->addItem(tr("Auto (second display)"), -1);
    const auto screens = QGuiApplication::screens();
    for (int index = 0; index < screens.size(); ++index) {
        externalScreen_->addItem(tr("Display %1 · %2×%3")
                                     .arg(index + 1)
                                     .arg(screens[index]->geometry().width())
                                     .arg(screens[index]->geometry().height()),
            index);
    }
    externalForm->addRow(tr("Screen"), externalScreen_);
    externalAlwaysOnTop_ = new QCheckBox(tr("Always on top"), externalCard);
    externalForm->addRow(QString(), externalAlwaysOnTop_);
    addAdvanced(externalAlwaysOnTop_);
    externalHideCursor_ = new QCheckBox(tr("Hide the cursor"), externalCard);
    externalHideCursor_->setChecked(true);
    externalForm->addRow(QString(), externalHideCursor_);
    addAdvanced(externalHideCursor_);
    externalBody->addLayout(externalForm);
    externalBody->addWidget(note(tr("The External button opens a borderless fullscreen "
                                    "program feed on the chosen display. Use Output → External "
                                    "Output, or press Ctrl+E."),
        externalCard));
    layout->addWidget(externalCard);

    return pageShell(tr("External Output"),
        tr("Fullscreen program feed for a second display or projector."), content);
}

QWidget* SettingsDialog::buildOptionsPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* inputBody = nullptr;
    auto* inputCard = makeCard(tr("INPUT DEFAULTS"), content, &inputBody);
    auto* form = makeForm();
    defaultAlpha_ = new QCheckBox(tr("Treat new video files as having an alpha channel"),
        inputCard);
    form->addRow(QString(), defaultAlpha_);
    defaultInterlaced_ = new QCheckBox(tr("Treat new video files as interlaced"), inputCard);
    form->addRow(QString(), defaultInterlaced_);
    autoAddToScene_ = new QCheckBox(tr("Add new inputs to the selected scene"), inputCard);
    form->addRow(QString(), autoAddToScene_);
    autoPreviewOnAdd_ = new QCheckBox(tr("Send new inputs to Preview"), inputCard);
    form->addRow(QString(), autoPreviewOnAdd_);
    inputBody->addLayout(form);
    inputBody->addWidget(note(tr("These defaults apply to the Add Input dialog and to new "
                                  "media files. Existing inputs keep their own settings."),
        inputCard));
    layout->addWidget(inputCard);

    QVBoxLayout* workspaceBody = nullptr;
    auto* workspaceCard = makeCard(tr("WORKSPACE"), content, &workspaceBody);
    auto* workspaceForm = makeForm();
    workspaceForm->addRow(tr("PlayList"),
        note(tr("The PlayList button edits durations and starts the automatic rundown."),
            workspaceCard));
    workspaceForm->addRow(tr("MultiCorder"),
        note(tr("Record several inputs at once to separate MP4 files from the footer."),
            workspaceCard));
    workspaceBody->addLayout(workspaceForm);
    layout->addWidget(workspaceCard);

    return pageShell(tr("Options"),
        tr("Defaults for new inputs and the workspace tools that act on them."), content);
}

QWidget* SettingsDialog::buildPerformancePage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* renderBody = nullptr;
    auto* renderCard = makeCard(tr("RENDERING"), content, &renderBody);
    auto* form = makeForm();
    previewFps_ = new QComboBox(renderCard);
    previewFps_->addItem(tr("Follow project frame rate"), 0);
    for (int fps : {15, 20, 24, 25, 30, 50, 60}) {
        previewFps_->addItem(tr("%1 fps").arg(fps), fps);
    }
    form->addRow(tr("Preview refresh"), previewFps_);
    thumbnailFps_ = new QSpinBox(renderCard);
    thumbnailFps_->setRange(1, 30);
    thumbnailFps_->setValue(5);
    thumbnailFps_->setSuffix(" fps");
    form->addRow(tr("Thumbnails"), thumbnailFps_);
    renderBody->addLayout(form);
    renderBody->addWidget(note(tr("Lower preview and thumbnail rates reduce CPU load on large "
                                  "shows. Program output always runs at the project frame rate."),
        renderCard));
    layout->addWidget(renderCard);

    return pageShell(tr("Performance"),
        tr("Throttle previews and thumbnails without touching the programme output."), content);
}

QWidget* SettingsDialog::buildDecodersPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* decoderBody = nullptr;
    auto* decoderCard = makeCard(tr("FFMPEG DECODERS"), content, &decoderBody);
    auto* form = makeForm();
    decoderHwAccel_ = new QComboBox(decoderCard);
    decoderHwAccel_->addItem(tr("Automatic (software decode)"), "auto");
    decoderHwAccel_->addItem(tr("Software only"), "none");
    decoderHwAccel_->addItem(tr("D3D11VA"), "d3d11va");
    decoderHwAccel_->addItem(tr("CUDA"), "cuda");
    decoderHwAccel_->addItem(tr("DXVA2"), "dxva2");
    decoderHwAccel_->addItem(tr("Intel Quick Sync"), "qsv");
    form->addRow(tr("Hardware acceleration"), decoderHwAccel_);
    decoderBody->addLayout(form);
    const QString ffmpeg = Recorder::ffmpegPath();
    auto* ffmpegLabel = new QLabel(ffmpeg.isEmpty()
            ? tr("ffmpeg not found — Stream, DVD and MultiCorder are disabled")
            : tr("ffmpeg: %1").arg(ffmpeg),
        decoderCard);
    ffmpegLabel->setObjectName(ffmpeg.isEmpty() ? "settingsPageHint" : "aboutValue");
    ffmpegLabel->setWordWrap(true);
    decoderBody->addWidget(ffmpegLabel);
    decoderBody->addWidget(note(tr("Hardware acceleration applies to ffmpeg-backed inputs: "
                                   "Stream / SRT, DVD and their decoder restarts."),
        decoderCard));
    layout->addWidget(decoderCard);

    QVBoxLayout* runtimeBody = nullptr;
    auto* runtimeCard = makeCard(tr("NDI RUNTIME"), content, &runtimeBody);
    QString runtimePath;
    const bool ndi = ndiRuntimeAvailable(&runtimePath);
    auto* ndiState = new QLabel(ndi ? tr("Installed: %1").arg(runtimePath)
                                    : tr("Not installed — NDI inputs show a placeholder"),
        runtimeCard);
    ndiState->setObjectName(ndi ? "aboutValue" : "settingsPageHint");
    ndiState->setWordWrap(true);
    runtimeBody->addWidget(ndiState);
    runtimeBody->addWidget(note(tr("Mixvera loads the NDI 5/6 runtime from the standard NDI "
                                   "Runtime installation or MIXVERA_NDI_RUNTIME. It never "
                                   "bundles or redistributes the runtime."),
        runtimeCard));
    layout->addWidget(runtimeCard);

    return pageShell(tr("Decoders"),
        tr("Choose the ffmpeg decoder and inspect optional runtime dependencies."), content);
}

QWidget* SettingsDialog::buildAudioOutputPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* deviceBody = nullptr;
    auto* deviceCard = makeCard(tr("DEVICES"), content, &deviceBody);
    auto* form = makeForm();
    audioInputDevice_ = new QComboBox(deviceCard);
    audioInputDevice_->addItem(tr("System default input"), QString());
    for (const QAudioDevice& device : QMediaDevices::audioInputs()) {
        audioInputDevice_->addItem(device.description(), QString::fromUtf8(device.id()));
    }
    form->addRow(tr("Meter input"), audioInputDevice_);
    audioOutputDevice_ = new QComboBox(deviceCard);
    audioOutputDevice_->addItem(tr("System default output"), QString());
    for (const QAudioDevice& device : QMediaDevices::audioOutputs()) {
        audioOutputDevice_->addItem(device.description(), QString::fromUtf8(device.id()));
    }
    form->addRow(tr("Monitor output"), audioOutputDevice_);
    audioMonitor_ = new QCheckBox(tr("Monitor the programme mix on this output"), deviceCard);
    form->addRow(QString(), audioMonitor_);
    audioMonitorVolume_ = new QSpinBox(deviceCard);
    audioMonitorVolume_->setRange(0, 100);
    audioMonitorVolume_->setValue(100);
    audioMonitorVolume_->setSuffix(" %");
    form->addRow(tr("Monitor level"), audioMonitorVolume_);
    deviceBody->addLayout(form);
    deviceBody->addWidget(note(tr("Monitoring plays the programme mix on the chosen output. Use "
                                  "headphones to avoid feedback."),
        deviceCard));
    layout->addWidget(deviceCard);

    QVBoxLayout* masterBody = nullptr;
    auto* masterCard = makeCard(tr("PROGRAMME BUS"), content, &masterBody);
    auto* masterForm = makeForm();
    auto* gainRow = new QWidget(masterCard);
    auto* gainLayout = new QHBoxLayout(gainRow);
    gainLayout->setContentsMargins(0, 0, 0, 0);
    gainLayout->setSpacing(8);
    masterGain_ = new QSlider(Qt::Horizontal, gainRow);
    masterGain_->setRange(-60, 12);
    masterGain_->setPageStep(3);
    masterGain_->setValue(0);
    masterGain_->setToolTip(tr("Master gain applied to the summed programme mix"));
    auto* gainValue = new QLabel(QStringLiteral("0 dB"), gainRow);
    gainValue->setObjectName("aboutValue");
    gainValue->setMinimumWidth(52);
    gainValue->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    gainLayout->addWidget(masterGain_, 1);
    gainLayout->addWidget(gainValue);
    connect(masterGain_, &QSlider::valueChanged, this, [gainValue](int value) {
        gainValue->setText(value <= -60 ? QStringLiteral("-∞ dB")
                                        : QString("%1 dB").arg(value));
    });
    masterForm->addRow(tr("Master gain"), gainRow);
    masterMute_ = new QCheckBox(tr("Mute the programme mix"), masterCard);
    masterForm->addRow(QString(), masterMute_);
    recordAudio_ = new QCheckBox(tr("Include the mix in recordings and streams"), masterCard);
    recordAudio_->setChecked(true);
    masterForm->addRow(QString(), recordAudio_);
    masterBody->addLayout(masterForm);
    masterBody->addWidget(note(tr("Every audible input is summed at 48 kHz stereo. Gain, mute "
                                  "and solo on the mixer apply to this bus, and ffmpeg records "
                                  "it next to the video."),
        masterCard));
    layout->addWidget(masterCard);

    return pageShell(tr("Audio Output"),
        tr("Programme bus, recording audio and an optional monitoring output."), content);
}

QWidget* SettingsDialog::buildStreamTargetsPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* targetBody = nullptr;
    auto* targetCard = makeCard(tr("DESTINATIONS"), content, &targetBody);
    streamSummary_ = new QLabel(targetCard);
    streamSummary_->setObjectName("aboutValue");
    streamSummary_->setWordWrap(true);
    streamSummary_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    targetBody->addWidget(streamSummary_);

    auto* editRow = new QWidget(targetCard);
    auto* editLayout = new QHBoxLayout(editRow);
    editLayout->setContentsMargins(0, 0, 0, 0);
    editLayout->setSpacing(8);
    streamEdit_ = new QPushButton(tr("Edit Stream Targets…"), editRow);
    streamEdit_->setObjectName("editStreamTargets");
    streamEdit_->setCursor(Qt::PointingHandCursor);
    editLayout->addWidget(streamEdit_);
    editLayout->addStretch(1);
    targetBody->addWidget(editRow);

    targetBody->addWidget(note(tr("Each enabled destination gets its own encoder and frame "
                                  "queue, so a slow or dropping platform never stalls the "
                                  "others. The first target also feeds the legacy URL and key "
                                  "above."),
        targetCard));
    layout->addWidget(targetCard);

    QVBoxLayout* matrixBody = nullptr;
    auto* matrixCard = makeCard(tr("PROTOCOL × CODEC"), content, &matrixBody);
    matrixBody->addWidget(note(tr("H.264 works on RTMP, SRT, UDP, RTP and RTSP. HEVC is allowed "
                                  "on SRT, UDP and RTP, and over RTMP only when the platform "
                                  "accepts enhanced RTMP — that path is best effort."),
        matrixCard));
    matrixBody->addWidget(note(tr("Encoders are probed once per session. A hardware encoder that "
                                  "cannot open falls back through the candidate list to "
                                  "libx264, and the fallback is reported in the status bar."),
        matrixCard));
    layout->addWidget(matrixCard);

    layout->addStretch(1);

    connect(streamEdit_, &QPushButton::clicked, this, [this] {
        StreamTargetsDialog dialog(streamTargets_, fps_->currentData().toInt(), this);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        streamTargets_ = dialog.targets();
        updateStreamSummary();
    });

    updateStreamSummary();
    return pageShell(tr("Stream Targets"),
        tr("Every destination Mixvera pushes to while streaming, with its own size, frame "
           "rate, bitrate, encoder and audio bus."),
        content);
}

QWidget* SettingsDialog::buildWebControllerPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* webBody = nullptr;
    auto* webCard = makeCard(tr("HTTP REMOTE"), content, &webBody);
    auto* form = makeForm();
    webEnabled_ = new QCheckBox(tr("Enable the web controller"), webCard);
    form->addRow(QString(), webEnabled_);
    webPort_ = new QSpinBox(webCard);
    webPort_->setRange(1024, 65535);
    webPort_->setValue(8089);
    form->addRow(tr("Port"), webPort_);
    webAllowLan_ = new QCheckBox(tr("Allow other computers on the LAN"), webCard);
    form->addRow(QString(), webAllowLan_);
    auto* tokenRow = new QWidget(webCard);
    auto* tokenLayout = new QHBoxLayout(tokenRow);
    tokenLayout->setContentsMargins(0, 0, 0, 0);
    webToken_ = new QLineEdit(tokenRow);
    webToken_->setPlaceholderText(tr("Optional access token"));
    auto* generate = new QPushButton(tr("Generate"), tokenRow);
    tokenLayout->addWidget(webToken_, 1);
    tokenLayout->addWidget(generate);
    form->addRow(tr("Token"), tokenRow);
    webBody->addLayout(form);
    auto* address = new QLabel(webCard);
    address->setObjectName("aboutValue");
    address->setTextInteractionFlags(Qt::TextSelectableByMouse);
    const auto updateAddress = [this, address] {
        const QString host = webAllowLan_->isChecked() ? firstLanAddress()
                                                       : QStringLiteral("127.0.0.1");
        address->setText(tr("Remote: http://%1:%2/?token=…").arg(host).arg(webPort_->value()));
    };
    connect(webPort_, &QSpinBox::valueChanged, this, updateAddress);
    connect(webAllowLan_, &QCheckBox::toggled, this, updateAddress);
    updateAddress();
    webBody->addWidget(address);
    webBody->addWidget(note(tr("The remote exposes /api/status, /api/cut, /api/auto, "
                               "/api/input/<name>, /api/transition/<name>, /api/snapshot, "
                               "/api/alert and a touch friendly control page. Send the token as "
                               "?token=… or Authorization: Bearer … when one is set."),
        webCard));
    connect(generate, &QPushButton::clicked, this, [this] {
        webToken_->setText(QUuid::createUuid().toString(QUuid::WithoutBraces));
    });
    layout->addWidget(webCard);

    return pageShell(tr("Web Controller"),
        tr("Browser based switching and status for phones, tablets and second screens."), content);
}

QWidget* SettingsDialog::buildTallyPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* tallyBody = nullptr;
    auto* tallyCard = makeCard(tr("TALLY OUTPUT"), content, &tallyBody);
    auto* form = makeForm();
    tallyEnabled_ = new QCheckBox(tr("Send tally changes"), tallyCard);
    form->addRow(QString(), tallyEnabled_);
    tallyProtocol_ = new QComboBox(tallyCard);
    tallyProtocol_->addItem(tr("UDP"), "udp");
    tallyProtocol_->addItem(tr("TCP"), "tcp");
    tallyProtocol_->addItem(tr("Serial port"), "serial");
    form->addRow(tr("Protocol"), tallyProtocol_);
    tallyHost_ = new QLineEdit(tallyCard);
    tallyHost_->setText(QStringLiteral("127.0.0.1"));
    form->addRow(tr("Host"), tallyHost_);
    tallyPort_ = new QSpinBox(tallyCard);
    tallyPort_->setRange(1, 65535);
    tallyPort_->setValue(9000);
    form->addRow(tr("Port"), tallyPort_);
    tallySerialPort_ = new QComboBox(tallyCard);
    for (const QSerialPortInfo& port : QSerialPortInfo::availablePorts()) {
        tallySerialPort_->addItem(tr("%1 — %2").arg(port.portName(), port.description()),
            port.portName());
    }
    if (tallySerialPort_->count() == 0) {
        tallySerialPort_->addItem(tr("No serial ports found"), QString());
    }
    form->addRow(tr("Serial port"), tallySerialPort_);
    tallyBaud_ = new QComboBox(tallyCard);
    for (int baud : {9600, 19200, 38400, 57600, 115200}) {
        tallyBaud_->addItem(QString::number(baud), baud);
    }
    form->addRow(tr("Baud"), tallyBaud_);
    tallyBody->addLayout(form);
    auto* test = new QPushButton(tr("Send Test Tally"), tallyCard);
    tallyBody->addWidget(test, 0, Qt::AlignLeft);
    tallyBody->addWidget(note(tr("Messages are newline terminated: PROGRAM <input>, PREVIEW "
                                  "<input>, CLEAR. MIDI and GPI tally hardware are not part of "
                                  "this build."),
        tallyCard));
    connect(test, &QPushButton::clicked, this, [this] {
        emit tallyTestRequested(QStringLiteral("PROGRAM 1\nPREVIEW 2\nCLEAR"));
    });
    connect(tallyProtocol_, &QComboBox::currentIndexChanged, this, [this] {
        const bool serial = tallyProtocol_->currentData().toString() == "serial";
        tallyHost_->setEnabled(!serial);
        tallyPort_->setEnabled(!serial);
        tallySerialPort_->setEnabled(serial);
        tallyBaud_->setEnabled(serial);
    });
    layout->addWidget(tallyCard);

    return pageShell(tr("Tally Lights"),
        tr("Drive network or serial tally lamps from the program and preview buses."), content);
}

void SettingsDialog::addActivatorRow(const ActivatorRule& rule)
{
    if (!activatorTable_) {
        return;
    }
    const int row = activatorTable_->rowCount();
    activatorTable_->insertRow(row);
    auto* enabled = new QCheckBox(activatorTable_);
    enabled->setChecked(rule.enabled);
    activatorTable_->setCellWidget(row, 0, enabled);
    auto* event = new QComboBox(activatorTable_);
    for (const char* value : {"program.changed", "preview.changed", "input.added",
             "recording.started", "recording.stopped", "streaming.started",
             "streaming.stopped", "replay.started", "alert.shown"}) {
        event->addItem(QString::fromLatin1(value), QString::fromLatin1(value));
    }
    int eventIndex = event->findData(rule.event);
    if (eventIndex < 0) {
        event->addItem(rule.event, rule.event);
        eventIndex = event->count() - 1;
    }
    event->setCurrentIndex(eventIndex);
    activatorTable_->setCellWidget(row, 1, event);
    auto* trigger = new QLineEdit(rule.triggerInput, activatorTable_);
    trigger->setPlaceholderText(tr("Any input"));
    activatorTable_->setCellWidget(row, 2, trigger);
    auto* action = new QComboBox(activatorTable_);
    for (const char* value : {"snapshot", "cut", "auto", "overlayOn", "overlayOff",
             "startRecording", "stopRecording", "startStreaming", "stopStreaming", "replay",
             "showAlert"}) {
        action->addItem(QString::fromLatin1(value), QString::fromLatin1(value));
    }
    int actionIndex = action->findData(rule.action);
    if (actionIndex < 0) {
        action->addItem(rule.action, rule.action);
        actionIndex = action->count() - 1;
    }
    action->setCurrentIndex(actionIndex);
    activatorTable_->setCellWidget(row, 3, action);
    auto* target = new QLineEdit(rule.targetInput, activatorTable_);
    target->setPlaceholderText(tr("Input name"));
    activatorTable_->setCellWidget(row, 4, target);
    auto* layer = new QSpinBox(activatorTable_);
    layer->setRange(1, 4);
    layer->setValue(rule.layer);
    activatorTable_->setCellWidget(row, 5, layer);
}

QWidget* SettingsDialog::buildActivatorsPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* body = nullptr;
    auto* card = makeCard(tr("RULES"), content, &body);
    activatorTable_ = new QTableWidget(card);
    activatorTable_->setObjectName("activatorTable");
    activatorTable_->setColumnCount(6);
    activatorTable_->setHorizontalHeaderLabels({tr("On"), tr("Event"), tr("Trigger input"),
        tr("Action"), tr("Target input"), tr("Layer")});
    activatorTable_->verticalHeader()->setVisible(false);
    activatorTable_->horizontalHeader()->setStretchLastSection(false);
    activatorTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    activatorTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    activatorTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    activatorTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    activatorTable_->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    activatorTable_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    activatorTable_->setMinimumHeight(220);
    body->addWidget(activatorTable_);
    auto* buttons = new QHBoxLayout;
    auto* add = new QPushButton(tr("Add Rule"), card);
    auto* remove = new QPushButton(tr("Remove"), card);
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addStretch();
    body->addLayout(buttons);
    body->addWidget(note(tr("Rules run after the event fires. Cut / Auto / Overlay actions "
                             "target inputs by name; Snapshot writes to the recording folder."),
        card));
    connect(add, &QPushButton::clicked, this, [this] {
        ActivatorRule rule;
        addActivatorRow(rule);
    });
    connect(remove, &QPushButton::clicked, this, [this] {
        const int row = activatorTable_->currentRow();
        if (row >= 0) {
            activatorTable_->removeRow(row);
        }
    });
    layout->addWidget(card);

    return pageShell(tr("Activators"),
        tr("Event driven actions that fire switcher commands automatically."), content);
}

QWidget* SettingsDialog::buildScriptingPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* body = nullptr;
    auto* card = makeCard(tr("JAVASCRIPT"), content, &body);
    scriptText_ = new QPlainTextEdit(card);
    scriptText_->setObjectName("scriptEditor");
    scriptText_->setMinimumHeight(280);
    QFont mono(QStringLiteral("Consolas"));
    mono.setStyleHint(QFont::Monospace);
    mono.setPixelSize(12);
    scriptText_->setFont(mono);
    body->addWidget(scriptText_);
    auto* buttons = new QHBoxLayout;
    auto* run = new QPushButton(tr("Run Script"), card);
    auto* reset = new QPushButton(tr("Reset Example"), card);
    buttons->addWidget(run);
    buttons->addWidget(reset);
    buttons->addStretch();
    body->addLayout(buttons);
    body->addWidget(note(tr("API: mixvera.cut(name), auto(name), preview(name), setTitle(name, "
                             "text), overlay(name, layer, on), snapshot(), startRecording(), "
                             "stopRecording(), startStreaming(), stopStreaming(), alert(text), "
                             "log(message). Inputs can be addressed by name or id."),
        card));
    connect(run, &QPushButton::clicked, this, [this] {
        emit scriptRunRequested(scriptText_->toPlainText());
    });
    connect(reset, &QPushButton::clicked, this, [this] {
        scriptText_->setPlainText(defaultScriptText());
    });
    layout->addWidget(card);

    return pageShell(tr("Scripting"),
        tr("Run JavaScript against the live switcher without restarting the show."), content);
}

QWidget* SettingsDialog::buildAlertsPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* body = nullptr;
    auto* card = makeCard(tr("ALERT TICKER"), content, &body);
    auto* form = makeForm();
    alertText_ = new QLineEdit(card);
    alertText_->setPlaceholderText(tr("Message shown across the programme output"));
    form->addRow(tr("Text"), alertText_);
    alertDuration_ = new QSpinBox(card);
    alertDuration_->setRange(1000, 120000);
    alertDuration_->setSingleStep(1000);
    alertDuration_->setValue(8000);
    alertDuration_->setSuffix(" ms");
    form->addRow(tr("Duration"), alertDuration_);
    alertLayer_ = new QSpinBox(card);
    alertLayer_->setRange(1, 4);
    alertLayer_->setValue(4);
    form->addRow(tr("Overlay layer"), alertLayer_);
    alertColour_ = new QPushButton(card);
    form->addRow(tr("Accent"), alertColour_);
    body->addLayout(form);
    auto* test = new QPushButton(tr("Show Test Alert"), card);
    body->addWidget(test, 0, Qt::AlignLeft);
    body->addWidget(note(tr("Alerts draw over the programme bus for the chosen duration and "
                             "can also be fired from Scripting, Activators or the web remote."),
        card));
    const auto updateColour = [this] {
        alertColour_->setText(alertColourValue_.name().toUpper());
        alertColour_->setStyleSheet(
            QStringLiteral("border-left:6px solid %1;").arg(alertColourValue_.name()));
    };
    alertColourValue_ = QColor("#ffcc33");
    updateColour();
    connect(alertColour_, &QPushButton::clicked, this, [this, updateColour] {
        const QColor colour = QColorDialog::getColor(alertColourValue_, this, tr("Alert Colour"));
        if (colour.isValid()) {
            alertColourValue_ = colour;
            updateColour();
        }
    });
    connect(test, &QPushButton::clicked, this, [this] {
        emit alertTestRequested(alertText_->text().isEmpty() ? tr("Mixvera alert")
                                                             : alertText_->text(),
            alertDuration_->value(), alertLayer_->value(), alertColourValue_);
    });
    layout->addWidget(card);

    return pageShell(tr("Alerts"),
        tr("Emergency and social messages drawn as a programme overlay."), content);
}

QWidget* SettingsDialog::buildShortcutsPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* body = nullptr;
    auto* card = makeCard(tr("KEYBOARD"), content, &body);

    shortcutFinder_ = new QKeySequenceEdit(card);
    shortcutFinder_->setObjectName("shortcutFinder");
    shortcutFinder_->setMaximumWidth(260);
    auto* findRow = new QHBoxLayout;
    findRow->addWidget(new QLabel(tr("Find a shortcut"), card));
    findRow->addWidget(shortcutFinder_);
    findRow->addStretch();
    body->addLayout(findRow);

    shortcutTable_ = new QTableWidget(card);
    shortcutTable_->setObjectName("shortcutTable");
    shortcutTable_->setColumnCount(2);
    shortcutTable_->setHorizontalHeaderLabels({tr("Action"), tr("Shortcut")});
    shortcutTable_->verticalHeader()->setVisible(false);
    shortcutTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    shortcutTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    shortcutTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    shortcutTable_->setAlternatingRowColors(true);
    shortcutTable_->setMinimumHeight(260);
    shortcutTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    shortcutTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    shortcutTable_->setColumnWidth(1, 220);
    body->addWidget(shortcutTable_);

    auto* reset = new QPushButton(tr("Reset to Defaults"), card);
    reset->setObjectName("ghostButton");
    auto* resetRow = new QHBoxLayout;
    resetRow->addWidget(reset);
    resetRow->addStretch();
    body->addLayout(resetRow);
    body->addWidget(note(tr("Changes apply when you press OK. Each key combination can only "
                            "be assigned to one action."),
        card));
    layout->addWidget(card);

    QVBoxLayout* mouseBody = nullptr;
    auto* mouseCard = makeCard(tr("MOUSE"), content, &mouseBody);
    auto* mouseForm = makeForm();
    mouseForm->addRow(tr("T-Bar"), note(tr("Drag past halfway to finish a transition, release "
                                           "before halfway to return to preview."),
                                 mouseCard));
    mouseForm->addRow(tr("Fader"), note(tr("Double-click a channel fader to reset it to 0 dB."),
                                 mouseCard));
    mouseForm->addRow(tr("Input tile"), note(tr("Double-click opens input properties; right-click "
                                                "shows preview, cut, scene and remove."),
                                 mouseCard));
    mouseBody->addLayout(mouseForm);
    layout->addWidget(mouseCard);

    connect(reset, &QPushButton::clicked, this, [this] {
        for (std::size_t index = 0; index < shortcutEdits_.size(); ++index) {
            shortcutEdits_[index]->setKeySequence(shortcutBindings_[index].defaultKey);
        }
    });
    connect(shortcutFinder_, &QKeySequenceEdit::keySequenceChanged, this,
        [this](const QKeySequence& sequence) {
            if (sequence.isEmpty()) {
                shortcutTable_->clearSelection();
                return;
            }
            for (std::size_t index = 0; index < shortcutEdits_.size(); ++index) {
                if (shortcutEdits_[index]->keySequence() == sequence) {
                    shortcutTable_->selectRow(static_cast<int>(index));
                    shortcutTable_->scrollToItem(
                        shortcutTable_->item(static_cast<int>(index), 0));
                    return;
                }
            }
            shortcutTable_->clearSelection();
        });

    return pageShell(tr("Shortcuts"), tr("Edit the keyboard bindings used by the workspace."),
        content);
}

void SettingsDialog::setShortcuts(const std::vector<ShortcutBinding>& bindings)
{
    shortcutBindings_ = bindings;
    shortcutEdits_.clear();
    shortcutTable_->setRowCount(0);

    for (std::size_t index = 0; index < shortcutBindings_.size(); ++index) {
        const auto& binding = shortcutBindings_[index];
        shortcutTable_->insertRow(static_cast<int>(index));
        auto* label = new QTableWidgetItem(binding.label);
        label->setData(Qt::UserRole, binding.action);
        label->setToolTip(binding.action);
        shortcutTable_->setItem(static_cast<int>(index), 0, label);

        auto* edit = new QKeySequenceEdit(binding.key, shortcutTable_);
        edit->setObjectName(QStringLiteral("shortcutEdit_") + binding.action);
        shortcutEdits_.push_back(edit);
        shortcutTable_->setCellWidget(static_cast<int>(index), 1, edit);
    }
}

std::vector<ShortcutBinding> SettingsDialog::shortcuts() const
{
    std::vector<ShortcutBinding> result = shortcutBindings_;
    for (std::size_t index = 0; index < result.size() && index < shortcutEdits_.size();
         ++index) {
        result[index].key = shortcutEdits_[index]->keySequence();
    }
    return result;
}

void SettingsDialog::setAppSettings(const AppSettings& settings)
{
    defaultAlpha_->setChecked(settings.defaultAlpha);
    defaultInterlaced_->setChecked(settings.defaultInterlaced);
    autoAddToScene_->setChecked(settings.autoAddToScene);
    autoPreviewOnAdd_->setChecked(settings.autoPreviewOnAdd);

    int previewIndex = previewFps_->findData(settings.previewFps);
    if (previewIndex < 0) {
        previewFps_->addItem(tr("%1 fps").arg(settings.previewFps), settings.previewFps);
        previewIndex = previewFps_->count() - 1;
    }
    previewFps_->setCurrentIndex(previewIndex);
    thumbnailFps_->setValue(settings.thumbnailFps);
    int decoderIndex = decoderHwAccel_->findData(settings.decoderHwAccel);
    if (decoderIndex < 0) {
        decoderIndex = 0;
    }
    decoderHwAccel_->setCurrentIndex(decoderIndex);

    const auto selectDevice = [this](QComboBox* box, const QString& id) {
        int index = box->findData(id);
        if (index < 0 && !id.isEmpty()) {
            box->addItem(tr("Unavailable: %1").arg(id), id);
            index = box->count() - 1;
        }
        box->setCurrentIndex(index < 0 ? 0 : index);
    };
    selectDevice(audioInputDevice_, settings.audioInputDevice);
    selectDevice(audioOutputDevice_, settings.audioOutputDevice);
    audioMonitor_->setChecked(settings.audioMonitor);
    audioMonitorVolume_->setValue(settings.audioMonitorVolume);
    masterGain_->setValue(static_cast<int>(std::lround(settings.masterGainDb)));
    masterMute_->setChecked(settings.masterMuted);
    recordAudio_->setChecked(settings.recordAudio);

    webEnabled_->setChecked(settings.webControllerEnabled);
    webPort_->setValue(settings.webControllerPort);
    webAllowLan_->setChecked(settings.webControllerAllowLan);
    webToken_->setText(settings.webControllerToken);

    tallyEnabled_->setChecked(settings.tallyEnabled);
    int protocolIndex = tallyProtocol_->findData(settings.tallyProtocol);
    tallyProtocol_->setCurrentIndex(protocolIndex < 0 ? 0 : protocolIndex);
    tallyHost_->setText(settings.tallyHost);
    tallyPort_->setValue(settings.tallyPort);
    int serialIndex = tallySerialPort_->findData(settings.tallySerialPort);
    if (serialIndex < 0 && !settings.tallySerialPort.isEmpty()) {
        tallySerialPort_->addItem(settings.tallySerialPort, settings.tallySerialPort);
        serialIndex = tallySerialPort_->count() - 1;
    }
    if (serialIndex >= 0) {
        tallySerialPort_->setCurrentIndex(serialIndex);
    }
    int baudIndex = tallyBaud_->findData(settings.tallyBaud);
    if (baudIndex < 0) {
        tallyBaud_->addItem(QString::number(settings.tallyBaud), settings.tallyBaud);
        baudIndex = tallyBaud_->count() - 1;
    }
    tallyBaud_->setCurrentIndex(baudIndex);

    activatorTable_->setRowCount(0);
    for (const ActivatorRule& rule : settings.activators) {
        addActivatorRow(rule);
    }

    scriptText_->setPlainText(settings.scriptText.isEmpty() ? defaultScriptText()
                                                            : settings.scriptText);
    alertText_->setText(settings.alertText);
    alertDuration_->setValue(settings.alertDurationMs);
    alertLayer_->setValue(settings.alertLayer);
    alertColourValue_ = QColor(settings.alertColor);
    if (!alertColourValue_.isValid()) {
        alertColourValue_ = QColor("#ffcc33");
    }
    alertColour_->setText(alertColourValue_.name().toUpper());
    alertColour_->setStyleSheet(
        QStringLiteral("border-left:6px solid %1;").arg(alertColourValue_.name()));
}

AppSettings SettingsDialog::appSettings() const
{
    AppSettings settings;
    settings.defaultAlpha = defaultAlpha_->isChecked();
    settings.defaultInterlaced = defaultInterlaced_->isChecked();
    settings.autoAddToScene = autoAddToScene_->isChecked();
    settings.autoPreviewOnAdd = autoPreviewOnAdd_->isChecked();
    settings.previewFps = previewFps_->currentData().toInt();
    settings.thumbnailFps = thumbnailFps_->value();
    settings.decoderHwAccel = decoderHwAccel_->currentData().toString();
    settings.audioInputDevice = audioInputDevice_->currentData().toString();
    settings.audioOutputDevice = audioOutputDevice_->currentData().toString();
    settings.audioMonitor = audioMonitor_->isChecked();
    settings.audioMonitorVolume = audioMonitorVolume_->value();
    settings.masterGainDb = static_cast<float>(masterGain_->value());
    settings.masterMuted = masterMute_->isChecked();
    settings.recordAudio = recordAudio_->isChecked();

    settings.webControllerEnabled = webEnabled_->isChecked();
    settings.webControllerPort = webPort_->value();
    settings.webControllerAllowLan = webAllowLan_->isChecked();
    settings.webControllerToken = webToken_->text().trimmed();

    settings.tallyEnabled = tallyEnabled_->isChecked();
    settings.tallyProtocol = tallyProtocol_->currentData().toString();
    settings.tallyHost = tallyHost_->text().trimmed();
    settings.tallyPort = tallyPort_->value();
    settings.tallySerialPort = tallySerialPort_->currentData().toString();
    settings.tallyBaud = tallyBaud_->currentData().toInt();

    for (int row = 0; row < activatorTable_->rowCount(); ++row) {
        auto* enabled = qobject_cast<QCheckBox*>(activatorTable_->cellWidget(row, 0));
        auto* event = qobject_cast<QComboBox*>(activatorTable_->cellWidget(row, 1));
        auto* trigger = qobject_cast<QLineEdit*>(activatorTable_->cellWidget(row, 2));
        auto* action = qobject_cast<QComboBox*>(activatorTable_->cellWidget(row, 3));
        auto* target = qobject_cast<QLineEdit*>(activatorTable_->cellWidget(row, 4));
        auto* layer = qobject_cast<QSpinBox*>(activatorTable_->cellWidget(row, 5));
        if (!event || !action) {
            continue;
        }
        ActivatorRule rule;
        rule.enabled = !enabled || enabled->isChecked();
        rule.event = event->currentData().toString();
        rule.triggerInput = trigger ? trigger->text().trimmed() : QString();
        rule.action = action->currentData().toString();
        rule.targetInput = target ? target->text().trimmed() : QString();
        rule.layer = layer ? layer->value() : 1;
        settings.activators.append(rule);
    }

    settings.scriptText = scriptText_->toPlainText();
    settings.alertText = alertText_->text();
    settings.alertDurationMs = alertDuration_->value();
    settings.alertLayer = alertLayer_->value();
    settings.alertColor = alertColourValue_.name();
    return settings;
}

void SettingsDialog::accept()
{
    QHash<QString, QString> owners;
    for (const auto& binding : shortcuts()) {
        if (binding.key.isEmpty()) {
            continue;
        }
        const QString portable = binding.key.toString(QKeySequence::PortableText);
        const auto it = owners.constFind(portable);
        if (it != owners.constEnd()) {
            QMessageBox::warning(this, tr("Shortcut Conflict"),
                tr("%1 and %2 are both assigned to %3.")
                    .arg(it.value(), binding.label, portable));
            return;
        }
        owners.insert(portable, binding.label);
    }
    QDialog::accept();
}

QWidget* SettingsDialog::buildAboutPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* aboutBody = nullptr;
    auto* aboutCard = makeCard(tr("MIXVERA"), content, &aboutBody);
    auto* headline = new QLabel(tr("Live production switcher"), aboutCard);
    headline->setObjectName("settingsPageTitle");
    aboutBody->addWidget(headline);
    aboutBody->addWidget(note(tr("Scene compositing, capture inputs, CUT / AUTO / T-Bar "
                                 "transitions, a broadcast style workspace and ffmpeg recording, "
                                 "built with Qt 6 Widgets."),
        aboutCard));

    auto* grid = new QGridLayout;
    grid->setHorizontalSpacing(18);
    grid->setVerticalSpacing(6);
    grid->setColumnStretch(1, 1);
    int row = 0;
    const auto add = [&](const QString& key, const QString& value) {
        auto* keyLabel = new QLabel(key, aboutCard);
        keyLabel->setObjectName("aboutKey");
        auto* valueLabel = new QLabel(value, aboutCard);
        valueLabel->setObjectName("aboutValue");
        valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        grid->addWidget(keyLabel, row, 0, Qt::AlignLeft | Qt::AlignTop);
        grid->addWidget(valueLabel, row, 1);
        ++row;
    };
    add(tr("Version"), QCoreApplication::applicationVersion());
    add(tr("Qt"), QString::fromLatin1(qVersion()));
    add(tr("Compiler"), compilerName());
    add(tr("Platform"), QSysInfo::prettyProductName());
    add(tr("Project file"), QDir(QStandardPaths::writableLocation(
                                     QStandardPaths::AppDataLocation))
                                .filePath("project.json"));
    add(tr("Licence"), tr("Third-party notices ship with the source tree"));
    aboutBody->addLayout(grid);
    layout->addWidget(aboutCard);

    QVBoxLayout* creditBody = nullptr;
    auto* creditCard = makeCard(tr("DESIGN NOTES"), content, &creditBody);
    creditBody->addWidget(note(tr("The workspace keeps the conventions of professional "
                                  "production switchers: preview on the left, program "
                                  "on the right, a vertical transition cluster, an input bar, a "
                                  "dockable mixer and category based settings. All code, icons "
                                  "and resources are original."),
        creditCard));
    layout->addWidget(creditCard);

    return pageShell(tr("About"), tr("Build information and design provenance."), content);
}

void SettingsDialog::selectTheme(theme::ThemeId id, bool notify)
{
    theme_ = id;
    if (previewSwatch_ && programSwatch_) {
        const theme::Palette& palette = theme::palette(id);
        previewSwatch_->setStyleSheet(
            QStringLiteral("background:%1;border:1px solid #000000;").arg(palette.preview));
        programSwatch_->setStyleSheet(
            QStringLiteral("background:%1;border:1px solid #000000;").arg(palette.program));
    }
    for (auto& [cardId, card] : themeCards_) {
        const bool selected = cardId == id;
        if (card->property("selected").toBool() != selected) {
            card->setProperty("selected", selected);
            card->style()->unpolish(card);
            card->style()->polish(card);
            card->update();
        }
    }
    if (notify) {
        emit themePreviewRequested(id);
    }
}

void SettingsDialog::updateAspectLabel()
{
    if (!aspect_) {
        return;
    }
    const int divisor = std::gcd(width_->value(), height_->value());
    if (divisor <= 0) {
        aspect_->clear();
        return;
    }
    aspect_->setText(tr("%1:%2").arg(width_->value() / divisor).arg(height_->value() / divisor));
    if (outputSize_) {
        outputSize_->setText(tr("%1 × %2 · %3:%4")
                .arg(width_->value())
                .arg(height_->value())
                .arg(width_->value() / divisor)
                .arg(height_->value() / divisor));
    }
}

void SettingsDialog::syncModeFromSize()
{
    if (!mode_) {
        return;
    }
    const bool portrait = height_->value() > width_->value();
    const QSignalBlocker blocker(mode_);
    mode_->setCurrentIndex(mode_->findData(portrait ? "portrait" : "landscape"));
}

void SettingsDialog::syncPresetFromSize()
{
    if (!preset_) {
        return;
    }
    const QSize size(width_->value(), height_->value());
    const QSignalBlocker blocker(preset_);
    for (int row = 0; row < preset_->count(); ++row) {
        if (preset_->itemData(row).toSize() == size) {
            preset_->setCurrentIndex(row);
            return;
        }
    }
    preset_->setCurrentIndex(-1);
}

void SettingsDialog::addAdvanced(QWidget* widget)
{
    if (widget) {
        advancedWidgets_.push_back(widget);
    }
}

void SettingsDialog::setAdvancedVisible(bool visible)
{
    for (QWidget* widget : advancedWidgets_) {
        widget->setVisible(visible);
    }
}

void SettingsDialog::exportSettings()
{
    const QString start = QDir(QStandardPaths::writableLocation(
                                   QStandardPaths::DocumentsLocation))
                              .filePath("mixvera-settings.json");
    const QString path = QFileDialog::getSaveFileName(this, tr("Export Settings"), start,
        tr("JSON settings (*.json)"));
    if (path.isEmpty()) {
        return;
    }

    QJsonObject canvas;
    canvas.insert("width", width_->value());
    canvas.insert("height", height_->value());
    canvas.insert("fps", fps_->currentData().toInt());

    QJsonObject recording;
    recording.insert("directory", recordingDirectory_->text().trimmed());
    recording.insert("container", recordingContainer_->currentData().toString());
    recording.insert("bitrateKbps", recordingBitrate_->value());
    recording.insert("fragmented", recordingFragmented_->isChecked());

    QJsonObject external;
    external.insert("screen", externalScreen_->currentData().toInt());
    external.insert("alwaysOnTop", externalAlwaysOnTop_->isChecked());
    external.insert("hideCursor", externalHideCursor_->isChecked());

    QJsonObject stream;
    stream.insert("url", streamUrl_->text().trimmed());
    stream.insert("key", streamKey_->text().trimmed());

    QJsonArray shortcuts;
    for (std::size_t index = 0; index < shortcutEdits_.size(); ++index) {
        QJsonObject entry;
        entry.insert("action", shortcutBindings_[index].action);
        entry.insert("key",
            shortcutEdits_[index]->keySequence().toString(QKeySequence::PortableText));
        shortcuts.append(entry);
    }

    QJsonObject root;
    root.insert("theme", theme::themeKey(theme_));
    root.insert("language", language_->currentData().toString());
    root.insert("restoreSession", restoreSession_->isChecked());
    root.insert("canvas", canvas);
    root.insert("recording", recording);
    root.insert("external", external);
    root.insert("stream", stream);
    root.insert("shortcuts", shortcuts);
    root.insert("app", appSettings().toJson());

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Export Settings"),
            tr("Could not write %1.").arg(path));
        return;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (settingsStatus_) {
        settingsStatus_->setText(tr("Exported %1").arg(QFileInfo(path).fileName()));
    }
}

void SettingsDialog::importSettings()
{
    const QString start = QDir(QStandardPaths::writableLocation(
                                   QStandardPaths::DocumentsLocation))
                              .filePath("mixvera-settings.json");
    const QString path = QFileDialog::getOpenFileName(this, tr("Import Settings"), start,
        tr("JSON settings (*.json)"));
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("Import Settings"),
            tr("Could not read %1.").arg(path));
        return;
    }
    QJsonParseError error{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        QMessageBox::warning(this, tr("Import Settings"),
            tr("%1 is not a Mixvera settings file.").arg(QFileInfo(path).fileName()));
        return;
    }
    const QJsonObject root = document.object();

    selectTheme(theme::themeFromKey(root.value("theme").toString()), true);
    setLanguage(root.value("language").toString());
    restoreSession_->setChecked(root.value("restoreSession").toBool(true));

    const QJsonObject canvas = root.value("canvas").toObject();
    if (!canvas.isEmpty()) {
        width_->setValue(canvas.value("width").toInt(width_->value()));
        height_->setValue(canvas.value("height").toInt(height_->value()));
        syncModeFromSize();
        syncPresetFromSize();
        const int fpsIndex = fps_->findData(canvas.value("fps").toInt(fps_->currentData().toInt()));
        if (fpsIndex >= 0) {
            fps_->setCurrentIndex(fpsIndex);
        }
        updateAspectLabel();
    }

    if (root.value("app").isObject()) {
        AppSettings imported;
        imported.fromJson(root.value("app").toObject());
        setAppSettings(imported);
    }

    const QJsonObject recording = root.value("recording").toObject();
    if (!recording.isEmpty()) {
        recordingDirectory_->setText(recording.value("directory").toString());
        const int container = recordingContainer_->findData(
            recording.value("container").toString());
        if (container >= 0) {
            recordingContainer_->setCurrentIndex(container);
        }
        recordingBitrate_->setValue(recording.value("bitrateKbps").toInt(
            recordingBitrate_->value()));
        recordingFragmented_->setChecked(recording.value("fragmented").toBool(false));
    }

    const QJsonObject external = root.value("external").toObject();
    if (!external.isEmpty()) {
        const int screen = externalScreen_->findData(external.value("screen").toInt(-1));
        externalScreen_->setCurrentIndex(screen < 0 ? 0 : screen);
        externalAlwaysOnTop_->setChecked(external.value("alwaysOnTop").toBool(false));
        externalHideCursor_->setChecked(external.value("hideCursor").toBool(true));
    }

    const QJsonObject stream = root.value("stream").toObject();
    if (!stream.isEmpty()) {
        streamUrl_->setText(stream.value("url").toString());
        streamKey_->setText(stream.value("key").toString());
    }

    QHash<QString, int> shortcutIndex;
    for (std::size_t index = 0; index < shortcutBindings_.size(); ++index) {
        shortcutIndex.insert(shortcutBindings_[index].action, static_cast<int>(index));
    }
    for (const QJsonValue& value : root.value("shortcuts").toArray()) {
        const QJsonObject entry = value.toObject();
        const int index = shortcutIndex.value(entry.value("action").toString(), -1);
        if (index >= 0 && index < static_cast<int>(shortcutEdits_.size())) {
            shortcutEdits_[static_cast<std::size_t>(index)]->setKeySequence(
                QKeySequence::fromString(entry.value("key").toString(),
                    QKeySequence::PortableText));
        }
    }

    if (settingsStatus_) {
        settingsStatus_->setText(tr("Imported %1").arg(QFileInfo(path).fileName()));
    }
}

void SettingsDialog::resetDefaults()
{
    selectTheme(theme::ThemeId::Charcoal, true);
    setLanguage(QString());
    restoreSession_->setChecked(true);
    setValues(1920, 1080, 30, QStringLiteral("recordings"), QString(), QString(),
        6000, QStringLiteral("mp4"), false);
    setExternalOutput(-1, false, true);
    for (std::size_t index = 0; index < shortcutEdits_.size(); ++index) {
        shortcutEdits_[index]->setKeySequence(shortcutBindings_[index].defaultKey);
    }
    if (settingsStatus_) {
        settingsStatus_->setText(tr("Defaults restored"));
    }
}

theme::ThemeId SettingsDialog::theme() const
{
    return theme_;
}

void SettingsDialog::setTheme(theme::ThemeId id)
{
    selectTheme(id, false);
}

void SettingsDialog::setValues(int width, int height, int fps,
    const QString& recordingDirectory, const QString& streamUrl, const QString& streamKey,
    int recordingBitrateKbps, const QString& recordingContainer, bool recordingFragmented)
{
    width_->setValue(width);
    height_->setValue(height);
    syncModeFromSize();
    syncPresetFromSize();
    const int index = fps_->findData(fps);
    fps_->setCurrentIndex(index < 0 ? fps_->findData(30) : index);
    recordingDirectory_->setText(recordingDirectory);
    const int containerIndex = recordingContainer_->findData(recordingContainer);
    recordingContainer_->setCurrentIndex(containerIndex < 0 ? 0 : containerIndex);
    recordingBitrate_->setValue(recordingBitrateKbps);
    recordingFragmented_->setChecked(recordingFragmented);
    recordingFragmented_->setEnabled(recordingContainer_->currentData().toString() == "mp4");
    streamUrl_->setText(streamUrl);
    streamKey_->setText(streamKey);
    updateAspectLabel();
}

int SettingsDialog::canvasWidth() const { return width_->value(); }
int SettingsDialog::canvasHeight() const { return height_->value(); }
int SettingsDialog::fps() const { return fps_->currentData().toInt(); }
QString SettingsDialog::recordingDirectory() const { return recordingDirectory_->text().trimmed(); }
int SettingsDialog::recordingBitrateKbps() const { return recordingBitrate_->value(); }
QString SettingsDialog::recordingContainer() const
{
    return recordingContainer_->currentData().toString();
}
bool SettingsDialog::recordingFragmented() const { return recordingFragmented_->isChecked(); }

void SettingsDialog::setRecordingBus(core::AudioBus bus)
{
    const int index = std::clamp(static_cast<int>(bus), 0, core::kAudioBusCount - 1);
    recordingBus_->setCurrentIndex(recordingBus_->findData(index));
}

core::AudioBus SettingsDialog::recordingBus() const
{
    return static_cast<core::AudioBus>(
        std::clamp(recordingBus_->currentData().toInt(), 0, core::kAudioBusCount - 1));
}

QString SettingsDialog::streamUrl() const
{
    return streamUrl_->text().trimmed();
}

QString SettingsDialog::streamKey() const { return streamKey_->text().trimmed(); }

QWidget* SettingsDialog::buildPtzPage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* cameraBody = nullptr;
    auto* cameraCard = makeCard(tr("VISCA OVER IP"), content, &cameraBody);
    ptzSummary_ = new QLabel(cameraCard);
    ptzSummary_->setObjectName("aboutValue");
    ptzSummary_->setWordWrap(true);
    ptzSummary_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    cameraBody->addWidget(ptzSummary_);

    auto* row = new QWidget(cameraCard);
    auto* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(8);
    ptzOpen_ = new QPushButton(tr("Open PTZ Controls…"), row);
    ptzOpen_->setObjectName("openPtz");
    ptzOpen_->setCursor(Qt::PointingHandCursor);
    rowLayout->addWidget(ptzOpen_);
    rowLayout->addStretch(1);
    cameraBody->addWidget(row);
    cameraBody->addWidget(note(tr("Mixvera drives PTZ cameras over VISCA over IP on UDP 52381. "
                                  "ONVIF, vendor SDKs and serial VISCA are not used, so the "
                                  "camera must have its network control enabled."),
        cameraCard));
    layout->addWidget(cameraCard);

    QVBoxLayout* presetBody = nullptr;
    auto* presetCard = makeCard(tr("PRESETS"), content, &presetBody);
    presetCard;
    presetBody->addWidget(note(tr("Six positions are stored in the project. Shift-click a preset "
                                  "button in the control window to store the camera's current "
                                  "position there, or click to recall it."),
        presetCard));
    layout->addWidget(presetCard);
    layout->addStretch(1);

    connect(ptzOpen_, &QPushButton::clicked, this, [this] {
        // Without a live service the dialog still opens on a local one, so the
        // settings window alone can be used to check a camera's address.
        core::EventBus localBus;
        services::PtzService local(localBus, nullptr);
        local.setCamera(ptz_);
        services::PtzService& service = ptzService_ ? *ptzService_ : local;
        if (ptzService_) {
            ptzService_->setCamera(ptz_);
        }
        PtzDialog dialog(&service, this);
        dialog.exec();
        // The dialog edits the camera live, so the page only has to refresh its
        // summary afterwards.
        ptz_ = dialog.camera();
        updatePtzSummary();
    });

    updatePtzSummary();
    return pageShell(tr("PTZ"),
        tr("The camera the PTZ controls drive, and the positions stored with this project."),
        content);
}

QWidget* SettingsDialog::buildDataSourcePage()
{
    auto* content = new QWidget;
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    QVBoxLayout* sourceBody = nullptr;
    auto* sourceCard = makeCard(tr("NAMED VALUES"), content, &sourceBody);
    dataSourceSummary_ = new QLabel(sourceCard);
    dataSourceSummary_->setObjectName("aboutValue");
    dataSourceSummary_->setWordWrap(true);
    dataSourceSummary_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    sourceBody->addWidget(dataSourceSummary_);

    auto* row = new QWidget(sourceCard);
    auto* rowLayout = new QHBoxLayout(row);
    rowLayout->setContentsMargins(0, 0, 0, 0);
    rowLayout->setSpacing(8);
    dataSourceEdit_ = new QPushButton(tr("Edit Data Sources…"), row);
    dataSourceEdit_->setObjectName("editDataSources");
    dataSourceEdit_->setCursor(Qt::PointingHandCursor);
    rowLayout->addWidget(dataSourceEdit_);
    rowLayout->addStretch(1);
    sourceBody->addWidget(row);
    sourceBody->addWidget(note(tr("A title writes {{name}} in its text and Mixvera replaces it "
                                  "with the source's current value. A file, an HTTP GET or a "
                                  "literal can all feed a name; a failed fetch keeps the last "
                                  "good value and marks it stale."),
        sourceCard));
    layout->addWidget(sourceCard);
    layout->addStretch(1);

    connect(dataSourceEdit_, &QPushButton::clicked, this, [this] {
        DataSourceDialog dialog(dataSources_, dataSourceService_, this);
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        dataSources_ = dialog.sources();
        if (dataSourceService_) {
            dataSourceService_->setSources(dataSources_);
        }
        updateDataSourceSummary();
    });

    updateDataSourceSummary();
    return pageShell(tr("Data Sources"),
        tr("Named values that titles can bind, refreshed from a file, a URL or a literal."),
        content);
}

void SettingsDialog::setServices(services::PtzService* ptz,
    services::DataSourceService* dataSources)
{
    ptzService_ = ptz;
    dataSourceService_ = dataSources;
}

void SettingsDialog::setPtzCamera(const core::PtzCamera& camera)
{
    ptz_ = camera;
    if (ptzService_) {
        ptzService_->setCamera(camera);
    }
    updatePtzSummary();
}

void SettingsDialog::setDataSources(const std::vector<core::DataSource>& sources)
{
    dataSources_ = sources;
    if (dataSourceService_) {
        dataSourceService_->setSources(sources);
    }
    updateDataSourceSummary();
}

void SettingsDialog::updatePtzSummary()
{
    if (!ptzSummary_) {
        return;
    }
    if (ptz_.address.empty()) {
        ptzSummary_->setText(tr("No camera configured. Open the PTZ controls to enter an "
                                "address."));
        return;
    }
    ptzSummary_->setText(tr("%1 — %2:%3, pan speed %4, tilt speed %5, zoom speed %6")
            .arg(QString::fromStdString(ptz_.name), QString::fromStdString(ptz_.address))
            .arg(ptz_.port)
            .arg(ptz_.panSpeed)
            .arg(ptz_.tiltSpeed)
            .arg(ptz_.zoomSpeed));
}

void SettingsDialog::updateDataSourceSummary()
{
    if (!dataSourceSummary_) {
        return;
    }
    if (dataSources_.empty()) {
        dataSourceSummary_->setText(tr("No data sources. A title's {{name}} placeholders stay "
                                       "as written until a source with that name exists."));
        return;
    }
    QStringList names;
    for (const auto& source : dataSources_) {
        names << QStringLiteral("{{%1}}").arg(QString::fromStdString(source.name));
    }
    dataSourceSummary_->setText(tr("%n source(s): ", nullptr, static_cast<int>(dataSources_.size()))
        + names.join(", "));
}

void SettingsDialog::setStreamTargets(const std::vector<core::ProjectStreamTarget>& targets)
{
    streamTargets_ = targets;
    updateStreamSummary();
}

std::vector<core::ProjectStreamTarget> SettingsDialog::streamTargets() const
{
    return streamTargets_;
}

void SettingsDialog::updateStreamSummary()
{
    if (streamSummary_ == nullptr) {
        return;
    }
    QStringList lines;
    int enabled = 0;
    for (const core::ProjectStreamTarget& target : streamTargets_) {
        if (!target.enabled) {
            continue;
        }
        ++enabled;
        const QString url = QString::fromStdString(target.url);
        const StreamProtocol detected = streamProtocol(url);
        const QString protocol = url.isEmpty()
            ? tr("no URL")
            : detected == StreamProtocol::Other ? tr("Unknown")
                                                : streamProtocolName(detected);
        const QString codec = QString::fromStdString(target.codec).toUpper();
        const QString size = target.scaleHeight > 0 ? QString("%1p").arg(target.scaleHeight)
                                                    : tr("canvas");
        const QString encoder = QString::fromStdString(target.encoder);
        lines << tr("%1 — %2, %3, %4, %5 kbps, %6%7")
                     .arg(QString::fromStdString(target.name), protocol, codec, size)
                     .arg(target.bitrateKbps)
                     .arg(encoder.isEmpty() || encoder == "auto" ? tr("automatic") : encoder,
                         target.enhancedRtmp && codec == "HEVC" ? tr(" (enhanced RTMP)")
                                                                : QString());
    }
    if (lines.isEmpty()) {
        streamSummary_->setText(tr("No destinations enabled. Streaming pushes to the URL on "
                                   "the Output / I / SRT page only."));
    } else {
        streamSummary_->setText(
            tr("%n destination(s) enabled:", nullptr, enabled) + "\n" + lines.join("\n"));
    }
}

void SettingsDialog::setExternalOutput(int screenIndex, bool alwaysOnTop, bool hideCursor)
{
    const int index = externalScreen_->findData(screenIndex);
    externalScreen_->setCurrentIndex(index < 0 ? 0 : index);
    externalAlwaysOnTop_->setChecked(alwaysOnTop);
    externalHideCursor_->setChecked(hideCursor);
}

int SettingsDialog::externalScreen() const { return externalScreen_->currentData().toInt(); }
bool SettingsDialog::externalAlwaysOnTop() const { return externalAlwaysOnTop_->isChecked(); }
bool SettingsDialog::externalHideCursor() const { return externalHideCursor_->isChecked(); }

QString SettingsDialog::language() const
{
    return language_ ? language_->currentData().toString() : QString();
}

void SettingsDialog::setLanguage(const QString& code)
{
    if (!language_) {
        return;
    }
    if (code.isEmpty()) {
        language_->setCurrentIndex(0);
        return;
    }
    const int index = language_->findData(code);
    if (index >= 0) {
        language_->setCurrentIndex(index);
    }
}

bool SettingsDialog::restoreSession() const
{
    return restoreSession_ && restoreSession_->isChecked();
}

} // namespace mixvera::ui
