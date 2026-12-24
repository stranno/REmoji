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

    // A relaxed stationary tap remains a normal opening.
    s.arm(0);
    assert(s.update(120, true, false, false, 4, true) == Outcome::None);
    assert(s.phase == Phase::Pending && s.candidate == no_item);
    assert(s.update(249, true, false, false, 4, true) == Outcome::None);
    assert(s.phase == Phase::Pending);
    assert(s.update(249.5, false, true, false, 4, true) == Outcome::Tap);

    // Holding over a cell without an intentional move never selects it.
    s.arm(0);
    assert(s.update(249, true, false, false, 4, true) == Outcome::None);
    assert(s.phase == Phase::Pending);
    assert(s.update(250, true, false, false, 4, true) == Outcome::None);
    assert(s.tracking() && s.candidate == no_item);
    assert(s.update(260, false, true, false, 4, true) == Outcome::Cancel);

    // Motion retains the old 120 ms threshold, even if it began early.
    s.arm(0);
    assert(s.update(80, true, false, true, 4, true) == Outcome::None);
    assert(s.phase == Phase::Pending && s.moved);
    assert(s.update(119, true, false, false, 4, true) == Outcome::None);
    assert(s.phase == Phase::Pending);
    assert(s.update(120, true, false, false, 4, true) == Outcome::None);
    assert(s.tracking() && s.candidate == 4);
    assert(s.update(140, false, true, true, 5, true) == Outcome::Commit);

    // Movement after 120 ms but before 250 ms activates immediately.
    s.arm(0);
    assert(s.update(180, true, false, false, 4, true) == Outcome::None);
    assert(s.phase == Phase::Pending);
    assert(s.update(196, true, false, true, 5, true) == Outcome::None);
    assert(s.tracking() && s.candidate == 5);
    assert(s.update(212, false, true, true, 5, true) == Outcome::Commit);

    // A wheel-driven view change also counts as intent (set by the adapter).
    s.arm(0);
    s.moved = true;
    assert(s.update(120, true, false, false, 4, false) == Outcome::None);
    assert(s.tracking() && s.candidate == no_item);
    assert(s.update(136, true, false, false, 5, true) == Outcome::None);
    assert(s.update(152, false, true, false, 5, true) == Outcome::Commit);

    // Space still starts scrolling immediately, even without motion.
    s.arm(0);
    assert(s.update(40, true, false, false, 4, true, no_item, 0, true, 200, {0,400}) == Outcome::None);
    assert(s.tracking() && s.scrolling && s.candidate == no_item);
    assert(s.update(60, false, true, false, 4, true) == Outcome::Cancel);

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

    // The cubic response is precise near the anchor, reaches full speed
    // at either screen edge, and uses independent upward/downward spans.
    assert(scroll_speed(0,200,200) == 0 && scroll_speed(7,200,200) == 0 &&
           scroll_speed(-8,200,200) == 0);
    assert(scroll_speed(20,200,200) > 0 && scroll_speed(20,200,200) < scroll_speed(80,200,200));
    assert(scroll_speed(-80,200,200) == -scroll_speed(80,200,200));
    assert(scroll_speed(1000,200,200) == scroll_max_rows_per_sec);
    assert(scroll_speed(200,400,200) == 120. && scroll_speed(-400,400,200) == -120.);
    assert(scroll_speed(104,400,200) == -scroll_speed(-204,400,200)); // half travel beyond dead zone
    assert(scroll_speed(31,100,100)>2. && scroll_speed(31,100,100)<3.);
    assert(scroll_speed(108,200,200)>15. && scroll_speed(108,200,200)<18.);
    assert(scroll_speed(160,200,200)>50. && scroll_speed(160,200,200)<65.);
    // Similar normalized displacement on differently sized monitors.
    assert(scroll_speed(108,208,208)==scroll_speed(208,408,408));
    assert(scroll_speed(1,1,1)==120. && scroll_speed(-1,1,1)==-120.);
    assert(scroll_speed(1,100,0)==0. && scroll_speed(-1,0,100)==0.);

    // Pressing Space stores a fresh anchor, clears the selected cell and
    // pauses tab dwell. Returning to the anchor stops immediately.
    s.arm(0);
    s.update(120, true, false, true, 6, true, no_item, 0);
    assert(s.update(140, true, false, true, 6, true, no_item, 0, true, 200, {0,400}) == Outcome::None);
    assert(s.scrolling && s.candidate == no_item);
    assert(s.update(240, true, false, true, no_item, true, 1, 0, true, 207) == Outcome::None);
    assert(s.pending_tab == no_item && s.scroll_delta == 0);
    assert(s.update(340, true, false, true, no_item, true, 1, 0, true, 400) == Outcome::Scroll);
    assert(s.scroll_delta == 12 && s.pending_tab == no_item);
    s.invalidate_view();
    assert(s.scrolling && s.candidate == no_item);
    assert(s.update(440, true, false, true, no_item, true, 1, 0, true, 200) == Outcome::None);
    assert(s.scroll_delta == 0);
    assert(s.update(540, true, false, true, no_item, true, 1, 0, true, 0) == Outcome::Scroll);
    assert(s.scroll_delta == -12);
    // Do not catch up with a huge scroll jump if a frame was delayed.
    assert(s.update(2540, true, false, true, no_item, true, 1, 0, true, 0) == Outcome::Scroll);
    assert(s.scroll_delta == -12);
    // Wait for paint instead of repeatedly changing an unpainted view.
    assert(s.update(2640, true, false, true, no_item, false, 1, 0, true, 0) == Outcome::None);
    // Release Space only, then resume ordinary selection in the same gesture.
    assert(s.update(2656, true, false, true, 4, true, no_item, 0, false, 0) == Outcome::None);
    assert(!s.scrolling && s.candidate == no_item);
    assert(s.update(2672, true, false, true, 4, true, no_item, 0) == Outcome::None);
    assert(s.update(2688, false, true, true, 4, true, no_item, 0) == Outcome::Commit);
    assert(s.candidate == 4);

    // A slow displacement accumulates fractional rows across samples.
    s.arm(0);
    s.update(120, true, false, true, no_item, true, no_item, 0, true, 0, {-100,100});
    int total=0;
    for(int i=1;i<=100;++i){
        s.update(120+10*i, true, false, true, no_item, true, no_item, 0, true, 31);
        total+=s.scroll_delta;
    }
    assert(total==2); // Quarter travel beyond the dead zone, ~2.86 rows/s.

    // Monitor with negative desktop coordinates and an off-center anchor.
    // The bounds are captured when Space is pressed, not on each sample.
    s.arm(0);
    s.update(120, true, false, true, no_item, true, no_item, 0, true, -600, {-1000,-100});
    assert(s.scroll_up_span==400 && s.scroll_down_span==500);
    assert(s.update(220, true, false, true, no_item, true, no_item, 0, true, -100) == Outcome::Scroll);
    assert(s.scroll_delta==12);
    assert(s.update(320, true, false, true, no_item, true, no_item, 0, true, -1000) == Outcome::Scroll);
    assert(s.scroll_delta==-12);
    assert(s.update(336, true, false, true, no_item, true, no_item, 0, false, -1000) == Outcome::None);
    s.update(352, true, false, true, no_item, true, no_item, 0, true, 700, {0,1000});
    assert(s.scroll_up_span==700 && s.scroll_down_span==300);

    // Main shortcut released while Space is held: wait for all releases,
    // don't paste, don't type Space into the foreground app.
    s.arm(0);
    s.update(120, true, false, true, 3, true, no_item, 0, true, 100);
    assert(s.update(140, false, false, true, 3, true, no_item, 0, true, 140) == Outcome::None);
    assert(s.phase == Phase::Cancelling && !s.scrolling && s.candidate == no_item);
    assert(s.update(160, false, true, true, 3, true, no_item, 0, true, 140) == Outcome::None);
    assert(s.update(180, false, true, true, 3, true, no_item, 0, false, 140) == Outcome::Cancel);
    // Both releases at once are a cancellation, never a selection.
    s.arm(0);
    s.update(120, true, false, true, 3, true, no_item, 0, true, 100);
    assert(s.update(140, false, true, true, 3, true) == Outcome::Cancel);

    // Wheel-style view changes clear the old candidate but do not reset
    // the gesture. Only a painted destination page can be chosen.
    s.arm(0);
    s.update(120, true, false, true, 2, true);
    s.invalidate_view();
    assert(s.tracking() && s.candidate == no_item);
    assert(s.update(136, true, false, true, 7, false) == Outcome::None);
    assert(s.update(152, true, false, true, 7, true) == Outcome::None);
    assert(s.update(168, false, true, true, 7, true) == Outcome::Commit);
    assert(s.candidate == 7);
    s.arm(0);
    s.update(120, true, false, true, 2, true);
    s.invalidate_view();
    assert(s.update(136, false, true, true, 7, false) == Outcome::Cancel);
    s.reset();
    assert(!s.running() && !s.scrolling && s.scroll_delta == 0);
}
