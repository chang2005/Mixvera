#pragma once

#include "mixvera/core/domain_types.hpp"

#include <QColor>
#include <QDialog>

#include <vector>

class QCheckBox;
class QComboBox;
class QPushButton;
class QSpinBox;

namespace mixvera::ui {

/// Per-layer downstream overlay settings: source, fullscreen or picture in
/// picture geometry, opacity, pan / zoom / rotate, border and auto-hide time.
class OverlaySettingsDialog final : public QDialog {
    Q_OBJECT

public:
    OverlaySettingsDialog(const std::vector<core::InputDescriptor>& inputs,
        const std::vector<core::OverlayLayer>& overlays, QWidget* parent = nullptr);

    std::vector<core::OverlayLayer> overlays() const { return overlays_; }

private:
    void saveLayer();
    void loadLayer(int index);
    void updateModeControls();

    std::vector<core::InputDescriptor> inputs_;
    std::vector<core::OverlayLayer> overlays_;
    int currentLayer_ = 0;
    bool updating_ = false;

    QComboBox* layer_ = nullptr;
    QComboBox* input_ = nullptr;
    QCheckBox* enabled_ = nullptr;
    QComboBox* mode_ = nullptr;
    QSpinBox* x_ = nullptr;
    QSpinBox* y_ = nullptr;
    QSpinBox* width_ = nullptr;
    QSpinBox* height_ = nullptr;
    QSpinBox* opacity_ = nullptr;
    QSpinBox* panX_ = nullptr;
    QSpinBox* panY_ = nullptr;
    QSpinBox* zoomX_ = nullptr;
    QSpinBox* zoomY_ = nullptr;
    QSpinBox* rotate_ = nullptr;
    QSpinBox* borderWidth_ = nullptr;
    QSpinBox* borderRadius_ = nullptr;
    QPushButton* borderColour_ = nullptr;
    QSpinBox* duration_ = nullptr;
    QColor borderValue_ = QColor(255, 255, 255);
};

} // namespace mixvera::ui
