#include "mixvera/ui/transition_bar.hpp"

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
    zoom_->setProperty("compact", true);
    fly_->setProperty("compact", true);
    moreTypes->addWidget(zoom_);
    moreTypes->addWidget(fly_);
    root->addLayout(moreTypes);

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

    for (QPushButton* button : {fade_, wipe_, slide_, zoom_, fly_, cube_}) {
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
