#pragma once

#include "mixvera/core/domain_types.hpp"
#include "mixvera/core/event_bus.hpp"
#include "mixvera/services/switcher_service.hpp"

namespace mixvera::services {

class TransitionService final {
public:
    explicit TransitionService(core::EventBus& bus, SwitcherService* switcher = nullptr);

    void setSwitcher(SwitcherService& switcher) { switcher_ = &switcher; }
    void setKind(core::TransitionKind kind);
    void setDuration(std::uint32_t ms);
    void setPosition(float position);
    void release();

    const core::TransitionState& state() const { return state_; }

    /// The stinger clip used when the kind is Stinger. The duration follows the
    /// clip so the whole animation plays.
    void setStinger(const core::StingerSlot& slot);
    const core::StingerSlot& stinger() const { return stinger_; }

    /// Fraction (0..1) at which an automatic run switches program. A stinger
    /// switches at its clip's cut point; every other transition switches when
    /// it finishes, so the switcher keeps the old source for the whole mix.
    float cutPosition() const;

    /// Fraction at which releasing the T-Bar completes the transition. Stingers
    /// complete at their cut point, everything else at half way.
    float releasePosition() const;

    /// True once the current transition passed its cut point and the program
    /// was not taken yet. MainWindow calls takeCut() from tick() so the switch
    /// lands inside the same frame the transition renders.
    bool cutReached() const;
    /// Takes the program if the cut point was reached. Returns true when it
    /// actually switched, so the caller can refresh panels exactly once.
    bool takeCut();
    /// True once the current transition took the programme. A stinger uses this
    /// so the bar and the completion path never cut twice.
    bool cutDone() const { return cutDone_; }
    /// Clears the "already cut" latch at the start of a new transition.
    void beginTransition();

private:
    core::EventBus& bus_;
    SwitcherService* switcher_ = nullptr;
    core::TransitionState state_;
    core::StingerSlot stinger_;
    bool cutDone_ = false;
};

} // namespace mixvera::services
