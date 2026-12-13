// The pauses of the network thread a lost room link may be put down to (RoomClient::NoteLoopPause and RecentStallMs; LossGuard,
// azl/link_policy.hpp, decides on them). Kept out of RoomClient, and free of the 3DS, so the tests run the code the plugin runs.
//
// LossGuard needs the LONGEST pause that ended within its look-back, not the newest: after a pause of 12 s the room drops us
// a few seconds later, and a second pause of 3 s in those seconds must not hide the first one (a loss put down to 3 s waits for
// the room and keeps a session the other players closed long ago: the "ghost client"). Two places, under the client's lock:
//   - the newest pause, always replaced;
//   - the longest one, replaced by a pause as long or longer, or once it is older than kWindowMs (by the longer of the new
//     pause and the newest one before it, if that one is still within the window).
// Recent() gives the longer of the two that ended within the window asked for. One pause alone gives what it always gave.
#pragma once

#include "azl/common.hpp"

namespace azl {

class StallMemory {
public:
    /// How long the longest pause is kept against shorter ones: LossGuard::kLookBackMs (Tests/link_policy_test.cpp asserts it).
    static constexpr u32 kWindowMs = 35000;

    /// A pause of `ms` that ended at `now_ms` (the caller notes only those that matter: RoomClient::kStallMs or more).
    void Note(u32 ms, u64 now_ms) {
        if (ms >= longest_ms_ || now_ms - longest_end_ms_ > kWindowMs) {
            const bool newest_counts = latest_ms_ > ms && now_ms - latest_end_ms_ <= kWindowMs;
            longest_ms_ = newest_counts ? latest_ms_ : ms;
            longest_end_ms_ = newest_counts ? latest_end_ms_ : now_ms;
        }
        latest_ms_ = ms;
        latest_end_ms_ = now_ms;
    }

    /// The longest pause noted that ended within the last `within_ms` before `now_ms` (0: none).
    u32 Recent(u64 now_ms, u32 within_ms) const {
        u32 best = 0;
        if (longest_ms_ != 0 && now_ms - longest_end_ms_ <= within_ms) {
            best = longest_ms_;
        }
        if (latest_ms_ > best && now_ms - latest_end_ms_ <= within_ms) {
            best = latest_ms_;
        }
        return best;
    }

    /// Forgets every pause (a new attempt: a pause before it explains nothing that happens in it).
    void Clear() {
        longest_ms_ = 0;
        latest_ms_ = 0;
    }

private:
    u32 longest_ms_ = 0;
    u64 longest_end_ms_ = 0;
    u32 latest_ms_ = 0;
    u64 latest_end_ms_ = 0;
};

} // namespace azl
