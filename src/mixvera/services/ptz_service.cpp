#include "mixvera/services/ptz_service.hpp"

#include <algorithm>

namespace mixvera::services {

PtzService::PtzService(core::EventBus& bus, ui::ViscaClient* client)
    : bus_(bus)
    , client_(client)
{
}

void PtzService::setClient(ui::ViscaClient* client)
{
    client_ = client;
}

void PtzService::setCamera(const core::PtzCamera& camera)
{
    camera_ = camera;
    if (client_) {
        client_->setEndpoint(QString::fromStdString(camera.address), camera.port);
    }
    bus_.publish({"ptz/camera_changed", camera.name});
}

bool PtzService::move(Direction direction)
{
    if (!client_) {
        return false;
    }
    // VISCA direction codes: 1 = left / up, 2 = right / down, 3 = stop on that
    // axis. A diagonal sets both axes, which is what the eight-way pad needs.
    int pan = 3;
    int tilt = 3;
    switch (direction) {
    case Direction::Stop:
        return stop();
    case Direction::Up:
        tilt = 1;
        break;
    case Direction::Down:
        tilt = 2;
        break;
    case Direction::Left:
        pan = 1;
        break;
    case Direction::Right:
        pan = 2;
        break;
    case Direction::UpLeft:
        pan = 1;
        tilt = 1;
        break;
    case Direction::UpRight:
        pan = 2;
        tilt = 1;
        break;
    case Direction::DownLeft:
        pan = 1;
        tilt = 2;
        break;
    case Direction::DownRight:
        pan = 2;
        tilt = 2;
        break;
    }
    const bool ok = client_->send(ui::viscaPanTilt(camera_.panSpeed, camera_.tiltSpeed, pan, tilt));
    noteResult(ok);
    return ok;
}

bool PtzService::stop()
{
    if (!client_) {
        return false;
    }
    const bool ok = client_->sendNow(ui::viscaPanTiltStop());
    noteResult(ok);
    return ok;
}

bool PtzService::zoom(bool tele, int speed)
{
    if (!client_) {
        return false;
    }
    const int value = speed >= 0 ? speed : camera_.zoomSpeed;
    const bool ok = client_->send(ui::viscaZoom(value, tele));
    noteResult(ok);
    return ok;
}

bool PtzService::zoomStop()
{
    if (!client_) {
        return false;
    }
    const bool ok = client_->sendNow(ui::viscaZoomStop());
    noteResult(ok);
    return ok;
}

bool PtzService::focus(bool near, int speed)
{
    if (!client_) {
        return false;
    }
    const bool ok = client_->send(ui::viscaFocus(speed >= 0 ? speed : camera_.zoomSpeed, near));
    noteResult(ok);
    return ok;
}

bool PtzService::focusStop()
{
    if (!client_) {
        return false;
    }
    const bool ok = client_->sendNow(ui::viscaFocusStop());
    noteResult(ok);
    return ok;
}

bool PtzService::home()
{
    if (!client_) {
        return false;
    }
    const bool ok = client_->sendNow(ui::viscaHome());
    noteResult(ok);
    return ok;
}

bool PtzService::recallPreset(int slot)
{
    if (!client_ || slot < 0 || slot >= static_cast<int>(camera_.presets.size())) {
        return false;
    }
    const int preset = camera_.presets[static_cast<std::size_t>(slot)];
    if (preset < 0) {
        return false;
    }
    const bool ok = client_->sendNow(ui::viscaPreset(preset, false));
    noteResult(ok);
    if (ok) {
        bus_.publish({"ptz/preset_recalled", std::to_string(slot)});
    }
    return ok;
}

bool PtzService::storePreset(int slot)
{
    if (!client_ || slot < 0 || slot >= static_cast<int>(camera_.presets.size())) {
        return false;
    }
    // The camera stores by its own preset number. Reusing the slot number keeps
    // the mapping obvious when the camera is configured elsewhere too.
    const int preset = slot;
    const bool ok = client_->sendNow(ui::viscaPreset(preset, true));
    noteResult(ok);
    if (ok) {
        camera_.presets[static_cast<std::size_t>(slot)] = preset;
        bus_.publish({"ptz/preset_stored", std::to_string(slot)});
    }
    return ok;
}

void PtzService::noteResult(bool ok)
{
    if (client_) {
        lastError_ = client_->lastError();
        connected_ = client_->responded();
    }
    if (!ok) {
        lastError_ = client_
            ? client_->lastError()
            : QStringLiteral("No PTZ camera is configured.");
    }
}

} // namespace mixvera::services
