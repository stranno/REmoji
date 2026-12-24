#pragma once

#include <cstdint>
#include <algorithm>
#include <cmath>

namespace quick_select {
constexpr std::uint32_t no_item = UINT32_MAX;
constexpr double motion_hold_ms = 120.0;
constexpr double stationary_hold_ms = 250.0;
constexpr double tab_dwell_ms = 1000.0;
constexpr double release_timeout_ms = 1000.0;
constexpr float dead_zone_dip = 6.f;
constexpr float scroll_dead_zone_dip = 8.f;
constexpr double scroll_min_rows_per_sec = 1.;
constexpr double scroll_max_rows_per_sec = 120.;
constexpr double scroll_max_step_ms = 100.;

struct ScrollBounds { float top = 0.f, bottom = 0.f; };

inline double scroll_speed(float displacement, float up_span, float down_span) {
    const double span = displacement < 0 ? up_span : down_span;
    if (span <= 0.) return 0.;
    const double distance = std::abs(displacement);
    // Keep a neutral zone even when the anchor is very close to an edge,
    // but do not make that edge unreachable at maximum speed.
    const double dead = std::min(double(scroll_dead_zone_dip), span*.2);
    if (distance <= dead) return 0.;
    const double t = std::clamp((distance-dead)/(span-dead), 0., 1.);
    // Cubic response: precise around the anchor, increasingly fast at the
    // top/bottom of the anchor's monitor. No per-frame lookup or allocation.
    const double speed = scroll_min_rows_per_sec + (scroll_max_rows_per_sec-scroll_min_rows_per_sec)*t*t*t;
    return displacement < 0 ? -speed : speed;
}

enum class Phase { Off, Pending, Tracking, Releasing, Cancelling };
enum class Outcome { None, Tap, Cancel, Commit, Timeout, SwitchTab, Scroll };

// No OS dependencies. The caller supplies only the configured shortcut's
// state and hit-tested item/tab in the visible picker. The item is frozen on
// the first observed chord release; no clipboard or input action lives here.
struct State {
    Phase phase = Phase::Off;
    double started = 0, release_started = 0, tab_started = 0;
    bool moved = false, scrolling = false;
    float scroll_anchor = 0, scroll_up_span = 0, scroll_down_span = 0;
    double scroll_last = 0, scroll_fraction = 0;
    int scroll_delta = 0;
    std::uint32_t candidate = no_item, pending_tab = no_item;

    void arm(double now) {
        *this = {};
        phase = Phase::Pending;
        started = now;
    }
    void reset() { *this = {}; }
    bool running() const { return phase != Phase::Off; }
    bool tracking() const { return phase == Phase::Tracking || phase == Phase::Releasing || phase == Phase::Cancelling; }
    void invalidate_view() { candidate = pending_tab = no_item; }

    Outcome cancel_scroll(bool keys_up, bool scroll_down) {
        scrolling = false;
        scroll_fraction = scroll_delta = 0;
        invalidate_view();
        phase = Phase::Cancelling;
        // Suppress repeated Space in the original app: dismiss only once
        // the user has let go of both shortcut and scroll key.
        return keys_up && !scroll_down ? Outcome::Cancel : Outcome::None;
    }

    Outcome update(double now, bool chord_down, bool keys_up, bool moved_now,
                   std::uint32_t hovered, bool page_ready,
                   std::uint32_t hovered_tab = no_item, std::uint32_t active_tab = no_item,
                   bool scroll_down = false, float pointer_y = 0.f, ScrollBounds bounds = {}) {
        scroll_delta = 0;
        if (!running()) return Outcome::None;
        if (phase == Phase::Pending) {
            // If release is already observed before activation, it is a
            // normal tap, even if a slow first paint delayed this update.
            if (!chord_down) return Outcome::Tap;
            // Allow a relaxed tap without slowing a deliberate gesture.
            // Remember movement even before the hold threshold is reached.
            moved = moved || moved_now;
            const double threshold = moved ? motion_hold_ms : stationary_hold_ms;
            if (now - started < threshold && !scroll_down) return Outcome::None;
            phase = Phase::Tracking;
        }
        if (phase == Phase::Tracking) {
            moved = moved || moved_now;
            if (scrolling || scroll_down) {
                invalidate_view();
                if (!chord_down) return cancel_scroll(keys_up, scroll_down);
                if (!scroll_down) {
                    // Resume picking only on the next sample. No leftover
                    // velocity or dwell, even when both keys release together.
                    scrolling = false;
                    scroll_fraction = 0;
                    return Outcome::None;
                }
                if (!scrolling) {
                    scrolling = true;
                    scroll_anchor = pointer_y;
                    scroll_up_span = std::max(0.f,pointer_y-bounds.top);
                    scroll_down_span = std::max(0.f,bounds.bottom-pointer_y);
                    scroll_last = now;
                    scroll_fraction = 0;
                    return Outcome::None;
                }
                const double dt = std::clamp(now-scroll_last, 0., scroll_max_step_ms);
                scroll_last = now;
                const double speed = scroll_speed(pointer_y-scroll_anchor,scroll_up_span,scroll_down_span);
                if (!page_ready || speed == 0 || speed*scroll_fraction < 0) scroll_fraction = 0;
                if (!page_ready || speed == 0) return Outcome::None;
                scroll_fraction += speed*dt/1000.;
                scroll_delta = static_cast<int>(scroll_fraction);
                scroll_fraction -= scroll_delta;
                return scroll_delta ? Outcome::Scroll : Outcome::None;
            }
            // Do not select an unpainted or initially stationary cell.
            candidate = moved && page_ready && hovered_tab == no_item ? hovered : no_item;
            if (chord_down) {
                // A tab needs one continuous dwell while the chord is held.
                // Traversing other tabs, entering the grid or leaving the
                // picker resets the dwell. Never keep a stale item across it.
                const auto next = moved && page_ready && hovered_tab != active_tab
                    ? hovered_tab : no_item;
                if (next != pending_tab) {
                    pending_tab = next;
                    tab_started = now;
                } else if (next != no_item && now - tab_started >= tab_dwell_ms) {
                    pending_tab = candidate = no_item;
                    return Outcome::SwitchTab;
                }
                return Outcome::None;
            }
            pending_tab = no_item;
            if (candidate == no_item) return Outcome::Cancel;
            phase = Phase::Releasing;
            release_started = now;
        }
        if (phase == Phase::Cancelling)
            return keys_up && !scroll_down ? Outcome::Cancel : Outcome::None;
        if (phase == Phase::Releasing) {
            if (scroll_down) return cancel_scroll(keys_up, scroll_down);
            // A re-pressed chord or a stuck modifier is a cancellation, not
            // a reason to synthesize key releases or paste into another app.
            if (chord_down) return Outcome::Cancel;
            if (now - release_started >= release_timeout_ms) return Outcome::Timeout;
            if (keys_up) return Outcome::Commit;
        }
        return Outcome::None;
    }
};
}
