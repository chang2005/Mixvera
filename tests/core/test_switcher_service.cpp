#include "mixvera/core/event_bus.hpp"
#include "mixvera/services/input_service.hpp"
#include "mixvera/services/switcher_service.hpp"
#include "mixvera/services/transition_service.hpp"

#include <cassert>
#include <string>

using namespace mixvera;

static void takeSwapsProgramAndPreview()
{
    core::EventBus bus;
    services::InputService inputs(bus);
    services::SwitcherService switcher(bus, &inputs);

    const auto initial = switcher.state();
    assert(switcher.take());
    assert(switcher.state().programInputId == initial.previewInputId);
    assert(switcher.state().previewInputId == initial.programInputId);
}

static void tbarReleaseCompletesTransition()
{
    core::EventBus bus;
    services::InputService inputs(bus);
    services::SwitcherService switcher(bus, &inputs);
    services::TransitionService transition(bus, &switcher);

    const auto initialProgram = switcher.state().programInputId;
    transition.setPosition(0.8F);
    transition.release();
    assert(switcher.state().programInputId != initialProgram);
}

static void dissolveKeepsTheOldSourceUntilTheEnd()
{
    core::EventBus bus;
    services::InputService inputs(bus);
    services::SwitcherService switcher(bus, &inputs);
    services::TransitionService transition(bus, &switcher);

    const auto initialProgram = switcher.state().programInputId;
    transition.setKind(core::TransitionKind::Fade);
    transition.setDuration(1000);
    transition.beginTransition();

    // A dissolve that took the programme half way through would show the old
    // source for the whole second half of the mix.
    transition.setPosition(0.5F);
    assert(!transition.takeCut());
    assert(switcher.state().programInputId == initialProgram);
    transition.setPosition(1.0F);
    assert(transition.takeCut());
    assert(switcher.state().programInputId != initialProgram);
    // Only once.
    assert(!transition.takeCut());
}

static void stingerCutsAtItsOwnPoint()
{
    core::EventBus bus;
    services::InputService inputs(bus);
    services::SwitcherService switcher(bus, &inputs);
    services::TransitionService transition(bus, &switcher);

    core::StingerSlot slot;
    slot.path = "stinger.mov";
    slot.cutPointMs = 750;
    slot.durationMs = 1500;
    transition.setStinger(slot);
    transition.setKind(core::TransitionKind::Stinger);
    transition.beginTransition();
    assert(transition.cutPosition() > 0.49F && transition.cutPosition() < 0.51F);

    const auto initialProgram = switcher.state().programInputId;
    transition.setPosition(0.4F);
    assert(!transition.takeCut());
    assert(switcher.state().programInputId == initialProgram);
    transition.setPosition(0.5F);
    assert(transition.takeCut());
    assert(switcher.state().programInputId != initialProgram);
    assert(!transition.takeCut());
    // Releasing the bar after the cut must not cut a second time.
    transition.setPosition(0.6F);
    transition.release();
    assert(switcher.state().programInputId != initialProgram);
}

static void stingerCutPointClampsToTheClip()
{
    core::EventBus bus;
    services::InputService inputs(bus);
    services::SwitcherService switcher(bus, &inputs);
    services::TransitionService transition(bus, &switcher);

    core::StingerSlot slot;
    slot.path = "stinger.mov";
    // A cut point beyond the clip length is clamped, never past the end.
    slot.cutPointMs = 9000;
    slot.durationMs = 1200;
    transition.setStinger(slot);
    transition.setKind(core::TransitionKind::Stinger);
    assert(transition.cutPosition() == 1.0F);

    // A zero cut point means half way.
    slot.cutPointMs = 0;
    transition.setStinger(slot);
    assert(transition.cutPosition() > 0.49F && transition.cutPosition() < 0.51F);
}

static void releaseUsesTheCutPointForStingers()
{
    core::EventBus bus;
    services::InputService inputs(bus);
    services::SwitcherService switcher(bus, &inputs);
    services::TransitionService transition(bus, &switcher);

    core::StingerSlot slot;
    slot.path = "stinger.mov";
    slot.cutPointMs = 200;
    slot.durationMs = 1000;
    transition.setStinger(slot);
    transition.setKind(core::TransitionKind::Stinger);
    transition.beginTransition();
    // 0.3 is past the 0.2 cut point, so letting go completes the take.
    const auto initialProgram = switcher.state().programInputId;
    transition.setPosition(0.3F);
    transition.release();
    assert(switcher.state().programInputId != initialProgram);

    // Before the cut point the take is cancelled and the programme stays.
    transition.beginTransition();
    const auto unchanged = switcher.state().programInputId;
    transition.setPosition(0.1F);
    transition.release();
    assert(switcher.state().programInputId == unchanged);
}

int main()
{
    takeSwapsProgramAndPreview();
    tbarReleaseCompletesTransition();
    dissolveKeepsTheOldSourceUntilTheEnd();
    stingerCutsAtItsOwnPoint();
    stingerCutPointClampsToTheClip();
    releaseUsesTheCutPointForStingers();
    return 0;
}
