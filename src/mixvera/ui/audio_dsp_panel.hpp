#pragma once

#include "mixvera/core/domain_types.hpp"

#include <QWidget>

#include <array>

class QCheckBox;
class QDoubleSpinBox;
class QFormLayout;
class QGridLayout;
class QLabel;

namespace mixvera::ui {

/// Editor for one input's processing chain: high / low pass, four parametric
/// EQ bands, noise gate and compressor.
///
/// The panel edits a copy of the state it was given and emits the whole block
/// on every change, so the owner does not have to merge fields. It never reads
/// the engine, which keeps the widget free of the audio thread's timing.
class AudioDspPanel final : public QWidget {
    Q_OBJECT

public:
    explicit AudioDspPanel(QWidget* parent = nullptr);

    /// Loads \a dsp into the controls without emitting dspChanged().
    void setDsp(const core::AudioChannelDspState& dsp);
    core::AudioChannelDspState dsp() const { return dsp_; }
    /// Title shown above the controls, normally the input's name.
    void setInputName(const QString& name);

signals:
    /// Emitted after every edit, with the complete new state.
    void dspChanged(const core::AudioChannelDspState& dsp);

private:
    void buildFilters(QFormLayout* form);
    void buildBands(QGridLayout* grid);
    void buildDynamics(QFormLayout* gateForm, QFormLayout* compressorForm);
    void publish();

    core::AudioChannelDspState dsp_;

    QLabel* title_ = nullptr;
    QCheckBox* enabled_ = nullptr;

    QDoubleSpinBox* highPass_ = nullptr;
    QDoubleSpinBox* lowPass_ = nullptr;

    struct BandWidgets {
        QCheckBox* enabled = nullptr;
        QDoubleSpinBox* frequency = nullptr;
        QDoubleSpinBox* gain = nullptr;
        QDoubleSpinBox* q = nullptr;
    };
    std::array<BandWidgets, 4> bands_ {};

    QCheckBox* gateEnabled_ = nullptr;
    QDoubleSpinBox* gateThreshold_ = nullptr;
    QDoubleSpinBox* gateRange_ = nullptr;

    QCheckBox* compressorEnabled_ = nullptr;
    QDoubleSpinBox* compressorThreshold_ = nullptr;
    QDoubleSpinBox* compressorRatio_ = nullptr;
    QDoubleSpinBox* compressorMakeup_ = nullptr;
};

} // namespace mixvera::ui
