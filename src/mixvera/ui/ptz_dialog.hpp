#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/services/ptz_service.hpp"

#include <QDialog>

#include <array>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTimer;

namespace mixvera::ui {

/// Live camera control: eight-way pan / tilt, zoom and focus rockers, six
/// preset buttons and the camera's network settings.
///
/// The d-pad repeats while held, but at a bounded rate: a 30 Hz repeat is the
/// most a VISCA camera will accept without dropping commands, and the client
/// already keeps one command in flight.
class PtzDialog final : public QDialog {
    Q_OBJECT

public:
    explicit PtzDialog(services::PtzService* service, QWidget* parent = nullptr);

    /// The camera block as edited. MainWindow stores it in the project on OK.
    core::PtzCamera camera() const;

private:
    void buildUi();
    void refreshState();
    void startMove(services::PtzService::Direction direction);
    void stopMove();
    void startZoom(bool tele);
    void startFocus(bool near);
    void refreshPresetButtons();

    services::PtzService* service_ = nullptr;
    QLineEdit* name_ = nullptr;
    QLineEdit* address_ = nullptr;
    QSpinBox* port_ = nullptr;
    QSpinBox* panSpeed_ = nullptr;
    QSpinBox* tiltSpeed_ = nullptr;
    QSpinBox* zoomSpeed_ = nullptr;
    QLabel* state_ = nullptr;
    std::array<QPushButton*, 6> presets_ {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    QTimer* repeat_ = nullptr;
    services::PtzService::Direction held_ = services::PtzService::Direction::Stop;
};

} // namespace mixvera::ui
