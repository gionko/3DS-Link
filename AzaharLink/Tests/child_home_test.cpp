// "This is the Download Play child" (1.1.5, DPAPP-visible-4): the signal that says a prepared Download Play child was started from HOME (azl/child_home.hpp), as a pure function over
// simulated sequences of what the child's UDS does - and over the numbers of the console's real logs (analysis/figlio-visibile-2026-11-23/prova-63-2/AzaharLink.log).
// What it holds: a start from HOME says "show" only after enough empty scans AND enough time; a Join never says it (a host heard, a connection tried: at any later time);
// the error is one-sided (a host that was heard and went away is still a Join); the notice is shown once per start; the counters never wrap.
// The count is 12 empty scans since 2026-12-08 (8 before; the user's decision): the Join of 2026-12-07 19:09:39 (Island Tour, analysis/island-tour-3-console-2026-12-07/109)
// whose host put the game's network on the air 6.9 s after the child started is a Join as logged (TestJoinOf1207AsLogged: its host heard at the 11th scan) and with
// its host a scan later still (TestJoinHeardAtTheTwelfthScan); the Old's start from HOME of 2026-12-06 has the notice at its 12th scan after the room's outcome
// (TestOldFromHomeOf1206), and an Old whose room's outcome comes after the child's 16th scan (the room unreachable) has none at all: the child of the logs stops
// after its 28th scan (TestOldRoomUnreachable).
//
//   child_home_test                    (pure, no room, no libctru)
#include <cstdio>

#include "azl/child_home.hpp"

using namespace azl;
using namespace azl::childhome;

static int g_checks = 0, g_failures = 0;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(cond)) {                                                                             \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                 \
        }                                                                                          \
    } while (0)

#define CHECK_EQ(a, b) \
    do { \
        ++g_checks; \
        const unsigned long long va_ = static_cast<unsigned long long>(a), vb_ = static_cast<unsigned long long>(b); \
        if (va_ != vb_) { \
            ++g_failures; \
            std::fprintf(stderr, "  FAIL %s:%d: %s == %s (%llu != %llu)\n", __FILE__, __LINE__, #a, #b, va_, vb_); \
        } \
    } while (0)

struct Event {
    u32 at_ms;
    int kind;     // 0 scan, 1 connect, 2 the room's outcome (OnRoomOutcome), 3 the plugin joins no room by itself (StopWaiting)
    u32 entries;  // (scan) networks of its game heard
};

// What the verdict says at every millisecond of [0, until_ms], after the events up to it: the first millisecond at which it is FromHome (0: never), and whether it ever is
// Joined, in a sequence given in time order.
struct Run {
    u32 first_from_home = 0;
    bool joined_ever = false;
    bool from_home_after_joined = false;
};

// wait_room: the plugin joins the room after the child starts (an Old 3DS: Plugin::EarlyInit calls WaitForRoom); false: the early join of the New 3DS, as before.
static Run Replay(const Event* ev, std::size_t n, u32 until_ms, bool wait_room = false) {
    Signal sig;
    if (wait_room) {
        sig.WaitForRoom();
    }
    Run run;
    std::size_t next = 0;
    for (u32 t = 1; t <= until_ms; ++t) {
        while (next < n && ev[next].at_ms <= t) {
            if (ev[next].kind == 0) {
                sig.OnScan(ev[next].entries, Clock(ev[next].at_ms));
            } else if (ev[next].kind == 1) {
                sig.OnConnect(Clock(ev[next].at_ms));
            } else if (ev[next].kind == 2) {
                sig.OnRoomOutcome(Clock(ev[next].at_ms));
            } else {
                sig.StopWaiting();
            }
            ++next;
        }
        const Verdict v = Judge(sig.Look(), Clock(t));
        if (v == Verdict::FromHome && run.first_from_home == 0) {
            run.first_from_home = t;
        }
        if (v == Verdict::Joined) {
            run.joined_ever = true;
        }
        if (v == Verdict::FromHome && run.joined_ever) {
            run.from_home_after_joined = true;
        }
    }
    return run;
}

// The start from HOME of the log (2026-11-23 17:18:23, the room unreachable): 28 scans, one every 334 ms from 4741 ms, none hears a host (the log details the first
// 24: 0 networks each), no connection; after the 28th (13767) the child shuts its UDS down (13772).
static void TestHomeOfTheLog() {
    std::printf("the start from HOME of the console's log: 28 scans of 334 ms from 4741 ms, none hears a host, no connection\n");
    Event ev[28];
    for (int i = 0; i < 28; ++i) {
        ev[i] = {4741u + 334u * static_cast<u32>(i), 0, 0};
    }
    const Run r = Replay(ev, 28, 20000);
    // the 12th scan is at 4741 + 11 * 334 = 8415, 3674 ms after the first: the time (2500 ms) is already there, the count decides (with 8: 7241, the time decided)
    CHECK_EQ(r.first_from_home, 8415u);
    CHECK(r.first_from_home - 4741u >= kMinMsToShow);  // (never before 2.5 s since the first scan)
    CHECK(!r.joined_ever);
    // the framework of the plugin is up at 5.5-7.6 s in the logs: the notice is due while the child still scans (it shuts its UDS down at 13.8 s)
    CHECK(r.first_from_home < 13772u);
}

// The starts by a Join of the log (Initialize, first scan, connect; in ms of the plugin's clock): never a notice, at any time, for 700 s.
static void TestJoinsOfTheLog() {
    std::printf("the 8 starts by a Join of the console's log: the first scan hears the host, a connection follows\n");
    struct J {
        u32 scan, connect;
    };
    const J joins[] = {{4642, 5094}, {3810, 4180}, {3880, 4247}, {3891, 3979}, {3829, 4195}, {3809, 4175}, {3834, 4201}, {3809, 3854}};
    for (const J& j : joins) {
        const Event ev[] = {{j.scan, 0, 1}, {j.connect, 1, 0}};
        const Run r = Replay(ev, 2, 700000);
        CHECK_EQ(r.first_from_home, 0u);
        CHECK(r.joined_ever);
        // (even a child that scanned once more, with no host, after the connection: the answer stays Join)
        const Event more[] = {{j.scan, 0, 1}, {j.connect, 1, 0}, {j.connect + 400, 0, 0}, {j.connect + 734, 0, 0}, {j.connect + 1068, 0, 0}, {j.connect + 1402, 0, 0},
                              {j.connect + 1736, 0, 0}, {j.connect + 2070, 0, 0}, {j.connect + 2404, 0, 0}, {j.connect + 2738, 0, 0}, {j.connect + 3072, 0, 0}};
        const Run m = Replay(more, 11, 30000);
        CHECK_EQ(m.first_from_home, 0u);
    }
}

// A Join whose host is a moment late: some empty scans, then it is heard. Before the count's last scan nothing; after it is heard, never.
static void TestSlowJoin() {
    std::printf("a Join with the host heard late: 5 empty scans first\n");
    Event ev[8];
    for (int i = 0; i < 5; ++i) {
        ev[i] = {3800u + 334u * static_cast<u32>(i), 0, 0};
    }
    ev[5] = {3800u + 334u * 5u, 0, 1};  // the host is heard
    ev[6] = {3800u + 334u * 6u, 1, 0};  // and the connection
    ev[7] = {3800u + 334u * 7u, 0, 0};  // (an empty scan after: the host went)
    const Run r = Replay(ev, 8, 60000);
    CHECK_EQ(r.first_from_home, 0u);
    CHECK(r.joined_ever);
    // ... a host heard as late as the count's last scan (one empty scan less than the count before it, 334 ms apart) is a Join too if it is heard before the verdict
    // is read
    Event late[kZeroScansToShow];
    for (u32 i = 0; i + 1 < kZeroScansToShow; ++i) {
        late[i] = {3800u + 334u * i, 0, 0};
    }
    late[kZeroScansToShow - 1] = {3800u + 334u * (kZeroScansToShow - 1), 0, 1};
    const Run l = Replay(late, kZeroScansToShow, 60000);
    CHECK_EQ(l.first_from_home, 0u);  // (one empty scan less than the count: not enough; the count's last scan hears the host)
    CHECK(l.joined_ever);
}

// A host that vanished from the room BEFORE the child's first scan is not a Join that works - the one false positive that is left, said in the header. A host heard once and gone
// is not: the error is one-sided.
static void TestAsymmetry() {
    std::printf("the error is one-sided: a host heard once, or a connection tried, switches the notice off for good\n");
    const Event gone[] = {{4000, 0, 1}, {4334, 0, 0}, {4668, 0, 0}, {5002, 0, 0}, {5336, 0, 0}, {5670, 0, 0}, {6004, 0, 0}, {6338, 0, 0}, {6672, 0, 0}, {7006, 0, 0}, {7340, 0, 0}};
    const Run g = Replay(gone, 11, 30000);
    CHECK_EQ(g.first_from_home, 0u);
    CHECK(g.joined_ever);
    const Event connects[] = {{4000, 0, 0}, {4334, 1, 0}, {4668, 0, 0}, {5002, 0, 0}, {5336, 0, 0}, {5670, 0, 0}, {6004, 0, 0}, {6338, 0, 0}, {6672, 0, 0}, {7006, 0, 0}, {7340, 0, 0}};
    const Run c = Replay(connects, 11, 30000);
    CHECK_EQ(c.first_from_home, 0u);
    CHECK(c.joined_ever);
    // a connection tried before any scan (a child that has the host's network from elsewhere): Join
    const Event connect_first[] = {{100, 1, 0}};
    CHECK_EQ(Replay(connect_first, 1, 30000).first_from_home, 0u);
}

// Both conditions are needed: many empty scans in no time (a child that scans faster than the logs show), and few scans over a long time.
static void TestBothConditions() {
    constexpr u32 kFast = kZeroScansToShow + 2;  // (more scans than the count, 10 ms apart)
    constexpr u32 kSlow = kZeroScansToShow - 1;  // (one scan less than the count, 3 s apart)
    std::printf("both the count and the time: %u scans in %u ms wait for the clock (%u ms), %u scans over %u s say nothing\n", static_cast<unsigned>(kFast),
                static_cast<unsigned>(10u * (kFast - 1)), static_cast<unsigned>(kMinMsToShow), static_cast<unsigned>(kSlow), static_cast<unsigned>(3u * (kSlow - 1)));
    Event fast[kFast];
    for (u32 i = 0; i < kFast; ++i) {
        fast[i] = {5000u + 10u * i, 0, 0};
    }
    const Run f = Replay(fast, kFast, 30000);
    CHECK_EQ(f.first_from_home, 5000u + kMinMsToShow);  // (the time since the first scan comes: then the count is there)
    Event slow[kSlow];
    for (u32 i = 0; i < kSlow; ++i) {
        slow[i] = {5000u + 3000u * i, 0, 0};
    }
    const Run s = Replay(slow, kSlow, 60000);
    CHECK_EQ(s.first_from_home, 0u);  // (one scan less than the count, 3 s apart: not enough, however long)
    // no scan at all (a child that does not look for a host: any other thing it does): nothing
    CHECK_EQ(Replay(nullptr, 0, 60000).first_from_home, 0u);
    // the verdict needs the first scan's clock: a snapshot with counts and no clock is no start
    Snapshot odd;
    odd.zero_scans = 50;
    CHECK(Judge(odd, 100000) == Verdict::Waiting);
    // a clock that went backwards (never: the plugin's clock does not) is no time
    Snapshot back;
    back.zero_scans = 50;
    back.first_scan_ms = 90000;
    CHECK(Judge(back, 1000) == Verdict::Waiting);
}

// The Old 3DS (P17 of the review of 2026-12-03): the plugin joins the room at the first frame (6.3-7.6 s in the logs of an Old), not in EarlyInit; the child scans from
// its start, so its first scans are empty whatever started it. The count starts at the room's outcome.
// Times: the Join of the Old of 2026-12-06 (analysis/proposte-2026-12-04/prova-4-12/blocco3/p17-parte1/old/AzaharLink.log): 12 empty scans from 4005 ms with no outcome
// of the room yet (the attempt starts at the first frame, 7617: the first 11 scans come before it, the 12th while it connects), Joined at 7698, two more empty scans,
// the host heard at 8685, ConnectToNetwork at 8707.
static void TestOldSlowRoom() {
    std::printf("Old: a slow room (the log of 2026-12-06) - 12 empty scans before the room is Joined, then the host is heard: a Join, never the notice\n");
    const Event ev[] = {{4005, 0, 0}, {4338, 0, 0}, {4672, 0, 0}, {5008, 0, 0}, {5341, 0, 0}, {5675, 0, 0}, {6009, 0, 0}, {6345, 0, 0}, {6678, 0, 0},
                        {7012, 0, 0}, {7347, 0, 0}, {7681, 0, 0}, {7698, 2, 0}, {8016, 0, 0}, {8350, 0, 0}, {8685, 0, 1}, {8707, 1, 0},
                        {9041, 0, 0}};  // (the last empty scan is added: whatever comes after a Join is a Join)
    const std::size_t n = sizeof(ev) / sizeof(ev[0]);
    const Run r = Replay(ev, n, 60000, true);
    CHECK_EQ(r.first_from_home, 0u);  // (the count of the New would say FromHome at 7681: 12 empty scans and 2.5 s from the first, before the room was there)
    CHECK(r.joined_ever);
    CHECK(!r.from_home_after_joined);
    CHECK_EQ(Replay(ev, n, 60000, false).first_from_home, 7681u);  // (... that count, without the wait for the room: its 12th empty scan; with 8 it said 6505)
    // the same child before the room has an outcome: Waiting, however many empty scans (a doubt is a Join)
    Snapshot connecting;
    connecting.wait_room = true;
    connecting.zero_scans = 50;
    connecting.scans = 50;
    connecting.first_scan_ms = 4670;
    CHECK(Judge(connecting, 600000) == Verdict::Waiting);
}

// The Old 3DS, the room Joined but no host of the game in it (the false positive of the header, a host gone before the child scanned): the notice comes, counted from
// the room's outcome - the count of empty scans after it, and 2.5 s since it.
static void TestOldRoomNoHost() {
    std::printf("Old: the room Joined with no host in it - the notice, counted from the room's outcome\n");
    Event ev[40];
    std::size_t n = 0;
    for (u32 i = 0; i < 30; ++i) {
        if (n == 8) {
            ev[n++] = {7300, 2, 0};
        }
        ev[n++] = {4670u + 334u * i, 0, 0};
    }
    const Run r = Replay(ev, n, 30000, true);
    // the 12th empty scan after 7300 is at 4670 + 334 * 19 = 11016, 3716 ms after the outcome: the count decides (with 8: 9800, 2.5 s since the outcome)
    CHECK_EQ(r.first_from_home, 11016u);
    CHECK(!r.joined_ever);
    // a child that stops looking 3 scans after the room's outcome: one empty scan more than the count in all, enough for the count of the New, only 3 of them with the
    // room there - never (the scans before it do not count)
    Event few[kZeroScansToShow + 2];
    n = 0;
    for (u32 i = 0; i <= kZeroScansToShow; ++i) {  // (one empty scan more than the count, in all)
        if (i == kZeroScansToShow - 2) {
            few[n++] = {4670u + 334u * i - 42u, 2, 0};  // (the outcome between two scans: the last 3 scans come after it)
        }
        few[n++] = {4670u + 334u * i, 0, 0};
    }
    CHECK(Replay(few, n, 30000, false).first_from_home != 0);  // (the count of the New takes them all: the test says something)
    CHECK_EQ(Replay(few, n, 30000, true).first_from_home, 0u);  // (the scans before the room's outcome set aside)
}

// The scans of the child of the logs from 4670 ms, one every 334 ms: 28, then it shuts its UDS down (2026-11-23 and 2026-11-25 on a New, 2026-12-06 on an Old:
// "(call 28)", then Shutdown); the room's outcome at outcome_ms, between two of them. Gives the number of events: 29 (28 if the outcome comes after the last scan).
static std::size_t Old28Scans(Event* ev, u32 outcome_ms) {
    std::size_t n = 0;
    for (u32 i = 0; i < 28; ++i) {  // (28 scans, as the child of the logs)
        const u32 at = 4670u + 334u * i;
        if (n == i && outcome_ms < at) {
            ev[n++] = {outcome_ms, 2, 0};  // (n == i: the outcome not placed yet)
        }
        ev[n++] = {at, 0, 0};
    }
    return n;
}

// The Old 3DS started from HOME with the room unreachable (the start from HOME of 2026-11-23, on an Old): the first attempt ends with "Could not connect" 5 s after
// the first frame; the count starts there. On an Old the child scans from its own start and stops after its 28th scan, so the notice comes only if the room's
// outcome comes before the 17th scan, about 5.3 s after the first (12 scans after it; with 8 before the 21st, about 6.7 s). Later, never: a false negative, on the
// harmless side (the player has the child's own description).
static void TestOldRoomUnreachable() {
    std::printf("Old: started from HOME, the room unreachable - the count starts at the failed attempt, and the child stops after 28 scans\n");
    Event ev[29];
    std::size_t n = Old28Scans(ev, 11340);  // (the first frame at 6340, "Could not connect to the room" 5 s later: after the 20th scan)
    const Run r = Replay(ev, n, 30000, true);
    // after 11340 only 8 scans, 11350 .. 13688 (the 28th): with 12 never (with 8: 13840, 2.5 s since the outcome, the last scan done)
    CHECK_EQ(r.first_from_home, 0u);  // (the room unreachable: the child stops before its 12th empty scan after the outcome)
    CHECK(!r.joined_ever);
    // the outcome in time, between the 16th scan (9680) and the 17th (10014): 12 scans after it, the notice at the 28th (13688), 3841 ms after the outcome
    n = Old28Scans(ev, 9847);
    CHECK_EQ(Replay(ev, n, 30000, true).first_from_home, 13688u);  // (the outcome before the 17th scan: the notice at the child's last scan)
    // ... a scan later, between the 17th and the 18th: 11 scans after it, never
    n = Old28Scans(ev, 10181);
    CHECK_EQ(Replay(ev, n, 30000, true).first_from_home, 0u);  // (the outcome after the 17th scan: 11 empty scans after it, never the notice)
}

// Where the room already has an outcome when the child scans (the New's early join, Joined at 0.25 s), waiting for it changes nothing: the start from HOME of the log
// gives the notice at the same millisecond. And a plugin that joins no room by itself (StopWaiting at the first frame) counts from the first scan, as before.
static void TestRoomOutcomeFirstIsAsBefore() {
    std::printf("the room's outcome before the first scan, or no room at all: the count of the New, unchanged\n");
    Event ev[29];
    ev[0] = {250, 2, 0};
    for (u32 i = 0; i < 28; ++i) {
        ev[1 + i] = {4741u + 334u * i, 0, 0};
    }
    CHECK_EQ(Replay(ev, 29, 20000, true).first_from_home, 8415u);
    CHECK_EQ(Replay(ev + 1, 28, 20000, false).first_from_home, 8415u);
    Event stop[29];
    std::size_t k = 0;
    for (u32 i = 0; i < 28; ++i) {
        if (i == 5) {
            stop[k++] = {6340, 3, 0};  // (the first frame, between the 5th scan at 6077 and the 6th: "Connect to room" is off - the scans before it count, as before)
        }
        stop[k++] = {4741u + 334u * i, 0, 0};
    }
    CHECK_EQ(Replay(stop, k, 20000, true).first_from_home, 8415u);
    // the outcome is kept once: a second one (the room lost and joined again) moves nothing
    Signal sig;
    sig.WaitForRoom();
    sig.OnScan(0, Clock(5000));
    sig.OnRoomOutcome(Clock(5100));
    sig.OnScan(0, Clock(5334));
    sig.OnRoomOutcome(Clock(9000));
    const Snapshot s = sig.Look();
    CHECK_EQ(s.room_ms, 5100u);
    CHECK_EQ(s.zero_before_room, 1u);
}

// Once per start: the notice marked as shown is never due again; a Join seen after it changes nothing of that.
static void TestOnce() {
    std::printf("once per start\n");
    Signal sig;
    for (u32 i = 0; i < kZeroScansToShow + 1; ++i) {
        sig.OnScan(0, Clock(5000 + 334 * i));  // (one scan more than the count asks, over more than the time it asks: 5000 .. 5000 + 334 * count)
    }
    const u32 after = 5000 + 334 * (kZeroScansToShow + 1);  // (read after the last scan)
    CHECK(Judge(sig.Look(), Clock(after)) == Verdict::FromHome);
    CHECK(Judge(sig.Look(), Clock(after)) == Verdict::FromHome);  // (asking again changes nothing: only MarkShown does)
    sig.MarkShown();
    CHECK(Judge(sig.Look(), Clock(after)) == Verdict::Shown);
    CHECK(Judge(sig.Look(), Clock(900000)) == Verdict::Shown);
    sig.OnScan(0, Clock(after + 400));
    CHECK(Judge(sig.Look(), Clock(after + 500)) == Verdict::Shown);
    sig.OnScan(1, Clock(after + 800));  // (a host is heard after all: a Join, whatever was shown)
    CHECK(Judge(sig.Look(), Clock(after + 900)) == Verdict::Joined);
}

// The counters stop at their cap: a child that scans for hours never wraps into "few"; the clock is never 0.
static void TestCaps() {
    std::printf("the counters stop at the cap, the clock is never 0\n");
    Signal sig;
    for (u32 i = 0; i < kCountCap + 100; ++i) {
        sig.OnScan(0, Clock(7000));
    }
    const Snapshot s = sig.Look();
    CHECK_EQ(s.scans, kCountCap);
    CHECK_EQ(s.zero_scans, kCountCap);
    CHECK_EQ(s.first_scan_ms, 7000u);  // (the first scan's clock is kept, never moved)
    CHECK_EQ(Clock(0), 1u);
    CHECK_EQ(Clock(0x100000000ull), 1u);   // (the low 32 bits are 0)
    CHECK_EQ(Clock(123456789012ull), static_cast<u32>(123456789012ull));
    // the first scan at 0 ms of a clock that reads 0 is 1 ms: a first scan is never "not yet"
    Signal fresh;
    fresh.OnScan(0, Clock(0));
    CHECK(fresh.Look().first_scan_ms != 0);
}

// The constants, held as they are in the header and in this file's comments.
static void TestConstants() {
    std::printf("the thresholds\n");
    CHECK_EQ(kZeroScansToShow, 12u);
    CHECK_EQ(kMinMsToShow, 2500u);
    // the logs' scan is 334 ms: the 12th ends 11 x 334 = 3674 ms after the first, past the time asked - at that cadence the count decides (4.0 s of looking)
    CHECK((kZeroScansToShow - 1) * 334u >= kMinMsToShow);
}

// The Join of 2026-12-07 19:09:39 (analysis/island-tour-3-console-2026-12-07/109/AzaharLink.log): the room Joined at 259 ms; the host of the real Download Play waited
// for the children of its guests (azl/dlp_child_wait.hpp, H5) and its game's first beacon came at 6937 ms; the child's empty scans ended at 3702 .. 6042 (the log),
// one every 334 ms, so the 9th at 6376, the 10th at 6710, the 11th at 7044 and the 12th at 7378 (the cadence). Here the host is heard one scan later than in the log,
// at the 12th: still a Join, no notice - the margin of the count of 12 (with 11: the notice at 7044; with 10 at 6710; with 8 at 6202, the log: 6211, the frame after).
static void TestJoinHeardAtTheTwelfthScan() {
    std::printf("the cadence of the Join of 2026-12-07, its host heard at the 12th scan (one later than in the log): a Join, never the notice\n");
    const Event ev[] = {{259, 2, 0},  {3702, 0, 0}, {4035, 0, 0}, {4369, 0, 0}, {4704, 0, 0}, {5038, 0, 0}, {5372, 0, 0}, {5706, 0, 0}, {6042, 0, 0},
                        {6376, 0, 0}, {6710, 0, 0}, {7044, 0, 0}, {7378, 0, 1}, {7396, 1, 0}};
    const std::size_t n = sizeof(ev) / sizeof(ev[0]);
    const Run later = Replay(ev, n, 60000);
    CHECK_EQ(later.first_from_home, 0u);
    CHECK(later.joined_ever);
    const Run later_waiting = Replay(ev, n, 60000, true);
    CHECK_EQ(later_waiting.first_from_home, 0u);  // (the same with the wait for the room: its outcome came first, at 259 ms)
    CHECK(later_waiting.joined_ever);
}

// The same Join as logged: the 10th empty scan ends at 6710, before the host's first beacon (6937); the 11th (7044) is the first that can hear it, and hears it.
// With 12 it is a Join, no notice, with a scan of margin (above); with 11 it was covered by 0.1 s, with 10 it had the notice at 6710 (0.23 s before the host).
static void TestJoinOf1207AsLogged() {
    std::printf("the Join of 2026-12-07 as logged, its host heard at the 11th scan: a Join, never the notice\n");
    const Event ev[] = {{259, 2, 0},  {3702, 0, 0}, {4035, 0, 0}, {4369, 0, 0}, {4704, 0, 0}, {5038, 0, 0}, {5372, 0, 0}, {5706, 0, 0}, {6042, 0, 0},
                        {6376, 0, 0}, {6710, 0, 0}, {7044, 0, 1}, {7062, 1, 0}};
    const std::size_t n = sizeof(ev) / sizeof(ev[0]);
    const Run as_logged = Replay(ev, n, 60000);
    CHECK_EQ(as_logged.first_from_home, 0u);
    CHECK(as_logged.joined_ever);
    const Run as_logged_waiting = Replay(ev, n, 60000, true);
    CHECK_EQ(as_logged_waiting.first_from_home, 0u);  // (the same with the wait for the room)
    CHECK(as_logged_waiting.joined_ever);
}

// The Old 3DS started from HOME, the room Joined with no host of the game in it (P17, part 2 of 2026-12-06: analysis/proposte-2026-12-04/prova-4-12/blocco3/
// p17-parte2/old/AzaharLink.log, its third start): 6 empty scans from 5052 ms before the room's outcome (Joined at 6922), then 8 empty scans after it, 7058 .. 9450;
// with 8 the notice came at 9459, the frame after the 8th. The notice paused the game, so the log has no scan after 9450 until 52 s: from there the test goes on at
// the cadence of the log's last scans, 342 ms ((9450 - 7058) / 7).
static void TestOldFromHomeOf1206() {
    std::printf("Old: the start from HOME of 2026-12-06 (the room Joined, no host in it) - the notice at the 12th empty scan after the room's outcome\n");
    const Event ev[] = {{5052, 0, 0}, {5386, 0, 0}, {5720, 0, 0}, {6054, 0, 0}, {6390, 0, 0}, {6723, 0, 0}, {6922, 2, 0}, {7058, 0, 0}, {7394, 0, 0}, {7743, 0, 0},
                        {8077, 0, 0}, {8414, 0, 0}, {8764, 0, 0}, {9099, 0, 0}, {9450, 0, 0},
                        {9792, 0, 0}, {10134, 0, 0}, {10476, 0, 0}, {10818, 0, 0}, {11160, 0, 0}};  // (from 9792: the cadence of the log's last scans)
    const std::size_t n = sizeof(ev) / sizeof(ev[0]);
    const Run r = Replay(ev, n, 30000, true);
    // the 12th empty scan after the outcome: 10818, 3896 ms after it - the count decides (with 8: 9450, 2528 ms after it; the log: 9459, the frame after)
    CHECK_EQ(r.first_from_home, 10818u);
    CHECK(!r.joined_ever);
}

int main() {
    TestHomeOfTheLog();
    TestJoinsOfTheLog();
    TestSlowJoin();
    TestAsymmetry();
    TestBothConditions();
    TestOnce();
    TestCaps();
    TestConstants();
    TestOldSlowRoom();
    TestOldRoomNoHost();
    TestOldRoomUnreachable();
    TestRoomOutcomeFirstIsAsBefore();
    TestJoinHeardAtTheTwelfthScan();
    TestJoinOf1207AsLogged();
    TestOldFromHomeOf1206();
    std::printf("child_home_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
