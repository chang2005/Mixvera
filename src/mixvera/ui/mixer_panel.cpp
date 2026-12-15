#include "mixvera/ui/mixer_panel.hpp"

#include "mixvera/ui/audio_dsp_panel.hpp"
#include "mixvera/ui/theme.hpp"

#include <QDialog>
#include <QEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace mixvera::ui {

namespace {

QString formatDb(int value)
{
    if (value <= -60) {
        return QStringLiteral("-∞");
    }
    return QString("%1").arg(value > 0 ? QString("+%1").arg(value) : QString::number(value));
}

QString elide(const QString& text, int width, const QFontMetrics& metrics)
{
    return metrics.elidedText(text, Qt::ElideRight, width);
}

void repolish(QWidget* widget)
{
    if (!widget) {
        return;
    }
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

/// Vertical peak meter. With \a scale the widget also paints a -6 / -12 / -24
/// dB ruler, which is what the master strip uses.
class LevelMeter final : public QWidget {
public:
    explicit LevelMeter(QWidget* parent = nullptr, bool scale = false)
        : QWidget(parent)
        , scale_(scale)
    {
        setFixedWidth(scale ? 36 : 16);
        setMinimumHeight(110);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    }

    void setLevel(float db)
    {
        const float clamped = std::clamp(db, -60.0F, 0.0F);
        level_ = clamped > level_ ? clamped : level_ - (level_ - clamped) * 0.12F;
        peak_ = std::max(clamped, peak_ - 0.9F);
        if (level_ < -59.5F) {
            level_ = -60.0F;
        }
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        const theme::Palette& p = theme::palette();
        QPainter painter(this);
        painter.fillRect(rect(), QColor(p.monitor));

        const int barLeft = scale_ ? width() - 14 : 1;
        const QRectF bar(barLeft, 8, 10, std::max(8, height() - 16));

        const qreal fraction = std::clamp((level_ + 60.0F) / 60.0F, 0.0F, 1.0F);
        const qreal barHeight = bar.height() * fraction;
        if (barHeight > 0.5) {
            QRectF filled(bar.left(), bar.bottom() - barHeight, bar.width(), barHeight);
            QLinearGradient gradient(0, bar.bottom(), 0, bar.top());
            gradient.setColorAt(0.0, QColor(p.meterLow));
            gradient.setColorAt(0.667, QColor(p.meterMid));
            gradient.setColorAt(0.85, QColor(p.meterHigh));
            gradient.setColorAt(1.0, QColor(p.meterPeak));
            painter.fillRect(filled, gradient);
        }

        if (peak_ > -59.5F) {
            const qreal y = bar.bottom()
                - bar.height() * std::clamp((peak_ + 60.0F) / 60.0F, 0.0F, 1.0F);
            painter.setPen(QPen(QColor(p.meterPeak), 1));
            painter.drawLine(QPointF(bar.left(), y), QPointF(bar.right(), y));
        }

        painter.setPen(QPen(QColor(p.border), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(bar.adjusted(0, 0, -1, -1));

        if (scale_) {
            QFont font(QStringLiteral("Consolas"), 7);
            painter.setFont(font);
            for (int db : {0, -6, -12, -24, -48}) {
                const qreal y = bar.bottom()
                    - bar.height() * std::clamp((60.0 + db) / 60.0, 0.0, 1.0);
                painter.setPen(QPen(QColor(p.borderHover), 1));
                painter.drawLine(QPointF(bar.left() - 3, y), QPointF(bar.left() - 1, y));
                painter.setPen(QColor(p.textDim));
                painter.drawText(QRectF(0, y - 6, bar.left() - 5, 12),
                    Qt::AlignRight | Qt::AlignVCenter, QString::number(db));
            }
        }
    }

private:
    bool scale_ = false;
    float level_ = -60.0F;
    float peak_ = -60.0F;
};

QLabel* caption(const QString& text, const char* objectName, QWidget* parent)
{
    auto* label = new QLabel(text, parent);
    label->setObjectName(QString::fromLatin1(objectName));
    return label;
}

} // namespace

MixerPanel::MixerPanel(QWidget* parent)
    : QFrame(parent)
{
    setObjectName("mixerPanel");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);

    auto* header = new QHBoxLayout;
    header->setSpacing(6);
    header->addWidget(caption(tr("AUDIO MIXER"), "dockTitle", this));
    soloChip_ = caption(QString(), "audioDeviceChip", this);
    soloChip_->setProperty("active", true);
    soloChip_->hide();
    header->addWidget(soloChip_);
    header->addStretch();
    deviceLabel_ = caption(tr("NO AUDIO INPUT"), "audioDeviceChip", this);
    deviceLabel_->setProperty("active", false);
    header->addWidget(deviceLabel_);
    root->addLayout(header);

    auto* body = new QHBoxLayout;
    body->setSpacing(6);

    scroll_ = new QScrollArea(this);
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    scroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    scroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    stripArea_ = new QWidget(scroll_);
    stripArea_->setObjectName("stripArea");
    auto* strips = new QHBoxLayout(stripArea_);
    strips->setContentsMargins(0, 0, 0, 0);
    strips->setSpacing(5);
    strips->addStretch();
    scroll_->setWidget(stripArea_);
    body->addWidget(scroll_, 1);

    auto* master = new QFrame(this);
    master->setObjectName("masterStrip");
    master->setFixedWidth(96);
    auto* masterLayout = new QVBoxLayout(master);
    masterLayout->setContentsMargins(6, 6, 6, 6);
    masterLayout->setSpacing(4);
    auto* masterTitle = caption(tr("MASTER"), "channelName", master);
    masterTitle->setAlignment(Qt::AlignCenter);
    masterLayout->addWidget(masterTitle);

    auto* meter = new LevelMeter(master, true);
    meter->setObjectName("masterMeter");
    masterMeter_ = meter;
    busMeters_[0] = meter;
    masterLayout->addWidget(meter, 1, Qt::AlignHCenter);

    masterDb_ = caption(QStringLiteral("-∞"), "channelDb", master);
    masterDb_->setAlignment(Qt::AlignCenter);
    masterLayout->addWidget(masterDb_);

    auto* masterFader = new QSlider(Qt::Vertical, master);
    masterFader->setObjectName("masterFader");
    masterFader->setRange(-60, 12);
    masterFader->setValue(0);
    masterFader->setPageStep(3);
    masterFader->setFixedWidth(26);
    masterFader->setToolTip(tr("Master gain. Double-click to reset to 0 dB."));
    masterFader->installEventFilter(this);
    busFaders_[0] = masterFader;
    connect(masterFader, &QSlider::valueChanged, this, &MixerPanel::masterGainChanged);
    masterLayout->addWidget(masterFader, 1, Qt::AlignHCenter);

    auto* masterMute = new QToolButton(master);
    masterMute->setObjectName("muteButton");
    masterMute->setText(QStringLiteral("M"));
    masterMute->setCheckable(true);
    masterMute->setToolTip(tr("Mute the programme mix"));
    masterMute->setFixedHeight(20);
    busMutes_[0] = masterMute;
    connect(masterMute, &QToolButton::toggled, this, &MixerPanel::masterMuteChanged);
    masterLayout->addWidget(masterMute);

    auto* bus = caption(tr("PGM"), "mixerHint", master);
    bus->setAlignment(Qt::AlignCenter);
    masterLayout->addWidget(bus);
    body->addWidget(master);
    root->addLayout(body, 1);

    // AUX send rack: one trim and meter per send, so an operator can see that
    // an AUX feed is alive without leaving the mixer.
    auto* auxRack = new QFrame(this);
    auxRack->setObjectName("auxRack");
    auto* auxLayout = new QHBoxLayout(auxRack);
    auxLayout->setContentsMargins(4, 4, 4, 4);
    auxLayout->setSpacing(4);
    for (int index = 1; index < core::kAudioBusCount; ++index) {
        auto* column = new QVBoxLayout;
        column->setSpacing(2);
        auto* label = caption(QString::fromLatin1(core::audioBusName(
                                  static_cast<core::AudioBus>(index))),
            "channelName", auxRack);
        label->setAlignment(Qt::AlignCenter);
        column->addWidget(label);

        auto* auxMeter = new LevelMeter(auxRack);
        auxMeter->setObjectName("busMeter");
        auxMeter->setFixedHeight(44);
        auxMeter->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        busMeters_[static_cast<size_t>(index)] = auxMeter;
        column->addWidget(auxMeter, 0, Qt::AlignHCenter);

        auto* fader = new QSlider(Qt::Vertical, auxRack);
        fader->setObjectName("busFader");
        fader->setRange(-60, 12);
        fader->setValue(0);
        fader->setPageStep(3);
        fader->setFixedWidth(20);
        fader->setMinimumHeight(48);
        fader->setToolTip(tr("AUX send level. Post-fader, pre master fader."));
        fader->installEventFilter(this);
        busFaders_[static_cast<size_t>(index)] = fader;
        connect(fader, &QSlider::valueChanged, this, [this, index](int value) {
            emit busGainChanged(index, static_cast<float>(value));
        });
        column->addWidget(fader, 0, Qt::AlignHCenter);

        auto* mute = new QToolButton(auxRack);
        mute->setObjectName("muteButton");
        mute->setText(QStringLiteral("M"));
        mute->setCheckable(true);
        mute->setFixedSize(20, 16);
        mute->setToolTip(tr("Mute this AUX send"));
        busMutes_[static_cast<size_t>(index)] = mute;
        connect(mute, &QToolButton::toggled, this, [this, index](bool checked) {
            emit busMuteChanged(index, checked);
        });
        column->addWidget(mute, 0, Qt::AlignHCenter);

        auxLayout->addLayout(column);
    }
    auxLayout->addStretch();
    root->addWidget(auxRack);

    auto* hint = new QLabel(tr("PGM is the master bus. AUX 1–5 carry the inputs routed "
                               "to them, post-fader and before the master fader."),
        this);
    hint->setObjectName("mixerHint");
    hint->setWordWrap(true);
    root->addWidget(hint);

    connect(meter, &QWidget::destroyed, this, [this] { masterMeter_ = nullptr; });
}

void MixerPanel::setChannels(const std::vector<core::InputDescriptor>& inputs,
    const std::vector<core::AudioChannelState>& channels)
{
    inputs_ = inputs;
    channels_ = channels;
    rebuildChannels();
    updateSoloState();
}

void MixerPanel::rebuildChannels()
{
    auto* layout = qobject_cast<QHBoxLayout*>(stripArea_->layout());
    if (!layout) {
        return;
    }
    while (layout->count() > 1) {
        QLayoutItem* item = layout->takeAt(0);
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }

    channelMeters_.clear();
    channelPreMeters_.clear();
    channelReductions_.clear();
    routingButtons_.clear();
    int audioChannels = 0;
    for (const auto& input : inputs_) {
        if (!input.hasAudio) {
            continue;
        }

        float gain = 0.0F;
        float pan = 0.0F;
        std::uint32_t mask = 1;
        bool muted = false;
        bool solo = false;
        core::AudioChannelDspState dsp;
        for (const auto& channel : channels_) {
            if (channel.inputId == input.id) {
                gain = channel.gainDb;
                pan = channel.pan;
                mask = channel.mixerMask;
                muted = channel.muted;
                solo = channel.solo;
                dsp = channel.dsp;
                break;
            }
        }

        auto* strip = new QFrame(stripArea_);
        strip->setObjectName("channelStrip");
        strip->setProperty("inputId", QString::fromStdString(input.id));
        strip->setFixedWidth(88);
        auto* col = new QVBoxLayout(strip);
        col->setContentsMargins(4, 5, 4, 5);
        col->setSpacing(3);

        auto* index = caption(QString("%1").arg(audioChannels + 1, 2, 10, QLatin1Char('0')),
            "channelIndex", strip);
        index->setAlignment(Qt::AlignCenter);
        col->addWidget(index);

        const QString name = QString::fromStdString(input.name);
        auto* nameLabel = caption(elide(name, 78, fontMetrics()), "channelName", strip);
        nameLabel->setAlignment(Qt::AlignCenter);
        nameLabel->setToolTip(name);
        col->addWidget(nameLabel);

        auto* db = caption(formatDb(static_cast<int>(std::lround(gain))), "channelDb", strip);
        db->setAlignment(Qt::AlignCenter);
        col->addWidget(db);

        // Two meters side by side: pre-fader on the left, post-fader on the
        // right. The gap between them is the fader and DSP chain in one glance.
        auto* meters = new QHBoxLayout;
        meters->setSpacing(2);
        auto* preMeter = new LevelMeter(strip);
        preMeter->setObjectName("channelPreMeter");
        preMeter->setFixedHeight(44);
        preMeter->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        preMeter->setToolTip(tr("Pre-fader level"));
        auto* postMeter = new LevelMeter(strip);
        postMeter->setObjectName("channelMeter");
        postMeter->setFixedHeight(44);
        postMeter->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        postMeter->setToolTip(tr("Post-fader level"));
        meters->addWidget(preMeter);
        meters->addWidget(postMeter);
        meters->addStretch();
        col->addLayout(meters);
        channelPreMeters_[input.id] = preMeter;
        channelMeters_[input.id] = postMeter;

        auto* reduction = caption(QString(), "channelReduction", strip);
        reduction->setAlignment(Qt::AlignCenter);
        reduction->setToolTip(tr("Compressor gain reduction"));
        reduction->hide();
        col->addWidget(reduction);
        channelReductions_[input.id] = reduction;

        auto* slider = new QSlider(Qt::Vertical, strip);
        slider->setObjectName("channelFader");
        slider->setRange(-60, 12);
        slider->setValue(static_cast<int>(std::lround(gain)));
        slider->setPageStep(3);
        slider->setFixedWidth(26);
        slider->setToolTip(tr("Channel gain. Double-click to reset to 0 dB."));
        slider->installEventFilter(this);
        col->addWidget(slider, 1, Qt::AlignHCenter);

        auto* panSlider = new QSlider(Qt::Horizontal, strip);
        panSlider->setObjectName("channelPan");
        panSlider->setRange(-100, 100);
        panSlider->setValue(static_cast<int>(std::lround(pan * 100.0F)));
        panSlider->setFixedHeight(14);
        panSlider->setToolTip(tr("Pan. Double-click to centre."));
        panSlider->installEventFilter(this);
        col->addWidget(panSlider);

        auto* buttons = new QHBoxLayout;
        buttons->setSpacing(3);
        auto* mute = new QToolButton(strip);
        mute->setObjectName("muteButton");
        mute->setText(QStringLiteral("M"));
        mute->setCheckable(true);
        mute->setChecked(muted);
        mute->setToolTip(tr("Mute this channel"));
        mute->setFixedSize(28, 20);
        auto* soloButton = new QToolButton(strip);
        soloButton->setObjectName("soloButton");
        soloButton->setText(QStringLiteral("S"));
        soloButton->setCheckable(true);
        soloButton->setChecked(solo);
        soloButton->setToolTip(tr("Solo: monitor this channel alone"));
        soloButton->setFixedSize(28, 20);
        buttons->addWidget(mute);
        buttons->addWidget(soloButton);
        col->addLayout(buttons);

        // EQ, gate and compressor for this input. The button opens an editor
        // for the whole chain; it lights up when the chain is actually doing
        // something, so a bypassed channel is visible without opening it.
        auto* dspButton = new QToolButton(strip);
        dspButton->setObjectName("channelDsp");
        dspButton->setText(tr("DSP"));
        dspButton->setFixedHeight(18);
        dspButton->setCheckable(true);
        dspButton->setChecked(dsp.enabled);
        dspButton->setToolTip(tr("EQ, noise gate and compressor for this input"));
        col->addWidget(dspButton);

        // Routing: PGM plus AUX 1–5, three per row so the strip stays narrow.
        auto* routing = new QGridLayout;
        routing->setContentsMargins(0, 0, 0, 0);
        routing->setSpacing(2);
        std::vector<QWidget*> routeButtons;
        for (int busIndex = 0; busIndex < core::kAudioBusCount; ++busIndex) {
            auto* route = new QToolButton(strip);
            route->setObjectName("routeButton");
            route->setText(busIndex == 0
                    ? QStringLiteral("P")
                    : QString::number(busIndex));
            route->setCheckable(true);
            route->setChecked((mask & (1U << busIndex)) != 0);
            route->setFixedSize(25, 16);
            route->setToolTip(tr("Route to %1")
                    .arg(QString::fromLatin1(core::audioBusName(
                        static_cast<core::AudioBus>(busIndex)))));
            routing->addWidget(route, busIndex / 3, busIndex % 3);
            routeButtons.push_back(route);
        }
        col->addLayout(routing);
        routingButtons_[input.id] = routeButtons;

        const QString id = QString::fromStdString(input.id);
        connect(slider, &QSlider::valueChanged, this, [this, id, db](int value) {
            db->setText(formatDb(value));
            for (auto& channel : channels_) {
                if (channel.inputId == id.toStdString()) {
                    channel.gainDb = static_cast<float>(value);
                    break;
                }
            }
            emit gainChanged(id, static_cast<float>(value));
        });
        connect(panSlider, &QSlider::valueChanged, this, [this, id](int value) {
            const float pan = static_cast<float>(value) / 100.0F;
            for (auto& channel : channels_) {
                if (channel.inputId == id.toStdString()) {
                    channel.pan = pan;
                    break;
                }
            }
            emit panChanged(id, pan);
        });
        connect(mute, &QToolButton::toggled, this, [this, id](bool checked) {
            for (auto& channel : channels_) {
                if (channel.inputId == id.toStdString()) {
                    channel.muted = checked;
                    break;
                }
            }
            emit muteChanged(id, checked);
        });
        connect(soloButton, &QToolButton::toggled, this, [this, id](bool checked) {
            for (auto& channel : channels_) {
                if (channel.inputId == id.toStdString()) {
                    channel.solo = checked;
                    break;
                }
            }
            updateSoloState();
            emit soloChanged(id, checked);
        });
        connect(dspButton, &QToolButton::clicked, this, [this, id, dspButton] {
            // The panel edits a copy that lives for the duration of the dialog.
            // It is seeded from channels_ rather than from the strip's local
            // snapshot so a second visit shows edits made in the first.
            core::AudioChannelDspState current;
            for (const auto& channel : channels_) {
                if (channel.inputId == id.toStdString()) {
                    current = channel.dsp;
                    break;
                }
            }

            AudioDspPanel panel(this);
            panel.setInputName(id);
            panel.setDsp(current);
            QObject::connect(&panel, &AudioDspPanel::dspChanged, this,
                [this, id, dspButton](const core::AudioChannelDspState& updated) {
                    dspButton->setChecked(updated.enabled);
                    for (auto& channel : channels_) {
                        if (channel.inputId == id.toStdString()) {
                            channel.dsp = updated;
                            break;
                        }
                    }
                    emit dspChanged(id, updated);
                });

            QDialog dialog(this);
            dialog.setWindowTitle(tr("DSP — %1").arg(id));
            dialog.resize(430, 620);
            auto* layout = new QVBoxLayout(&dialog);
            auto* scroll = new QScrollArea(&dialog);
            scroll->setWidgetResizable(true);
            scroll->setFrameShape(QFrame::NoFrame);
            scroll->setWidget(&panel);
            layout->addWidget(scroll, 1);
            auto* close = new QPushButton(tr("Close"), &dialog);
            close->setObjectName("dialogPrimary");
            connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
            auto* footer = new QHBoxLayout;
            footer->addStretch();
            footer->addWidget(close);
            layout->addLayout(footer);
            dialog.exec();
        });
        for (int busIndex = 0; busIndex < core::kAudioBusCount; ++busIndex) {
            auto* route = qobject_cast<QToolButton*>(routeButtons[static_cast<size_t>(busIndex)]);
            connect(route, &QToolButton::toggled, this, [this, id] {
                // Rebuild the mask from the buttons themselves: they are the
                // source of truth for this gesture, so a click that turns the
                // last bus off is honoured instead of being read back stale.
                const auto buttons = routingButtons_.find(id.toStdString());
                if (buttons == routingButtons_.end()) {
                    return;
                }
                std::uint32_t mask = 0;
                for (size_t index = 0; index < buttons->second.size(); ++index) {
                    const auto* button = qobject_cast<QToolButton*>(buttons->second[index]);
                    if (button && button->isChecked()) {
                        mask |= 1U << index;
                    }
                }
                for (auto& channel : channels_) {
                    if (channel.inputId == id.toStdString()) {
                        channel.mixerMask = mask;
                        break;
                    }
                }
                emit routingChanged(id, mask);
            });
        }

        layout->insertWidget(layout->count() - 1, strip);
        ++audioChannels;
    }

    if (audioChannels == 0) {
        auto* hint = new QLabel(tr("No inputs with audio yet. Camera and media inputs "
                                   "appear here automatically."),
            stripArea_);
        hint->setObjectName("controlLabel");
        hint->setWordWrap(true);
        hint->setMinimumWidth(180);
        layout->insertWidget(0, hint);
    }
}

void MixerPanel::updateSoloState()
{
    int soloCount = 0;
    for (const auto& channel : channels_) {
        if (channel.solo) {
            ++soloCount;
        }
    }

    if (soloChip_) {
        soloChip_->setText(tr("SOLO %1").arg(soloCount));
        soloChip_->setVisible(soloCount > 0);
        soloChip_->setToolTip(tr("Solo is a monitoring state; it is not stored in the project."));
    }

    const auto strips = stripArea_->findChildren<QFrame*>(QStringLiteral("channelStrip"));
    for (auto* strip : strips) {
        const QString id = strip->property("inputId").toString();
        bool solo = false;
        for (const auto& channel : channels_) {
            if (QString::fromStdString(channel.inputId) == id) {
                solo = channel.solo;
                break;
            }
        }
        const bool dimmed = soloCount > 0 && !solo;
        if (strip->property("dimmed").toBool() != dimmed) {
            strip->setProperty("dimmed", dimmed);
            repolish(strip);
        }
    }
}

void MixerPanel::updateRoutingButtons(const QString& inputId, std::uint32_t mask)
{
    const auto it = routingButtons_.find(inputId.toStdString());
    if (it == routingButtons_.end()) {
        return;
    }
    for (size_t index = 0; index < it->second.size(); ++index) {
        auto* button = qobject_cast<QToolButton*>(it->second[index]);
        if (!button) {
            continue;
        }
        const QSignalBlocker blocker(button);
        button->setChecked((mask & (1U << index)) != 0);
    }
}

void MixerPanel::setChannelLevels(const std::map<std::string, float>& levels)
{
    for (const auto& [id, widget] : channelMeters_) {
        auto* meter = dynamic_cast<LevelMeter*>(widget);
        if (!meter) {
            continue;
        }
        const auto it = levels.find(id);
        meter->setLevel(it == levels.end() ? -60.0F : it->second);
    }
}

void MixerPanel::setChannelMeters(const std::map<std::string, AudioChannelMeters>& meters)
{
    for (const auto& [id, values] : meters) {
        if (auto* widget = channelPreMeters_[id]) {
            if (auto* meter = dynamic_cast<LevelMeter*>(widget)) {
                meter->setLevel(values.inputDb);
            }
        }
        if (auto* widget = channelMeters_[id]) {
            if (auto* meter = dynamic_cast<LevelMeter*>(widget)) {
                meter->setLevel(values.outputDb);
            }
        }
        if (auto* reduction = channelReductions_[id]) {
            if (values.reductionDb >= 0.5F) {
                reduction->setText(QStringLiteral("-%1 dB")
                        .arg(QString::number(values.reductionDb, 'f', 1)));
                reduction->show();
            } else {
                reduction->hide();
            }
        }
    }
    // Keep the routing row in step with the engine, which is the only place a
    // mask can change from outside this panel (a project load, a script).
    for (const auto& channel : channels_) {
        updateRoutingButtons(QString::fromStdString(channel.inputId), channel.mixerMask);
    }
}

void MixerPanel::setMasterLevel(float levelDb)
{
    if (auto* meter = dynamic_cast<LevelMeter*>(masterMeter_)) {
        meter->setLevel(levelDb);
    }
    if (masterDb_) {
        masterDb_->setText(levelDb <= -59.5F ? QStringLiteral("-∞")
                                             : QString("%1").arg(static_cast<int>(std::lround(levelDb))));
    }
}

void MixerPanel::setBusLevels(const std::array<float, core::kAudioBusCount>& levels)
{
    for (size_t index = 0; index < busMeters_.size(); ++index) {
        if (auto* meter = dynamic_cast<LevelMeter*>(busMeters_[index])) {
            meter->setLevel(levels[index]);
        }
    }
}

void MixerPanel::setBusStates(const std::array<core::AudioBusState, core::kAudioBusCount>& states)
{
    for (size_t index = 1; index < states.size(); ++index) {
        if (auto* fader = qobject_cast<QSlider*>(busFaders_[index])) {
            const QSignalBlocker blocker(fader);
            fader->setValue(static_cast<int>(std::lround(states[index].gainDb)));
        }
        if (auto* mute = busMutes_[index]) {
            const QSignalBlocker blocker(mute);
            mute->setChecked(states[index].muted);
        }
    }
}

bool MixerPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonDblClick) {
        if (auto* slider = qobject_cast<QSlider*>(watched)) {
            if (slider->objectName() == QLatin1String("channelFader")
                || slider->objectName() == QLatin1String("masterFader")
                || slider->objectName() == QLatin1String("busFader")) {
                slider->setValue(0);
                return true;
            }
            if (slider->objectName() == QLatin1String("channelPan")) {
                slider->setValue(0);
                return true;
            }
        }
    }
    return QFrame::eventFilter(watched, event);
}

void MixerPanel::setAudioDeviceStatus(const QString& text, bool active)
{
    if (!deviceLabel_) {
        return;
    }
    deviceLabel_->setToolTip(active
            ? tr("Live level from %1").arg(text)
            : tr("No capture device: the master meter stays at -∞"));
    deviceLabel_->setText(deviceLabel_->fontMetrics().elidedText(text, Qt::ElideRight, 176));
    if (deviceLabel_->property("active").toBool() != active) {
        deviceLabel_->setProperty("active", active);
        repolish(deviceLabel_);
    }
}

} // namespace mixvera::ui
