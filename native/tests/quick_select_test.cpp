#include "../quick_select.h"
#include <cassert>

using namespace quick_select;

int main() {
    State s;
    assert(!s.running());
    assert(s.update(500, false, true, true, 4, true) == Outcome::None);

    // Typing quickly after a tap must leave the normal picker open.
    s.arm(0);
    assert(s.update(80, true, false, true, 4, true) == Outcome::None);
    assert(s.phase == Phase::Pending);
    assert(s.update(95, false, true, true, 4, true) == Outcome::Tap);
    s.reset();
    // A delayed first paint cannot turn an already released tap into a pick.
    s.arm(0);
    assert(s.update(150, false, true, true, 4, true) == Outcome::Tap);

    // Holding over a cell without an intentional move never selects it.
    s.arm(0);
    assert(s.update(120, true, false, false, 4, true) == Outcome::None);
    assert(s.tracking() && s.candidate == no_item);
    assert(s.update(160, false, true, false, 4, true) == Outcome::Cancel);

    // Moving with the shortcut held and releasing all keys commits once.
    s.arm(0);
    assert(s.update(120, true, false, true, 6, true) == Outcome::None);
    assert(s.candidate == 6);
    assert(s.update(160, false, true, true, 7, true) == Outcome::Commit);
    assert(s.candidate == 7);
    s.reset();
    assert(s.update(161, false, true, true, 9, true) == Outcome::None);

    // Release the main key first, continue holding Shift. Pointer changes
    // must not change the frozen choice while waiting for the modifiers.
    s.arm(0);
    assert(s.update(120, true, false, true, 2, true) == Outcome::None);
    assert(s.update(140, false, false, true, 3, true) == Outcome::None);
    assert(s.phase == Phase::Releasing && s.candidate == 3);
    assert(s.update(160, false, false, true, 8, true) == Outcome::None);
    assert(s.update(180, false, true, true, 9, true) == Outcome::Commit);
    assert(s.candidate == 3);

    // Empty cells, leaving the grid, or a not-yet-painted view cancel.
    s.arm(0);
    s.update(120, true, false, true, 1, true);
    assert(s.update(180, false, true, true, no_item, true) == Outcome::Cancel);
    s.arm(0);
    s.update(120, true, false, true, 1, false);
    assert(s.update(180, false, true, true, 1, false) == Outcome::Cancel);
    // Re-presses and stuck modifiers cannot trigger deferred pasting.
    s.arm(0);
    s.update(120, true, false, true, 1, true);
    s.update(140, false, false, true, 1, true);
    assert(s.update(180, true, false, true, 2, true) == Outcome::Cancel);
    s.arm(0);
    s.update(120, true, false, true, 1, true);
    s.update(140, false, false, true, 1, true);
    assert(s.update(1140, false, false, true, 2, true) == Outcome::Timeout);
    s.reset();
    assert(!s.running() && s.candidate == no_item);

    // Dwell on another tab while holding the same chord. The old grid
    // item is immediately invalid, and a switch needs a full second.
    s.arm(0);
    assert(s.update(120, true, false, true, 6, true, no_item, 0) == Outcome::None);
    assert(s.candidate == 6);
    assert(s.update(200, true, false, true, no_item, true, 1, 0) == Outcome::None);
    assert(s.candidate == no_item && s.pending_tab == 1);
    assert(s.update(1199, true, false, true, no_item, true, 1, 0) == Outcome::None);
    assert(s.update(1200, true, false, true, no_item, true, 1, 0) == Outcome::SwitchTab);
    assert(s.phase == Phase::Tracking && s.candidate == no_item && s.pending_tab == no_item);
    // The adapter now switches tab and marks the view as not painted.
    assert(s.update(1216, true, false, true, 4, false, no_item, 1) == Outcome::None);
    assert(s.candidate == no_item);
    // New grid is painted; choose there without reopening the picker.
    assert(s.update(1232, true, false, true, 4, true, no_item, 1) == Outcome::None);
    assert(s.candidate == 4);
    // Another tab can be selected in the same gesture.
    assert(s.update(1300, true, false, true, no_item, true, 3, 1) == Outcome::None);
    assert(s.update(2300, true, false, true, no_item, true, 3, 1) == Outcome::SwitchTab);
    // Staying on the now active tab must not trigger more switches.
    assert(s.update(2316, true, false, true, no_item, true, 3, 3) == Outcome::None);
    assert(s.update(4000, true, false, true, no_item, true, 3, 3) == Outcome::None);
    assert(s.pending_tab == no_item);
    assert(s.update(4016, true, false, true, 2, true, no_item, 3) == Outcome::None);
    assert(s.update(4032, false, false, true, 2, true, no_item, 3) == Outcome::None);
    assert(s.update(4048, false, true, true, 9, true, no_item, 3) == Outcome::Commit);
    assert(s.candidate == 2);

    // Passing across different tabs or exiting and reentering starts
    // a fresh dwell; time spent on another tab never counts.
    s.arm(0);
    assert(s.update(120, true, false, true, no_item, true, 1, 0) == Outcome::None);
    assert(s.update(900, true, false, true, no_item, true, 2, 0) == Outcome::None);
    assert(s.update(1500, true, false, true, no_item, true, no_item, 0) == Outcome::None);
    assert(s.pending_tab == no_item);
    assert(s.update(1600, true, false, true, no_item, true, 2, 0) == Outcome::None);
    assert(s.update(2599, true, false, true, no_item, true, 2, 0) == Outcome::None);
    assert(s.update(2600, true, false, true, no_item, true, 2, 0) == Outcome::SwitchTab);

    // Releasing on a tab cancels, even at the dwell deadline; no paste
    // and no switch after the chord has been broken.
    s.arm(0);
    assert(s.update(120, true, false, true, no_item, true, 1, 0) == Outcome::None);
    assert(s.update(1120, false, true, true, no_item, true, 1, 0) == Outcome::Cancel);
    assert(s.pending_tab == no_item && s.candidate == no_item);

    // A view change that has not painted yet cannot produce a pick.
    s.arm(0);
    s.update(120, true, false, true, no_item, true, 1, 0);
    assert(s.update(1120, true, false, true, no_item, true, 1, 0) == Outcome::SwitchTab);
    assert(s.update(1136, false, true, true, 4, false, no_item, 1) == Outcome::Cancel);

    // During release delay, hovering another tab must not switch or
    // alter the already frozen candidate.
    s.arm(0);
    s.update(120, true, false, true, 4, true, no_item, 0);
    assert(s.update(140, false, false, true, 4, true, no_item, 0) == Outcome::None);
    assert(s.update(800, false, false, true, no_item, true, 2, 0) == Outcome::None);
    assert(s.pending_tab == no_item && s.candidate == 4);
    assert(s.update(900, false, true, true, no_item, true, 2, 0) == Outcome::Commit);
    s.reset();
    assert(!s.running() && s.pending_tab == no_item);
}
