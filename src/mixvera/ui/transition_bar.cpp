#include "mixvera/ui/transition_bar.hpp"

#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

#include <cmath>

namespace mixvera::ui {

namespace {

QLabel* label(const QString& text, const char* objectName, QWidget* parent)
{
    auto* widget = new QLabel(text, parent);
    widget->setObjectName(QString::fromLatin1(objectName));
    return widget;
}

} // namespace

TransitionBar::TransitionBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName("transitionBar");
    setFixedWidth(164);
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(7, 7, 7, 7);
    root->setSpacing(4);

    liveName_ = label(QString(), "controlLabel", this);
    liveName_->setWordWrap(true);
    liveName_->setAlignment(Qt::AlignCenter);
    liveName_->setMinimumHeight(28);
    root->addWidget(liveName_);

    quickPlay_ = new QPushButton(tr("Quick Play"), this);
    quickPlay_->setObjectName("quickPlayButton");
    quickPlay_->setToolTip(tr("Restart the preview input from the beginning"));
    quickPlay_->setCursor(Qt::PointingHandCursor);
    quickPlay_->setMinimumHeight(30);
    root->addWidget(quickPlay_);

    cut_ = new QPushButton(tr("Cut"), this);
    cut_->setObjectName("cutButton");
    cut_->setToolTip(tr("Cut to preview (Space)"));
    cut_->setCursor(Qt::PointingHandCursor);
    cut_->setMinimumHeight(34);
    root->addWidget(cut_);

    auto_ = new QPushButton(tr("Auto"), this);
    auto_->setObjectName("autoButton");
    auto_->setToolTip(tr("Run the selected transition (Enter)"));
    auto_->setCursor(Qt::PointingHandCursor);
    auto_->setMinimumHeight(34);
    root->addWidget(auto_);

    auto* types = new QVBoxLayout;
    types->setSpacing(3);
    fade_ = typeButton(core::TransitionKind::Fade, tr("Fade"));
    wipe_ = typeButton(core::TransitionKind::Wipe, tr("Wipe"));
    slide_ = typeButton(core::TransitionKind::Slide, tr("Merge"));
    cube_ = typeButton(core::TransitionKind::Cube, tr("CubeZoom"));
    types->addWidget(fade_);
    types->addWidget(slide_);
    types->addWidget(wipe_);
    types->addWidget(cube_);
    root->addLayout(types);

    auto* moreTypes = new QHBoxLayout;
    moreTypes->setSpacing(3);
    zoom_ = typeButton(core::TransitionKind::Zoom, tr("Zoom"));
    fly_ = typeButton(core::TransitionKind::Fly, tr("Fly"));
    stinger_ = typeButton(core::TransitionKind::Stinger, tr("Stinger"));
    zoom_->setProperty("compact", true);
    fly_->setProperty("compact", true);
    stinger_->setProperty("compact", true);
    stinger_->setToolTip(tr("Play the stinger clip and switch at its cut point"));
    moreTypes->addWidget(zoom_);
    moreTypes->addWidget(fly_);
    moreTypes->addWidget(stinger_);
    root->addLayout(moreTypes);

    // The stinger clip row only shows while Stinger is the selected type: the
    // clip, where it cuts and whether its own audio plays.
    stingerRow_ = new QFrame(this);
    stingerRow_->setObjectName("stingerRow");
    auto* stingerLayout = new QVBoxLayout(stingerRow_);
    stingerLayout->setContentsMargins(0, 0, 0, 0);
    stingerLayout->setSpacing(3);
    stingerName_ = label(QString(), "stingerName", stingerRow_);
    stingerName_->setWordWrap(true);
    stingerName_->setAlignment(Qt::AlignCenter);
    stingerLayout->addWidget(stingerName_);
    stingerPick_ = new QPushButton(tr("Choose Clip…"), stingerRow_);
    stingerPick_->setObjectName("stingerClip");
    stingerPick_->setToolTip(tr("Pick the clip the Stinger transition plays"));
    stingerPick_->setCursor(Qt::PointingHandCursor);
    stingerLayout->addWidget(stingerPick_);
    auto* cutRow = new QHBoxLayout;
    cutRow->setSpacing(3);
    cutRow->addWidget(new QLabel(tr("Cut at"), stingerRow_));
    stingerCut_ = new QSpinBox(stingerRow_);
    stingerCut_->setObjectName("stingerCutPoint");
    stingerCut_->setRange(0, 60000);
    stingerCut_->setSingleStep(10);
    stingerCut_->setSuffix(" ms");
    stingerCut_->setToolTip(tr("Where inside the clip the programme switches. "
                               "0 switches half way through."));
    cutRow->addWidget(stingerCut_, 1);
    stingerLayout->addLayout(cutRow);
    auto* audioRow = new QHBoxLayout;
    audioRow->setSpacing(3);
    audioRow->addWidget(new QLabel(tr("Audio"), stingerRow_));
    stingerAudio_ = new QComboBox(stingerRow_);
    stingerAudio_->setObjectName("stingerAudio");
    stingerAudio_->addItem(tr("Mute"), QStringLiteral("mute"));
    stingerAudio_->addItem(tr("Play clip audio"), QStringLiteral("clip"));
    stingerAudio_->setToolTip(tr("Whether the clip's own audio is mixed in"));
    audioRow->addWidget(stingerAudio_, 1);
    stingerLayout->addLayout(audioRow);
    root->addWidget(stingerRow_);

    connect(stingerPick_, &QPushButton::clicked, this, &TransitionBar::stingerClipRequested);
    connect(stingerCut_, &QSpinBox::valueChanged, this, [this](int value) {
        stingerSlot_.cutPointMs = value;
        emit stingerChanged();
    });
    connect(stingerAudio_, &QComboBox::currentIndexChanged, this, [this](int) {
        stingerSlot_.audio = core::stingerAudioModeFromKey(
            stingerAudio_->currentData().toString().toStdString());
        emit stingerChanged();
    });

    ftb_ = new QPushButton(tr("FTB"), this);
    ftb_->setObjectName("ftbButton");
    ftb_->setCheckable(true);
    ftb_->setToolTip(tr("Fade to black (program out)"));
    ftb_->setMinimumHeight(28);
    root->addWidget(ftb_);

    auto* slotRow = new QHBoxLayout;
    slotRow->setSpacing(3);
    const core::TransitionKind slotKinds[] = {
        core::TransitionKind::Fade,
        core::TransitionKind::Wipe,
        core::TransitionKind::Slide,
        core::TransitionKind::Cube,
    };
    for (int index = 0; index < 4; ++index) {
        auto* slot = new QPushButton(QString::number(index + 1), this);
        slot->setObjectName("transitionSlot");
        slot->setToolTip(tr("Recall transition slot %1").arg(index + 1));
        slot->setCursor(Qt::PointingHandCursor);
        slot->setFixedHeight(24);
        slotRow->addWidget(slot);
        const core::TransitionKind slotKind = slotKinds[index];
        connect(slot, &QPushButton::clicked, this, [this, slotKind] {
            kind_ = slotKind;
            syncTypeButtons();
            emit kindChanged(kind_);
        });
    }
    root->addLayout(slotRow);

    root->addStretch(1);
    auto* tbarLabel = label(tr("T-BAR"), "controlLabel", this);
    tbarLabel->setAlignment(Qt::AlignCenter);
    root->addWidget(tbarLabel);

    tbar_ = new QSlider(Qt::Horizontal, this);
    tbar_->setObjectName("tbar");
    tbar_->setRange(0, 1023);
    tbar_->setValue(0);
    tbar_->setToolTip(tr("Drag past 50% to complete the transition"));
    tbar_->setFixedHeight(30);
    root->addWidget(tbar_);

    mix_ = label(QStringLiteral("MIX 000%"), "mixReadout", this);
    mix_->setAlignment(Qt::AlignCenter);
    root->addWidget(mix_);

    duration_ = new QSpinBox(this);
    duration_->setObjectName("transitionDuration");
    duration_->setRange(100, 5000);
    duration_->setSingleStep(50);
    duration_->setValue(500);
    duration_->setSuffix(" ms");
    duration_->setToolTip(tr("Transition duration"));
    duration_->setFixedWidth(96);
    root->addWidget(duration_, 0, Qt::AlignHCenter);

    connect(quickPlay_, &QPushButton::clicked, this, &TransitionBar::quickPlayRequested);
    connect(cut_, &QPushButton::clicked, this, &TransitionBar::cutRequested);
    connect(auto_, &QPushButton::clicked, this, &TransitionBar::autoRequested);
    connect(ftb_, &QPushButton::toggled, this, &TransitionBar::ftbToggled);
    connect(duration_, &QSpinBox::valueChanged, this, &TransitionBar::durationChanged);

    for (QPushButton* button : {fade_, wipe_, slide_, zoom_, fly_, cube_, stinger_}) {
        connect(button, &QPushButton::clicked, this, [this, button] {
            kind_ = static_cast<core::TransitionKind>(button->property("transitionKind").toInt());
            syncTypeButtons();
            emit kindChanged(kind_);
        });
    }

    connect(tbar_, &QSlider::valueChanged, this, [this](int value) {
        emit positionChanged(static_cast<float>(value) / 1023.0F);
    });
    connect(tbar_, &QSlider::sliderReleased, this, &TransitionBar::positionReleased);

    syncTypeButtons();
    syncStingerRow();
}

QPushButton* TransitionBar::typeButton(core::TransitionKind kind, const QString& text)
{
    auto* button = new QPushButton(text, this);
    button->setObjectName("transitionType");
    button->setCheckable(true);
    button->setProperty("transitionKind", static_cast<int>(kind));
    button->setCursor(Qt::PointingHandCursor);
    button->setMinimumHeight(28);
    return button;
}

void TransitionBar::syncTypeButtons()
{
    fade_->setChecked(kind_ == core::TransitionKind::Fade);
    wipe_->setChecked(kind_ == core::TransitionKind::Wipe);
    slide_->setChecked(kind_ == core::TransitionKind::Slide);
    zoom_->setChecked(kind_ == core::TransitionKind::Zoom);
    fly_->setChecked(kind_ == core::TransitionKind::Fly);
    cube_->setChecked(kind_ == core::TransitionKind::Cube);
    stinger_->setChecked(kind_ == core::TransitionKind::Stinger);
    syncStingerRow();
}

void TransitionBar::syncStingerRow()
{
    const bool stinger = kind_ == core::TransitionKind::Stinger;
    stingerRow_->setVisible(stinger);
    if (!stinger) {
        return;
    }
    const QString name = stingerSlot_.path.empty()
        ? tr("No clip selected")
        : QFileInfo(QString::fromStdString(stingerSlot_.path)).fileName();
    stingerName_->setText(name);
    stingerName_->setToolTip(QString::fromStdString(stingerSlot_.path));
    stingerCut_->blockSignals(true);
    stingerCut_->setValue(stingerSlot_.cutPointMs);
    stingerCut_->blockSignals(false);
    stingerAudio_->blockSignals(true);
    stingerAudio_->setCurrentIndex(
        stingerAudio_->findData(QString::fromLatin1(core::stingerAudioModeKey(stingerSlot_.audio))));
    stingerAudio_->blockSignals(false);
}

void TransitionBar::setStinger(const core::StingerSlot& slot)
{
    stingerSlot_ = slot;
    syncStingerRow();
}

void TransitionBar::setKind(core::TransitionKind kind)
{
    kind_ = kind;
    syncTypeButtons();
}

void TransitionBar::setDurationMs(int ms)
{
    duration_->setValue(ms);
}

void TransitionBar::setPosition(float position)
{
    const int value = static_cast<int>(std::lround(
        std::min(std::max(position, 0.0F), 1.0F) * 1023.0F));
    tbar_->blockSignals(true);
    tbar_->setValue(value);
    tbar_->blockSignals(false);
    mix_->setText(QString("MIX %1%").arg(static_cast<int>(std::lround(position * 100.0F)), 3, 10,
        QLatin1Char('0')));
}

void TransitionBar::setAutoRunning(bool running)
{
    auto_->setEnabled(!running);
    auto_->setText(running ? tr("RUNNING") : tr("AUTO"));
}

void TransitionBar::setFtb(bool engaged)
{
    ftb_->blockSignals(true);
    ftb_->setChecked(engaged);
    ftb_->blockSignals(false);
}

void TransitionBar::setLiveTransitionName(const QString& name)
{
    liveName_->setText(name);
}

} // namespace mixvera::ui
