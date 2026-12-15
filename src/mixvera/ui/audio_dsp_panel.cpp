#include "mixvera/ui/audio_dsp_panel.hpp"

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>

#include <cmath>

namespace mixvera::ui {

namespace {

QFormLayout* makeForm()
{
    auto* form = new QFormLayout;
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(9);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return form;
}

/// dB spin box with one decimal. Ranges are wide enough for any real source;
/// the engine clamps again on its own, so the widget is a convenience, not a
/// safety boundary.
QDoubleSpinBox* dbBox(QWidget* parent, double minimum, double maximum, double value)
{
    auto* box = new QDoubleSpinBox(parent);
    box->setRange(minimum, maximum);
    box->setDecimals(1);
    box->setSingleStep(0.5);
    box->setValue(value);
    box->setSuffix(QStringLiteral(" dB"));
    box->setKeyboardTracking(false);
    return box;
}

QDoubleSpinBox* frequencyBox(QWidget* parent, double value)
{
    auto* box = new QDoubleSpinBox(parent);
    box->setRange(20.0, 20000.0);
    box->setDecimals(0);
    box->setSingleStep(10.0);
    box->setValue(value);
    box->setSuffix(QStringLiteral(" Hz"));
    box->setKeyboardTracking(false);
    return box;
}

QDoubleSpinBox* ratioBox(QWidget* parent, double value)
{
    auto* box = new QDoubleSpinBox(parent);
    box->setRange(1.0, 20.0);
    box->setDecimals(1);
    box->setSingleStep(0.5);
    box->setValue(value);
    box->setSuffix(QStringLiteral(":1"));
    box->setKeyboardTracking(false);
    return box;
}

QDoubleSpinBox* qBox(QWidget* parent, double value)
{
    auto* box = new QDoubleSpinBox(parent);
    // Matches the engine's own clamp so the widget can never ask for a Q the
    // filter will silently refuse.
    box->setRange(0.2, 8.0);
    box->setDecimals(2);
    box->setSingleStep(0.1);
    box->setValue(value);
    box->setKeyboardTracking(false);
    return box;
}

} // namespace

AudioDspPanel::AudioDspPanel(QWidget* parent)
    : QWidget(parent)
{
    setObjectName("audioDspPanel");
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(10);

    auto* header = new QHBoxLayout;
    header->setSpacing(8);
    title_ = new QLabel(tr("No input selected"), this);
    title_->setObjectName("dspInputName");
    title_->setWordWrap(true);
    enabled_ = new QCheckBox(tr("Processing on"), this);
    enabled_->setObjectName("dspEnabled");
    enabled_->setToolTip(tr("Bypasses the whole chain without losing its settings."));
    header->addWidget(title_, 1);
    header->addWidget(enabled_);
    root->addLayout(header);

    auto* filters = new QGroupBox(tr("Filters"), this);
    auto* filterForm = makeForm();
    buildFilters(filterForm);
    filters->setLayout(filterForm);
    root->addWidget(filters);

    auto* bands = new QGroupBox(tr("Parametric EQ"), this);
    auto* bandGrid = new QGridLayout(bands);
    bandGrid->setHorizontalSpacing(8);
    bandGrid->setVerticalSpacing(6);
    buildBands(bandGrid);
    bands->setLayout(bandGrid);
    root->addWidget(bands);

    auto* gate = new QGroupBox(tr("Noise gate"), this);
    auto* gateForm = makeForm();
    auto* compressor = new QGroupBox(tr("Compressor"), this);
    auto* compressorForm = makeForm();
    buildDynamics(gateForm, compressorForm);
    gate->setLayout(gateForm);
    compressor->setLayout(compressorForm);
    root->addWidget(gate);
    root->addWidget(compressor);
    root->addStretch();

    connect(enabled_, &QCheckBox::toggled, this, [this](bool on) {
        dsp_.enabled = on;
        publish();
    });
}

void AudioDspPanel::setInputName(const QString& name)
{
    title_->setText(name.isEmpty() ? tr("No input selected") : name);
}

void AudioDspPanel::buildFilters(QFormLayout* form)
{
    // 0 Hz is the "off" position for both filters, which is also what the
    // engine reads as a disabled stage. Showing "Off" instead of a number keeps
    // a bypassed stage from looking like a 20 Hz cut.
    highPass_ = frequencyBox(this, 0.0);
    highPass_->setRange(0.0, 20000.0);
    highPass_->setSpecialValueText(tr("Off"));
    highPass_->setToolTip(tr("Removes rumble below this frequency. Off disables the stage."));
    form->addRow(tr("High-pass"), highPass_);

    lowPass_ = frequencyBox(this, 0.0);
    lowPass_->setRange(0.0, 20000.0);
    lowPass_->setSpecialValueText(tr("Off"));
    lowPass_->setToolTip(tr("Removes hiss above this frequency. Off disables the stage."));
    form->addRow(tr("Low-pass"), lowPass_);

    connect(highPass_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        dsp_.highPassHz = static_cast<float>(value);
        publish();
    });
    connect(lowPass_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        dsp_.lowPassHz = static_cast<float>(value);
        publish();
    });
}

void AudioDspPanel::buildBands(QGridLayout* grid)
{
    const QStringList headers = {tr("Band"), tr("On"), tr("Frequency"), tr("Gain"), tr("Q")};
    for (int column = 0; column < headers.size(); ++column) {
        auto* label = new QLabel(headers.at(column), this);
        label->setObjectName("dspColumnHeader");
        grid->addWidget(label, 0, column);
    }

    for (int index = 0; index < 4; ++index) {
        BandWidgets& widgets = bands_[static_cast<size_t>(index)];
        widgets.enabled = new QCheckBox(this);
        widgets.enabled->setObjectName(QStringLiteral("dspBand%1Enabled").arg(index + 1));
        widgets.frequency = frequencyBox(this, 1000.0);
        widgets.gain = dbBox(this, -18.0, 18.0, 0.0);
        widgets.q = qBox(this, 0.7);

        auto* name = new QLabel(QString::number(index + 1), this);
        name->setObjectName("dspBandName");
        grid->addWidget(name, index + 1, 0);
        grid->addWidget(widgets.enabled, index + 1, 1);
        grid->addWidget(widgets.frequency, index + 1, 2);
        grid->addWidget(widgets.gain, index + 1, 3);
        grid->addWidget(widgets.q, index + 1, 4);

        connect(widgets.enabled, &QCheckBox::toggled, this, [this, index](bool on) {
            dsp_.bands[static_cast<size_t>(index)].enabled = on;
            publish();
        });
        connect(widgets.frequency, &QDoubleSpinBox::valueChanged, this, [this, index](double value) {
            dsp_.bands[static_cast<size_t>(index)].frequencyHz = static_cast<float>(value);
            publish();
        });
        connect(widgets.gain, &QDoubleSpinBox::valueChanged, this, [this, index](double value) {
            dsp_.bands[static_cast<size_t>(index)].gainDb = static_cast<float>(value);
            publish();
        });
        connect(widgets.q, &QDoubleSpinBox::valueChanged, this, [this, index](double value) {
            dsp_.bands[static_cast<size_t>(index)].q = static_cast<float>(value);
            publish();
        });
    }
}

void AudioDspPanel::buildDynamics(QFormLayout* gateForm, QFormLayout* compressorForm)
{
    gateEnabled_ = new QCheckBox(tr("Enable"), this);
    gateEnabled_->setObjectName("gateEnabled");
    gateForm->addRow(QString(), gateEnabled_);

    gateThreshold_ = dbBox(this, -80.0, 0.0, -45.0);
    gateThreshold_->setToolTip(tr("The gate closes below this level."));
    gateForm->addRow(tr("Threshold"), gateThreshold_);

    gateRange_ = dbBox(this, 0.0, 80.0, 40.0);
    gateRange_->setToolTip(tr("How far the signal is attenuated when the gate is closed."));
    gateForm->addRow(tr("Range"), gateRange_);

    compressorEnabled_ = new QCheckBox(tr("Enable"), this);
    compressorEnabled_->setObjectName("compressorEnabled");
    compressorForm->addRow(QString(), compressorEnabled_);

    compressorThreshold_ = dbBox(this, -60.0, 0.0, -18.0);
    compressorThreshold_->setToolTip(tr("Compression starts above this level."));
    compressorForm->addRow(tr("Threshold"), compressorThreshold_);

    compressorRatio_ = ratioBox(this, 3.0);
    compressorForm->addRow(tr("Ratio"), compressorRatio_);

    compressorMakeup_ = dbBox(this, 0.0, 24.0, 0.0);
    compressorMakeup_->setToolTip(tr("Make-up gain applied after compression."));
    compressorForm->addRow(tr("Make-up"), compressorMakeup_);

    connect(gateEnabled_, &QCheckBox::toggled, this, [this](bool on) {
        dsp_.gateEnabled = on;
        publish();
    });
    connect(gateThreshold_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        dsp_.gateThresholdDb = static_cast<float>(value);
        publish();
    });
    connect(gateRange_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        dsp_.gateRangeDb = static_cast<float>(value);
        publish();
    });
    connect(compressorEnabled_, &QCheckBox::toggled, this, [this](bool on) {
        dsp_.compressorEnabled = on;
        publish();
    });
    connect(compressorThreshold_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        dsp_.compressorThresholdDb = static_cast<float>(value);
        publish();
    });
    connect(compressorRatio_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        dsp_.compressorRatio = static_cast<float>(value);
        publish();
    });
    connect(compressorMakeup_, &QDoubleSpinBox::valueChanged, this, [this](double value) {
        dsp_.compressorMakeupDb = static_cast<float>(value);
        publish();
    });
}

void AudioDspPanel::setDsp(const core::AudioChannelDspState& dsp)
{
    dsp_ = dsp;

    const QSignalBlocker blockEnabled(enabled_);
    const QSignalBlocker blockHigh(highPass_);
    const QSignalBlocker blockLow(lowPass_);
    const QSignalBlocker blockGate(gateEnabled_);
    const QSignalBlocker blockGateThreshold(gateThreshold_);
    const QSignalBlocker blockGateRange(gateRange_);
    const QSignalBlocker blockCompressor(compressorEnabled_);
    const QSignalBlocker blockCompressorThreshold(compressorThreshold_);
    const QSignalBlocker blockCompressorRatio(compressorRatio_);
    const QSignalBlocker blockCompressorMakeup(compressorMakeup_);

    enabled_->setChecked(dsp.enabled);
    highPass_->setValue(dsp.highPassHz);
    lowPass_->setValue(dsp.lowPassHz);

    for (size_t index = 0; index < bands_.size(); ++index) {
        BandWidgets& widgets = bands_[index];
        const core::AudioEqBandState& band = dsp.bands[index];
        const QSignalBlocker blockOn(widgets.enabled);
        const QSignalBlocker blockFrequency(widgets.frequency);
        const QSignalBlocker blockGain(widgets.gain);
        const QSignalBlocker blockQ(widgets.q);
        widgets.enabled->setChecked(band.enabled);
        widgets.frequency->setValue(band.frequencyHz);
        widgets.gain->setValue(band.gainDb);
        widgets.q->setValue(band.q);
    }

    gateEnabled_->setChecked(dsp.gateEnabled);
    gateThreshold_->setValue(dsp.gateThresholdDb);
    gateRange_->setValue(dsp.gateRangeDb);

    compressorEnabled_->setChecked(dsp.compressorEnabled);
    compressorThreshold_->setValue(dsp.compressorThresholdDb);
    compressorRatio_->setValue(dsp.compressorRatio);
    compressorMakeup_->setValue(dsp.compressorMakeupDb);
}

void AudioDspPanel::publish()
{
    emit dspChanged(dsp_);
}

} // namespace mixvera::ui
