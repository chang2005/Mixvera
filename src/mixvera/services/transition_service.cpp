#include "mixvera/services/transition_service.hpp"
#include <algorithm>

namespace mixvera::services {

TransitionService::TransitionService(core::EventBus& bus, SwitcherService* switcher)
    : bus_(bus)
    , switcher_(switcher)
{
}

void TransitionService::setKind(core::TransitionKind kind)
{
    state_.kind = kind;
    bus_.publish({"transition/kind_changed", std::to_string(static_cast<int>(kind))});
}

void TransitionService::setDuration(std::uint32_t ms)
{
    state_.durationMs = std::max<std::uint32_t>(ms, 50);
    bus_.publish({"transition/duration_changed", std::to_string(state_.durationMs)});
}

void TransitionService::setPosition(float position)
{
    state_.position = std::clamp(position, 0.0F, 1.0F);
    state_.active = state_.position > 0.0F && state_.position < 1.0F;
    bus_.publish({"transition/position_changed", std::to_string(state_.position)});
}

void TransitionService::release()
{
    // A stinger that already cut must not cut again when the bar is released;
    // cutDone_ records that the program was taken at the clip's cut point.
    const bool completed = cutDone_ || state_.position >= releasePosition();
    state_.position = 0.0F;
    state_.active = false;
    if (completed && !cutDone_ && switcher_) {
        switcher_->take();
    }
    cutDone_ = false;
    bus_.publish({"transition/released", completed ? "complete" : "cancel"});
}

void TransitionService::setStinger(const core::StingerSlot& slot)
{
    stinger_ = slot;
    if (slot.durationMs > 0) {
        setDuration(static_cast<std::uint32_t>(slot.durationMs));
    }
    bus_.publish({"transition/stinger_changed", slot.path});
}

float TransitionService::cutPosition() const
{
    if (state_.kind != core::TransitionKind::Stinger) {
        // Every other transition keeps the old source until it finishes, which
        // is what makes a dissolve or a wipe read as one continuous move.
        return 1.0F;
    }
    const int duration = static_cast<int>(std::max<std::uint32_t>(state_.durationMs, 1));
    const int cut = stinger_.cutPointMs > 0 ? std::min(stinger_.cutPointMs, duration)
                                            : duration / 2;
    return std::clamp(static_cast<float>(cut) / static_cast<float>(duration), 0.0F, 1.0F);
}

float TransitionService::releasePosition() const
{
    if (state_.kind != core::TransitionKind::Stinger) {
        return 0.5F;
    }
    return cutPosition();
}

bool TransitionService::cutReached() const
{
    // Position 1.0 is the end of the run, where active is already false, so the
    // test is on the position itself rather than on the active flag.
    return !cutDone_ && state_.position > 0.0F && state_.position >= cutPosition();
}

bool TransitionService::takeCut()
{
    if (!cutReached() || !switcher_) {
        return false;
    }
    cutDone_ = true;
    switcher_->take();
    bus_.publish({"transition/cut_point", std::to_string(state_.position)});
    return true;
}

void TransitionService::beginTransition()
{
    cutDone_ = false;
}

} // namespace mixvera::services
