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
}
