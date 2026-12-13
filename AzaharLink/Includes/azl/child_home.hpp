// "This is the Download Play child" (1.1.5, DPAPP-visible-4): a Download Play child 3DS Link prepared that was started from HOME, not by the Join of 3DS Link, has nobody
// to join: the plugin tells the player so and what to do (Sources/game_menu.cpp ShowChildNotice). How the plugin knows it was started from HOME is this file, and only this:
// the plugin is the child's nwm::UDS (azl/uds_engine.hpp), so it sees every scan the child makes for its host (command 0x0F) and every ConnectToNetwork.
//
// What the logs of the console say (analysis/figlio-visibile-2026-11-23/prova-63-2/AzaharLink.log, 2026-11-23, Island Tour, the child 000F8200, 1.1.4/1.1.5, console 63):
//   - 8 children started by the Join of 3DS Link: the first scan of the child (0.36 s after its Initialize) already hears the host (1 network), and ConnectToNetwork
//     follows 0.05-0.7 s after that scan (Initialize at 3.4-4.4 s of the plugin's clock, first scan at 3.8-4.6 s, connect at 3.98-5.09 s). Zero scans without a host before it.
//   - 1 child started from HOME (17:18, the room unreachable - "Could not connect to the room" - so no host in it): 28 scans in 9.3 s, none with a network (the log
//     details the first 24: 0 networks each), a scan every 334 ms, no ConnectToNetwork at all; after its 28th scan the child shuts its UDS down, at 13.8 s.
// So the signal is "the child scanned N times (and for T ms) and has not heard a host once, and has not tried a connection". The error is made to be harmless: it can only
// say "not from HOME" (a false negative: the player has the child's own description) - one scan that hears a host, or one ConnectToNetwork, switches the notice off for good,
// and it is shown ONCE per start. The false positives left: a Join whose host went away from the room before the child scanned (nothing joins then either), and a
// Join whose host puts the game's network on the air after the count, later than about 4 s of the child's looking (closed with A or B, the child joins).
// A child started from HOME while a player of its game is in the room: if it hears that host it has no notice (a Join, by the rule above); in the test of
// 2026-11-27 (the user's word) such a child could not connect to the host. The room's list is no Join: the rule "a player of its game in the room is a host"
// (2026-12-07) was taken out on 2026-12-08 by the user's decision - from HOME the notice would never come.
// The thresholds (12 scans, 2.5 s) come from the New 3DS with the early join (Plugin::EarlyConnect: the room is Joined 0.25 s after the start, before the child's first
// scan). Where the plugin joins later - an Old 3DS (the room at the first frame, after LateInit: 6.3 s in the logs), or settings not read at the start - every scan
// made before the room is there is empty whatever started the child: the plugin says so (WaitForRoom, EarlyInit) and the count starts at the room's outcome
// (OnRoomOutcome: Joined, or an attempt that ended with an error and no retry at once) - the empty scans before it do not count, and the time runs from it. A plugin
// that will join no room by itself after all (StopWaiting) counts as before, from the first scan. Until the outcome the verdict is Waiting (a doubt is a Join).
//
// Pure: the clock is the caller's (ms), nothing is allocated, nothing is logged. The writers are the game's UDS thread (OnScan, OnConnect: a few atomic stores, only for the
// prepared child: UdsHle calls them when dlp_child() says so) and, for the room's outcome, the room's state callback (OnRoomOutcome); the reader is the plugin's frame
// callback (which also calls StopWaiting).
#pragma once

#include <atomic>

#include "azl/common.hpp"

namespace azl {
namespace childhome {

// The count, 12 since 2026-12-08 (8 before; the user's decision): a host that comes on the air within about 4 s of the child's looking is a Join. At the logs'
// cadence (a scan every 334 ms) the 12th scan ends 3674 ms after the first, past kMinMsToShow: the count decides, not the clock. The Join of 2026-12-07 19:09:39
// (analysis/island-tour-3-console-2026-12-07/109: the host of the real Download Play waited for a slow guest, azl/dlp_child_wait.hpp) is a Join with a scan of
// margin: its host's first beacon came at 6.937 s, the 11th scan (7.044 s at the log's cadence) is the first that can hear it, the 12th would end at 7.378 s (with
// 8 the notice came at 6.211 s). The start from HOME of the logs (2026-11-23 17:18, prova-63-2): the notice at 8.415 s (with 8: 7.241); the child makes 28 scans,
// the last ends at 13.77 s, then it shuts its UDS down. On an Old (the count from the room's outcome) the notice needs that outcome before the child's 17th scan,
// about 5.3 s after its first (with 8: the 21st, about 6.7 s); later, the child stops first and the notice never comes - the harmless side.
constexpr u32 kZeroScansToShow = 12;  ///< scans with no host, none before them with one: 12 x 334 ms = 4.0 s of the child's own looking [from HOME the logs have 28 in a row, then the child shuts its UDS down]
constexpr u32 kMinMsToShow = 2500;    ///< ... and at least this long since its first scan (a child that scans faster than the logs show waits for the clock too)
constexpr u32 kCountCap = 0xFFFF;     ///< the counter stops here (it never wraps into "few")
static_assert(kZeroScansToShow >= 3, "one or two empty scans are a host that is a moment late, never a start from HOME");

/// A millisecond clock (the plugin's, platform::NowMs) as this file keeps it: 32 bits, never 0 (0 means "not yet").
inline u32 Clock(u64 ms) {
    const u32 v = static_cast<u32>(ms);
    return v != 0 ? v : 1u;
}

/// What the signal knows, for the decision (a copy: the numbers are read one by one, each an atomic).
struct Snapshot {
    u32 scans = 0;          ///< scans of the child (0x0F) seen
    u32 zero_scans = 0;     ///< ... that heard no host of its game (0 networks)
    bool heard_host = false; ///< a scan heard a host, at least once
    bool connected = false; ///< ConnectToNetwork was called, at least once (whatever it answered)
    bool shown = false;     ///< the notice was shown for this start
    u32 first_scan_ms = 0;  ///< the clock at the first scan (0: none yet)
    u32 hit_ms = 0;         ///< ... at the first scan that heard a host (0: none)
    u32 connect_ms = 0;     ///< ... at the first ConnectToNetwork (0: none)
    bool wait_room = false; ///< the count waits for the room's outcome (no early join: WaitForRoom)
    u32 room_ms = 0;        ///< ... the clock at the room's outcome (0: none yet)
    u32 zero_before_room = 0; ///< ... the empty scans made before it (they do not count)
};

enum class Verdict : u8 {
    Waiting,   ///< not enough seen yet (or nothing is known): no notice
    FromHome,  ///< the child looked for a host long enough, heard none, tried no connection: started from HOME - show the notice (once)
    Joined,    ///< a host was heard or a connection tried: started by a Join - never a notice
    Shown,     ///< the notice was shown: never again for this start
};

/// The decision, pure: the same answer for the same numbers. `now_ms` is the clock of the reader. Order of the tests: what says "Join" wins over everything
/// (asymmetry: a doubt is a Join).
inline Verdict Judge(const Snapshot& s, u32 now_ms) {
    if (s.heard_host || s.connected) {
        return Verdict::Joined;
    }
    if (s.shown) {
        return Verdict::Shown;
    }
    u32 zero = s.zero_scans;
    u32 from = s.first_scan_ms;
    if (s.wait_room) {
        if (s.room_ms == 0) {
            return Verdict::Waiting;  // (the room has no outcome yet: an empty scan says nothing of how the child was started)
        }
        zero = s.zero_scans >= s.zero_before_room ? s.zero_scans - s.zero_before_room : 0;
        from = s.first_scan_ms > s.room_ms ? s.first_scan_ms : s.room_ms;
    }
    if (zero >= kZeroScansToShow && s.first_scan_ms != 0 && now_ms >= from && now_ms - from >= kMinMsToShow) {
        return Verdict::FromHome;
    }
    return Verdict::Waiting;
}

/// The counters of one start. The UDS thread of the game writes (OnScan, OnConnect), the frame callback reads (Look) and marks (MarkShown).
class Signal {
public:
    /// A scan of the child (command 0x0F) answered with `entries` networks of its game. `now_ms` never 0 (the caller adds 1 if its clock reads 0).
    void OnScan(u32 entries, u32 now_ms) {
        const u32 n = scans_.load(std::memory_order_relaxed);
        if (n < kCountCap) {
            scans_.store(n + 1, std::memory_order_relaxed);
        }
        u32 none = 0;
        first_scan_ms_.compare_exchange_strong(none, now_ms, std::memory_order_relaxed);
        if (entries > 0) {
            u32 zero = 0;
            hit_ms_.compare_exchange_strong(zero, now_ms, std::memory_order_release);
            return;
        }
        const u32 z = zero_scans_.load(std::memory_order_relaxed);
        if (z < kCountCap) {
            zero_scans_.store(z + 1, std::memory_order_relaxed);
        }
    }
    /// A ConnectToNetwork of the child (the answer does not matter: the child chose a host).
    void OnConnect(u32 now_ms) {
        u32 none = 0;
        connect_ms_.compare_exchange_strong(none, now_ms, std::memory_order_release);
    }
    /// No early join (EarlyInit, before the game runs): the count waits for the room's outcome.
    void WaitForRoom() {
        wait_room_.store(true, std::memory_order_relaxed);
    }
    /// The plugin will join no room by itself (the frame callback): the count runs from the first scan, as with the early join.
    void StopWaiting() {
        wait_room_.store(false, std::memory_order_relaxed);
    }
    /// The room's first outcome (its state callback): Joined, or an attempt that ended with an error the plugin does not retry at once. Kept once; the empty scans
    /// made until now are set aside first, then the clock is published (release: who sees the clock sees them).
    void OnRoomOutcome(u32 now_ms) {
        if (room_ms_.load(std::memory_order_acquire) != 0) {
            return;
        }
        zero_before_room_.store(zero_scans_.load(std::memory_order_relaxed), std::memory_order_relaxed);
        u32 none = 0;
        room_ms_.compare_exchange_strong(none, now_ms, std::memory_order_release);
    }
    Snapshot Look() const {
        Snapshot s;
        s.room_ms = room_ms_.load(std::memory_order_acquire);  // (first: the empty scans set aside before it are seen, and the count read after is not below them)
        s.zero_before_room = zero_before_room_.load(std::memory_order_relaxed);
        s.wait_room = wait_room_.load(std::memory_order_relaxed);
        s.hit_ms = hit_ms_.load(std::memory_order_acquire);
        s.connect_ms = connect_ms_.load(std::memory_order_acquire);
        s.scans = scans_.load(std::memory_order_relaxed);
        s.zero_scans = zero_scans_.load(std::memory_order_relaxed);
        s.first_scan_ms = first_scan_ms_.load(std::memory_order_relaxed);
        s.heard_host = s.hit_ms != 0;
        s.connected = s.connect_ms != 0;
        s.shown = shown_.load(std::memory_order_relaxed);
        return s;
    }
    /// The notice is up (or was asked for): never again for this start.
    void MarkShown() {
        shown_.store(true, std::memory_order_relaxed);
    }

private:
    std::atomic<u32> scans_{0};
    std::atomic<u32> zero_scans_{0};
    std::atomic<u32> first_scan_ms_{0};
    std::atomic<u32> hit_ms_{0};
    std::atomic<u32> connect_ms_{0};
    std::atomic<bool> shown_{false};
    std::atomic<bool> wait_room_{false};
    std::atomic<u32> room_ms_{0};
    std::atomic<u32> zero_before_room_{0};
};

} // namespace childhome
} // namespace azl
