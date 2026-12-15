#include "mixvera/ui/ptz_dialog.hpp"

#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

namespace mixvera::ui {

namespace {

/// Repeat period while a direction is held. 33 ms is just under 30 commands a
/// second, the fastest a VISCA camera answers reliably.
constexpr int kRepeatMs = 33;

QPushButton* arrowButton(const QString& glyph, const QString& tip, QWidget* parent)
{
    auto* button = new QPushButton(glyph, parent);
    button->setObjectName("ptzArrow");
    button->setToolTip(tip);
    button->setCursor(Qt::PointingHandCursor);
    button->setMinimumSize(44, 40);
    button->setAutoRepeat(false);
    return button;
}

} // namespace

PtzDialog::PtzDialog(services::PtzService* service, QWidget* parent)
    : QDialog(parent)
    , service_(service)
{
    setWindowTitle(tr("PTZ Camera"));
    setMinimumWidth(520);
    buildUi();
    refreshState();
}

void PtzDialog::buildUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 16, 16, 16);
    root->setSpacing(12);

    auto* connection = new QGroupBox(tr("Camera"), this);
    auto* form = new QFormLayout(connection);
    form->setHorizontalSpacing(14);
    form->setVerticalSpacing(8);
    name_ = new QLineEdit(connection);
    name_->setObjectName("ptzName");
    form->addRow(tr("Name"), name_);
    address_ = new QLineEdit(connection);
    address_->setObjectName("ptzAddress");
    address_->setPlaceholderText(tr("192.168.1.50"));
    form->addRow(tr("Address"), address_);
    port_ = new QSpinBox(connection);
    port_->setObjectName("ptzPort");
    port_->setRange(1, 65535);
    port_->setValue(52381);
    port_->setToolTip(tr("VISCA over IP listens on UDP 52381 by default"));
    form->addRow(tr("Port"), port_);

    auto* speeds = new QWidget(connection);
    auto* speedLayout = new QHBoxLayout(speeds);
    speedLayout->setContentsMargins(0, 0, 0, 0);
    speedLayout->setSpacing(8);
    panSpeed_ = new QSpinBox(speeds);
    panSpeed_->setObjectName("ptzPanSpeed");
    panSpeed_->setRange(1, 24);
    panSpeed_->setPrefix(tr("Pan "));
    speedLayout->addWidget(panSpeed_);
    tiltSpeed_ = new QSpinBox(speeds);
    tiltSpeed_->setObjectName("ptzTiltSpeed");
    tiltSpeed_->setRange(1, 24);
    tiltSpeed_->setPrefix(tr("Tilt "));
    speedLayout->addWidget(tiltSpeed_);
    zoomSpeed_ = new QSpinBox(speeds);
    zoomSpeed_->setObjectName("ptzZoomSpeed");
    zoomSpeed_->setRange(0, 7);
    zoomSpeed_->setPrefix(tr("Zoom "));
    speedLayout->addWidget(zoomSpeed_);
    speedLayout->addStretch(1);
    form->addRow(tr("Speed"), speeds);

    state_ = new QLabel(connection);
    state_->setObjectName("settingsPageHint");
    state_->setWordWrap(true);
    form->addRow(QString(), state_);
    root->addWidget(connection);

    auto* pad = new QGroupBox(tr("Pan and tilt"), this);
    auto* grid = new QGridLayout(pad);
    grid->setSpacing(4);
    const struct {
        services::PtzService::Direction direction;
        const char* glyph;
        const char* tip;
        int row;
        int column;
    } arrows[] = {
        {services::PtzService::Direction::UpLeft, "↖", QT_TRANSLATE_NOOP("PtzDialog", "Up left"), 0, 0},
        {services::PtzService::Direction::Up, "↑", QT_TRANSLATE_NOOP("PtzDialog", "Up"), 0, 1},
        {services::PtzService::Direction::UpRight, "↗", QT_TRANSLATE_NOOP("PtzDialog", "Up right"), 0, 2},
        {services::PtzService::Direction::Left, "←", QT_TRANSLATE_NOOP("PtzDialog", "Left"), 1, 0},
        {services::PtzService::Direction::Right, "→", QT_TRANSLATE_NOOP("PtzDialog", "Right"), 1, 2},
        {services::PtzService::Direction::DownLeft, "↙", QT_TRANSLATE_NOOP("PtzDialog", "Down left"), 2, 0},
        {services::PtzService::Direction::Down, "↓", QT_TRANSLATE_NOOP("PtzDialog", "Down"), 2, 1},
        {services::PtzService::Direction::DownRight, "↘", QT_TRANSLATE_NOOP("PtzDialog", "Down right"), 2, 2},
    };
    for (const auto& arrow : arrows) {
        QPushButton* button = arrowButton(QString::fromUtf8(arrow.glyph), tr(arrow.tip), pad);
        grid->addWidget(button, arrow.row, arrow.column);
        const auto direction = arrow.direction;
        connect(button, &QPushButton::pressed, this, [this, direction] { startMove(direction); });
        connect(button, &QPushButton::released, this, &PtzDialog::stopMove);
    }
    auto* home = new QPushButton(tr("Home"), pad);
    home->setObjectName("ptzHome");
    home->setToolTip(tr("Return the camera to its home position"));
    home->setMinimumSize(56, 40);
    grid->addWidget(home, 1, 1);
    connect(home, &QPushButton::clicked, this, [this] {
        if (service_) {
            service_->home();
        }
        refreshState();
    });
    root->addWidget(pad);

    auto* rockers = new QGroupBox(tr("Zoom and focus"), this);
    auto* rockerLayout = new QHBoxLayout(rockers);
    rockerLayout->setSpacing(8);
    auto makeRocker = [&](const QString& label, const char* name, const QString& minus,
                          const QString& plus, bool zoom) {
        auto* box = new QVBoxLayout;
        auto* caption = new QLabel(label, rockers);
        caption->setObjectName("controlLabel");
        box->addWidget(caption);
        auto* row = new QHBoxLayout;
        row->setSpacing(4);
        auto* down = new QPushButton(minus, rockers);
        down->setObjectName(QString::fromLatin1(name) + "Down");
        down->setMinimumSize(52, 32);
        auto* up = new QPushButton(plus, rockers);
        up->setObjectName(QString::fromLatin1(name) + "Up");
        up->setMinimumSize(52, 32);
        row->addWidget(down);
        row->addWidget(up);
        box->addLayout(row);
        rockerLayout->addLayout(box);
        connect(down, &QPushButton::pressed, this, [this, zoom] {
            if (!service_) {
                return;
            }
            if (zoom) {
                startZoom(false);
            } else {
                startFocus(false);
            }
        });
        connect(up, &QPushButton::pressed, this, [this, zoom] {
            if (!service_) {
                return;
            }
            if (zoom) {
                startZoom(true);
            } else {
                startFocus(true);
            }
        });
        for (QPushButton* button : {down, up}) {
            connect(button, &QPushButton::released, this, [this, zoom] {
                if (!service_) {
                    return;
                }
                if (zoom) {
                    service_->zoomStop();
                } else {
                    service_->focusStop();
                }
            });
        }
    };
    makeRocker(tr("Zoom"), "ptzZoom", tr("Wide"), tr("Tele"), true);
    makeRocker(tr("Focus"), "ptzFocus", tr("Far"), tr("Near"), false);
    rockerLayout->addStretch(1);
    root->addWidget(rockers);

    auto* presetBox = new QGroupBox(tr("Presets"), this);
    auto* presetLayout = new QHBoxLayout(presetBox);
    presetLayout->setSpacing(6);
    for (int index = 0; index < 6; ++index) {
        auto* button = new QPushButton(QString::number(index + 1), presetBox);
        button->setObjectName(QStringLiteral("ptzPreset%1").arg(index + 1));
        button->setMinimumSize(48, 32);
        button->setToolTip(tr("Click to recall, Shift-click to store the current position"));
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        presets_[static_cast<std::size_t>(index)] = button;
        connect(button, &QPushButton::clicked, this, [this, index] {
            if (!service_) {
                return;
            }
            if (QApplication::keyboardModifiers() & Qt::ShiftModifier) {
                service_->storePreset(index);
            } else {
                service_->recallPreset(index);
            }
            refreshPresetButtons();
            refreshState();
        });
        presetLayout->addWidget(button);
    }
    presetLayout->addStretch(1);
    root->addWidget(presetBox);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("OK"));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    repeat_ = new QTimer(this);
    repeat_->setInterval(kRepeatMs);
    connect(repeat_, &QTimer::timeout, this, [this] {
        if (service_ && held_ != services::PtzService::Direction::Stop) {
            service_->move(held_);
        }
    });

    connect(address_, &QLineEdit::editingFinished, this, [this] {
        if (!service_) {
            return;
        }
        service_->setCamera(camera());
        refreshState();
    });
}

core::PtzCamera PtzDialog::camera() const
{
    core::PtzCamera camera = service_ ? service_->camera() : core::PtzCamera {};
    camera.name = name_->text().trimmed().toStdString();
    camera.address = address_->text().trimmed().toStdString();
    camera.port = static_cast<std::uint16_t>(port_->value());
    camera.panSpeed = panSpeed_->value();
    camera.tiltSpeed = tiltSpeed_->value();
    camera.zoomSpeed = zoomSpeed_->value();
    return camera;
}

void PtzDialog::refreshState()
{
    if (!service_) {
        state_->setText(tr("No PTZ camera is configured."));
        return;
    }
    const core::PtzCamera camera = service_->camera();
    name_->setText(QString::fromStdString(camera.name));
    address_->setText(QString::fromStdString(camera.address));
    port_->setValue(camera.port);
    panSpeed_->setValue(camera.panSpeed);
    tiltSpeed_->setValue(camera.tiltSpeed);
    zoomSpeed_->setValue(camera.zoomSpeed);

    if (camera.address.empty()) {
        state_->setText(tr("Enter the camera's address to start sending commands."));
    } else if (service_->connected()) {
        state_->setText(tr("Connected to %1:%2.")
                .arg(QString::fromStdString(camera.address))
                .arg(camera.port));
    } else {
        const QString error = service_->lastError();
        state_->setText(error.isEmpty()
                ? tr("Waiting for the camera to answer at %1:%2.")
                      .arg(QString::fromStdString(camera.address))
                      .arg(camera.port)
                : error);
    }
    refreshPresetButtons();
}

void PtzDialog::refreshPresetButtons()
{
    const core::PtzCamera camera = service_ ? service_->camera() : core::PtzCamera {};
    for (int index = 0; index < 6; ++index) {
        QPushButton* button = presets_[static_cast<std::size_t>(index)];
        const int preset = camera.presets[static_cast<std::size_t>(index)];
        button->setProperty("stored", preset >= 0);
        button->style()->unpolish(button);
        button->style()->polish(button);
    }
}

void PtzDialog::startMove(services::PtzService::Direction direction)
{
    if (!service_) {
        return;
    }
    held_ = direction;
    service_->move(direction);
    // The first command goes out immediately; the timer only continues a held
    // direction, so a tap costs exactly one command.
    repeat_->start();
    refreshState();
}

void PtzDialog::stopMove()
{
    held_ = services::PtzService::Direction::Stop;
    repeat_->stop();
    if (service_) {
        service_->stop();
    }
    refreshState();
}

void PtzDialog::startZoom(bool tele)
{
    if (service_) {
        service_->zoom(tele);
    }
}

void PtzDialog::startFocus(bool near)
{
    if (service_) {
        service_->focus(near);
    }
}

} // namespace mixvera::ui
