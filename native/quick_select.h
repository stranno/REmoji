#pragma once

#include <cstdint>

namespace quick_select {
constexpr std::uint32_t no_item = UINT32_MAX;
constexpr double hold_ms = 120.0;
constexpr double tab_dwell_ms = 1000.0;
constexpr double release_timeout_ms = 1000.0;
constexpr float dead_zone_dip = 6.f;

enum class Phase { Off, Pending, Tracking, Releasing };
enum class Outcome { None, Tap, Cancel, Commit, Timeout, SwitchTab };

// No OS dependencies. The caller supplies only the configured shortcut's
// state and hit-tested item/tab in the visible picker. The item is frozen on
// the first observed chord release; no clipboard or input action lives here.
struct State {
    Phase phase = Phase::Off;
    double started = 0, release_started = 0, tab_started = 0;
    bool moved = false;
    std::uint32_t candidate = no_item, pending_tab = no_item;

    void arm(double now) {
        *this = {};
        phase = Phase::Pending;
        started = now;
    }
    void reset() { *this = {}; }
    bool running() const { return phase != Phase::Off; }
    bool tracking() const { return phase == Phase::Tracking || phase == Phase::Releasing; }

    Outcome update(double now, bool chord_down, bool keys_up, bool moved_now,
                   std::uint32_t hovered, bool page_ready,
                   std::uint32_t hovered_tab = no_item, std::uint32_t active_tab = no_item) {
        if (!running()) return Outcome::None;
        if (phase == Phase::Pending) {
            // If release is already observed before activation, it is a
            // normal tap, even if a slow first paint delayed this update.
            if (!chord_down) return Outcome::Tap;
            if (now - started < hold_ms) return Outcome::None;
            phase = Phase::Tracking;
        }
        if (phase == Phase::Tracking) {
            moved = moved || moved_now;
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
        if (phase == Phase::Releasing) {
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
