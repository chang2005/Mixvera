#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/core/event_bus.hpp"
#include "mixvera/ui/media/visca_client.hpp"

namespace mixvera::services {

/// Drives one VISCA over IP camera.
///
/// The service owns the camera's settings and turns the panel's eight-way
/// d-pad, zoom rocker and preset buttons into VISCA commands. It does not own
/// the socket: the client is created by the caller and handed in, so the UI can
/// also route other commands through it and tests can drive it with a stub.
class PtzService final {
public:
    /// Eight directions plus "stop". The diagonals are the same VISCA move with
    /// both axes set.
    enum class Direction {
        Stop,
        Up,
        Down,
        Left,
        Right,
        UpLeft,
        UpRight,
        DownLeft,
        DownRight,
    };

    PtzService(core::EventBus& bus, ui::ViscaClient* client = nullptr);

    void setClient(ui::ViscaClient* client);
    ui::ViscaClient* client() const { return client_; }

    const core::PtzCamera& camera() const { return camera_; }
    /// Applies a camera block and pushes its endpoint to the client.
    void setCamera(const core::PtzCamera& camera);

    /// Starts a pan / tilt move. Repeating the same direction is idempotent, so
    /// a held button can call this on every repeat tick.
    bool move(Direction direction);
    /// Stops pan and tilt.
    bool stop();

    bool zoom(bool tele, int speed = -1);
    bool zoomStop();
    bool focus(bool near, int speed = -1);
    bool focusStop();
    bool home();

    /// Recalls a stored position, or stores the current one.
    bool recallPreset(int slot);
    bool storePreset(int slot);

    /// True once the camera answered anything.
    bool connected() const { return connected_; }
    QString lastError() const { return lastError_; }

private:
    void noteResult(bool ok);

    core::EventBus& bus_;
    ui::ViscaClient* client_ = nullptr;
    core::PtzCamera camera_;
    bool connected_ = false;
    QString lastError_;
};

} // namespace mixvera::services
