#include "mixvera/ui/overlay_settings_dialog.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>

namespace mixvera::ui {

namespace {

QSpinBox* percentSpin(QWidget* parent, int minimum, int maximum, int value)
{
    auto* spin = new QSpinBox(parent);
    spin->setRange(minimum, maximum);
    spin->setValue(value);
    spin->setSuffix(" %");
    return spin;
}

} // namespace

OverlaySettingsDialog::OverlaySettingsDialog(
    const std::vector<core::InputDescriptor>& inputs,
    const std::vector<core::OverlayLayer>& overlays, QWidget* parent)
    : QDialog(parent)
    , inputs_(inputs)
{
    setWindowTitle(tr("Overlay Settings"));
    setMinimumWidth(520);

    overlays_.assign(4, core::OverlayLayer{});
    for (int index = 0; index < 4; ++index) {
        overlays_[index].layer = index + 1;
    }
    for (const auto& overlay : overlays) {
        if (overlay.layer >= 1 && overlay.layer <= 4) {
            overlays_[overlay.layer - 1] = overlay;
            overlays_[overlay.layer - 1].layer = overlay.layer;
        }
    }

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 14);
    root->setSpacing(10);

    auto* hint = new QLabel(tr("Overlay 1 is the lowest layer and 4 sits on top. Picture in "
                               "Picture geometry is relative to the canvas."),
        this);
    hint->setWordWrap(true);
    root->addWidget(hint);

    auto* form = new QFormLayout;
    form->setSpacing(8);

    layer_ = new QComboBox(this);
    for (int index = 1; index <= 4; ++index) {
        layer_->addItem(tr("Overlay %1").arg(index), index);
    }
    form->addRow(tr("Layer"), layer_);

    input_ = new QComboBox(this);
    input_->addItem(tr("None"), QString());
    for (const auto& input : inputs_) {
        input_->addItem(QString::fromStdString(input.name),
            QString::fromStdString(input.id));
    }
    form->addRow(tr("Input"), input_);

    enabled_ = new QCheckBox(tr("Enabled"), this);
    form->addRow(QString(), enabled_);

    mode_ = new QComboBox(this);
    mode_->addItem(tr("Fullscreen"), static_cast<int>(core::OverlayMode::Fullscreen));
    mode_->addItem(tr("Picture in Picture"),
        static_cast<int>(core::OverlayMode::PictureInPicture));
    form->addRow(tr("Type"), mode_);

    auto* geometryRow = new QWidget(this);
    auto* geometry = new QHBoxLayout(geometryRow);
    geometry->setContentsMargins(0, 0, 0, 0);
    geometry->setSpacing(6);
    x_ = percentSpin(geometryRow, 0, 100, 62);
    x_->setPrefix(tr("X "));
    y_ = percentSpin(geometryRow, 0, 100, 62);
    y_->setPrefix(tr("Y "));
    width_ = percentSpin(geometryRow, 1, 100, 34);
    width_->setPrefix(tr("W "));
    height_ = percentSpin(geometryRow, 1, 100, 34);
    height_->setPrefix(tr("H "));
    geometry->addWidget(x_);
    geometry->addWidget(y_);
    geometry->addWidget(width_);
    geometry->addWidget(height_);
    form->addRow(tr("PIP Geometry"), geometryRow);

    opacity_ = percentSpin(this, 0, 100, 100);
    form->addRow(tr("Opacity"), opacity_);

    auto* transformRow = new QWidget(this);
    auto* transform = new QHBoxLayout(transformRow);
    transform->setContentsMargins(0, 0, 0, 0);
    transform->setSpacing(4);
    panX_ = percentSpin(transformRow, -100, 100, 0);
    panX_->setPrefix(tr("Pan X "));
    panY_ = percentSpin(transformRow, -100, 100, 0);
    panY_->setPrefix(tr("Pan Y "));
    zoomX_ = percentSpin(transformRow, 10, 400, 100);
    zoomX_->setPrefix(tr("Zoom X "));
    zoomY_ = percentSpin(transformRow, 10, 400, 100);
    zoomY_->setPrefix(tr("Zoom Y "));
    rotate_ = new QSpinBox(transformRow);
    rotate_->setRange(-180, 180);
    rotate_->setValue(0);
    rotate_->setSuffix(QStringLiteral("°"));
    rotate_->setPrefix(tr("Rotate "));
    transform->addWidget(panX_);
    transform->addWidget(panY_);
    transform->addWidget(zoomX_);
    transform->addWidget(zoomY_);
    transform->addWidget(rotate_);
    form->addRow(tr("Transform"), transformRow);

    auto* borderRow = new QWidget(this);
    auto* border = new QHBoxLayout(borderRow);
    border->setContentsMargins(0, 0, 0, 0);
    border->setSpacing(6);
    borderWidth_ = new QSpinBox(borderRow);
    borderWidth_->setRange(0, 200);
    borderWidth_->setSuffix(" px");
    borderWidth_->setPrefix(tr("W "));
    borderRadius_ = new QSpinBox(borderRow);
    borderRadius_->setRange(0, 400);
    borderRadius_->setSuffix(" px");
    borderRadius_->setPrefix(tr("R "));
    borderColour_ = new QPushButton(borderValue_.name().toUpper(), borderRow);
    border->addWidget(borderWidth_);
    border->addWidget(borderRadius_);
    border->addWidget(borderColour_);
    form->addRow(tr("Border"), borderRow);

    duration_ = new QSpinBox(this);
    duration_->setRange(0, 3600);
    duration_->setSuffix(" s");
    duration_->setSpecialValueText(tr("Until toggled"));
    form->addRow(tr("Auto Hide"), duration_);
    root->addLayout(form);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("OK"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    root->addWidget(buttons);

    connect(borderColour_, &QPushButton::clicked, this, [this] {
        const QColor chosen = QColorDialog::getColor(borderValue_, this, tr("Border Colour"));
        if (chosen.isValid()) {
            borderValue_ = chosen;
            borderColour_->setText(chosen.name().toUpper());
        }
    });
    connect(layer_, &QComboBox::currentIndexChanged, this, [this](int index) {
        if (updating_) {
            return;
        }
        saveLayer();
        currentLayer_ = std::clamp(index, 0, 3);
        loadLayer(currentLayer_);
    });
    connect(mode_, &QComboBox::currentIndexChanged, this,
        [this](int) { updateModeControls(); });
    connect(enabled_, &QCheckBox::toggled, this, [this](int) { updateModeControls(); });
    connect(buttons, &QDialogButtonBox::accepted, this, [this] {
        saveLayer();
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    loadLayer(0);
}

void OverlaySettingsDialog::updateModeControls()
{
    const bool pip = mode_->currentData().toInt()
        == static_cast<int>(core::OverlayMode::PictureInPicture);
    for (QSpinBox* spin : {x_, y_, width_, height_}) {
        spin->setEnabled(pip);
    }
}

void OverlaySettingsDialog::loadLayer(int index)
{
    if (index < 0 || index >= static_cast<int>(overlays_.size())) {
        return;
    }
    updating_ = true;
    const auto& overlay = overlays_[index];
    const int inputIndex = input_->findData(QString::fromStdString(overlay.inputId));
    input_->setCurrentIndex(inputIndex < 0 ? 0 : inputIndex);
    enabled_->setChecked(overlay.enabled);
    const int modeIndex = mode_->findData(static_cast<int>(overlay.mode));
    mode_->setCurrentIndex(modeIndex < 0 ? 0 : modeIndex);
    x_->setValue(static_cast<int>(overlay.x * 100.0F));
    y_->setValue(static_cast<int>(overlay.y * 100.0F));
    width_->setValue(static_cast<int>(overlay.width * 100.0F));
    height_->setValue(static_cast<int>(overlay.height * 100.0F));
    opacity_->setValue(static_cast<int>(overlay.opacity * 100.0F));
    panX_->setValue(static_cast<int>(overlay.panX));
    panY_->setValue(static_cast<int>(overlay.panY));
    zoomX_->setValue(static_cast<int>(overlay.zoomX));
    zoomY_->setValue(static_cast<int>(overlay.zoomY));
    rotate_->setValue(static_cast<int>(overlay.rotate));
    borderWidth_->setValue(overlay.borderWidth);
    borderRadius_->setValue(overlay.borderRadius);
    const QColor colour(QString::fromStdString(overlay.borderColor));
    if (colour.isValid()) {
        borderValue_ = colour;
    }
    borderColour_->setText(borderValue_.name().toUpper());
    duration_->setValue(overlay.durationMs / 1000);
    updating_ = false;
    updateModeControls();
}

void OverlaySettingsDialog::saveLayer()
{
    if (updating_ || currentLayer_ < 0
        || currentLayer_ >= static_cast<int>(overlays_.size())) {
        return;
    }
    auto& overlay = overlays_[currentLayer_];
    overlay.layer = currentLayer_ + 1;
    overlay.inputId = input_->currentData().toString().toStdString();
    overlay.enabled = enabled_->isChecked() && !overlay.inputId.empty();
    overlay.mode = static_cast<core::OverlayMode>(mode_->currentData().toInt());
    overlay.x = x_->value() / 100.0F;
    overlay.y = y_->value() / 100.0F;
    overlay.width = width_->value() / 100.0F;
    overlay.height = height_->value() / 100.0F;
    overlay.opacity = opacity_->value() / 100.0F;
    overlay.panX = static_cast<float>(panX_->value());
    overlay.panY = static_cast<float>(panY_->value());
    overlay.zoomX = static_cast<float>(zoomX_->value());
    overlay.zoomY = static_cast<float>(zoomY_->value());
    overlay.rotate = static_cast<float>(rotate_->value());
    overlay.borderWidth = borderWidth_->value();
    overlay.borderRadius = borderRadius_->value();
    overlay.borderColor = borderValue_.name().toStdString();
    overlay.durationMs = duration_->value() * 1000;
}

} // namespace mixvera::ui
