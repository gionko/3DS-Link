// The decisions between the room link and the game's session (azl/link_policy.hpp, azl/apt_sleep.hpp), run as
// scripts: a lost link against a pause of our own network thread, the schedule of the attempts to join again and
// what the room's answers to them mean, the screen messages, the sleep notification. These are the very classes
// the plugin runs; Tests/room_integration.cpp runs them against the real room server.
#include <cstdio>

#include "azl/apt_sleep.hpp"
#include "azl/link_policy.hpp"
#include "azl/room_members.hpp"
#include "azl/stall_memory.hpp"

#pragma GCC diagnostic ignored "-Wunused-function" // (support.hpp has helpers this test does not use)
#include "support.hpp"

using namespace azl;
using Error = RoomClient::Error;
using State = RoomClient::State;

static const Mac kMacA = {0x00, 0x1F, 0x32, 0x00, 0x00, 0x0A};
static const Mac kMacB = {0x00, 0x1F, 0x32, 0x00, 0x00, 0x0B};

static void TestLossGuard() {
    std::printf("loss guard: a lost link ends the session, unless our own pause caused it\n");
    LossGuard g;
    const u64 t = 100000;

    // what the room or the user ended is a loss, whatever the thread did before
    for (const Error e : {Error::RoomClosed, Error::HostKicked, Error::HostBanned, Error::None}) {
        CHECK(g.OnLeft(e, 5000, kMacA, "Nick", t) == LossGuard::Verdict::Drop);
        CHECK(!g.waiting());
    }
    // ENet gave up while the thread ran fine, or after a pause too short to be one
    CHECK(g.OnLeft(Error::LostConnection, 0, kMacA, "Nick", t) == LossGuard::Verdict::Drop);
    CHECK(g.OnLeft(Error::LostConnection, RoomClient::kStallMs - 1, kMacA, "Nick", t) == LossGuard::Verdict::Drop);
    // a pause of 2 to 10 s is put down to us
    CHECK(g.OnLeft(Error::LostConnection, RoomClient::kStallMs, kMacA, "Nick", t) == LossGuard::Verdict::Wait);
    CHECK(g.waiting());
    CHECK(g.OnLeft(Error::LostConnection, LossGuard::kLongStallMs, kMacA, "Nick", t) == LossGuard::Verdict::Wait);
    // ... a longer one is not: the other players gave up on us long ago
    CHECK(g.OnLeft(Error::LostConnection, LossGuard::kLongStallMs + 1, kMacA, "Nick", t) == LossGuard::Verdict::Drop);
    CHECK(!g.waiting());
    // the room ended it anyway
    CHECK(g.OnLeft(Error::LostConnection, 6000, kMacA, "Nick", t) == LossGuard::Verdict::Wait);
    CHECK(g.OnLeft(Error::RoomClosed, 6000, kMacA, "Nick", t) == LossGuard::Verdict::Drop);
    CHECK(!g.waiting());

    // the same member back in time: the session goes on, once
    CHECK(g.OnJoined(kMacA, "Nick", t) == LossGuard::Outcome::Nothing);
    CHECK(g.OnLeft(Error::LostConnection, 6000, kMacA, "Nick", t) == LossGuard::Verdict::Wait);
    CHECK(!g.Due(t + LossGuard::kRejoinMs));
    CHECK(g.OnJoined(kMacA, "Nick", t + 9000) == LossGuard::Outcome::Kept);
    CHECK(!g.waiting());
    CHECK(g.OnJoined(kMacA, "Nick", t + 9001) == LossGuard::Outcome::Nothing);
    // another MAC, another name, or too late: the session ends
    CHECK(g.OnLeft(Error::LostConnection, 6000, kMacA, "Nick", t) == LossGuard::Verdict::Wait);
    CHECK(g.OnJoined(kMacB, "Nick", t + 1000) == LossGuard::Outcome::Drop);
    CHECK(g.OnLeft(Error::LostConnection, 6000, kMacA, "Nick", t) == LossGuard::Verdict::Wait);
    CHECK(g.OnJoined(kMacA, "Nick-0B0A", t + 1000) == LossGuard::Outcome::Drop);
    CHECK(g.OnLeft(Error::LostConnection, 6000, kMacA, "Nick", t) == LossGuard::Verdict::Wait);
    CHECK(g.OnJoined(kMacA, "Nick", t + LossGuard::kRejoinMs + 1) == LossGuard::Outcome::Drop);
    CHECK(!g.waiting());

    // the room does not take us back in time: Due() says so once
    CHECK(g.OnLeft(Error::LostConnection, 6000, kMacA, "Nick", t) == LossGuard::Verdict::Wait);
    CHECK(!g.Due(t + 14999));
    CHECK(g.Due(t + LossGuard::kRejoinMs + 1));
    CHECK(!g.Due(t + 99999));
    CHECK(!g.waiting());
    // a wait that is ended by hand (the user switched the connection off)
    CHECK(g.OnLeft(Error::LostConnection, 6000, kMacA, "Nick", t) == LossGuard::Verdict::Wait);
    CHECK(g.Settle());
    CHECK(!g.Settle());
    CHECK(!g.Due(t + 99999));
    // a second loss starts its own clock
    CHECK(g.OnLeft(Error::LostConnection, 6000, kMacA, "Nick", t + 50000) == LossGuard::Verdict::Wait);
    CHECK(!g.Due(t + 50000 + 14000));
}

namespace {

/// Runs the policy the way the plugin's Tick does, once per call.
struct Script {
    RejoinPolicy policy;
    u64 launch = 0;
    bool want = true;
    bool automatic = true;
    u8 wifi = RejoinPolicy::kWifiConnected; ///< the network state byte of the shared page, as the test sets it

    RejoinPolicy::Step At(u64 now, State state, Error error) {
        RejoinPolicy::Input in;
        in.want_connected = want;
        in.state = state;
        in.error = error;
        in.now_ms = now;
        in.launch_ms = launch;
        in.nickname_automatic = automatic;
        in.wifi_state = wifi;
        return policy.Update(in);
    }
};

} // namespace

// The pauses LossGuard decides on (azl/stall_memory.hpp, what RoomClient::RecentStallMs gives): the longest one within the look-back, not the
// newest. A pause of 12 s, then one of 3 s before ENet gives up, is a loss of 12 s: the other players closed us long ago (the "ghost client").
static_assert(StallMemory::kWindowMs == LossGuard::kLookBackMs, "the pauses are kept as long as LossGuard looks back");
static void TestLongestPause() {
    std::printf("loss guard: a short pause after a long one does not hide it\n");
    const u64 t = 100000;
    const auto verdict = [](const StallMemory& m, u64 now) {
        LossGuard g;
        return g.OnLeft(Error::LostConnection, m.Recent(now, LossGuard::kLookBackMs), kMacA, "Nick", now);
    };
    {   // 12 s, then 3 s, then the loss: the 12 s
        StallMemory m;
        m.Note(12000, t);
        m.Note(3000, t + 5000);
        CHECK_EQ(m.Recent(t + 8000, LossGuard::kLookBackMs), 12000u);
        CHECK(verdict(m, t + 8000) == LossGuard::Verdict::Drop);
        CHECK_EQ(m.Recent(t + 8000, 4000), 3000u); // (a look-back that ends after the long one sees the short one)
    }
    {   // 3 s, then 12 s: the 12 s
        StallMemory m;
        m.Note(3000, t);
        m.Note(12000, t + 5000);
        CHECK_EQ(m.Recent(t + 9000, LossGuard::kLookBackMs), 12000u);
        CHECK(verdict(m, t + 9000) == LossGuard::Verdict::Drop);
    }
    {   // 12 s, more than the look-back, then 3 s: the 12 s is forgotten, the loss is put down to the 3 s
        StallMemory m;
        m.Note(12000, t);
        m.Note(3000, t + LossGuard::kLookBackMs + 5000);
        CHECK_EQ(m.Recent(t + LossGuard::kLookBackMs + 7000, LossGuard::kLookBackMs), 3000u);
        CHECK(verdict(m, t + LossGuard::kLookBackMs + 7000) == LossGuard::Verdict::Wait);
    }
    {   // 12 s, 3 s 30 s later, the loss 10 s after that: the 12 s is out of the look-back, the 3 s is not lost
        StallMemory m;
        m.Note(12000, t);
        m.Note(3000, t + 30000);
        CHECK_EQ(m.Recent(t + 40000, LossGuard::kLookBackMs), 3000u);
        CHECK(verdict(m, t + 40000) == LossGuard::Verdict::Wait);
    }
    {   // 15 s, 12 s 20 s later, 3 s 20 s after that, then the loss: the 15 s is too old, the 12 s is not
        StallMemory m;
        m.Note(15000, t);
        m.Note(12000, t + 20000);
        m.Note(3000, t + 40000);
        CHECK_EQ(m.Recent(t + 45000, LossGuard::kLookBackMs), 12000u);
        CHECK(verdict(m, t + 45000) == LossGuard::Verdict::Drop);
    }
    {   // one pause gives what it always gave, and only within the look-back asked for
        StallMemory m;
        CHECK_EQ(m.Recent(t, LossGuard::kLookBackMs), 0u);
        m.Note(2300, t);
        CHECK_EQ(m.Recent(t + 400, 5000), 2300u);
        CHECK_EQ(m.Recent(t + 400, 200), 0u);
        CHECK(verdict(m, t + 400) == LossGuard::Verdict::Wait);
        // a pause as long as the longest one takes its place (it ended later)
        m.Note(2300, t + 30000);
        CHECK_EQ(m.Recent(t + 50000, LossGuard::kLookBackMs), 2300u);
        // a new attempt forgets them all
        m.Clear();
        CHECK_EQ(m.Recent(t + 50000, LossGuard::kLookBackMs), 0u);
        m.Note(2500, t + 51000);
        CHECK_EQ(m.Recent(t + 52000, LossGuard::kLookBackMs), 2500u);
    }
}

static void TestRejoinSchedule() {
    std::printf("rejoin policy: a failed attempt is followed by the next one 2 s after it began, always\n");
    Script s;
    s.launch = 0;
    // attempts at once, then every 2 s: a failed attempt leaves the client idle with its error (no growing interval:
    // 0.1.15 waited 2, 4, 6, 8 and then 10 s)
    const u64 base = 1000000;
    u32 attempts = 0;
    u64 last = 0;
    for (u64 dt = 0; dt <= 60000; dt += 100) {
        const RejoinPolicy::Step step = s.At(base + dt, State::Idle, Error::CouldNotConnect);
        CHECK(step.alive);
        CHECK(step.wifi == RejoinPolicy::WifiNote::None);
        if (step.connect) {
            CHECK(attempts == 0 ? dt == 0 : dt - last == RejoinPolicy::kRetryMs);
            last = dt;
            ++attempts;
            CHECK_EQ(s.policy.attempts(), attempts);
        }
    }
    CHECK_EQ(attempts, 31u); // 0, 2, 4 ... 60 s
    CHECK_EQ(s.policy.NextAttemptInMs(base + 60000 + 500), 1500u);
    // once the link is healthy it starts over, and the number of attempts too
    s.At(base + 70000, State::Joined, Error::None);
    CHECK_EQ(s.policy.attempts(), 0u);
}

static void TestRejoinAfterLoss() {
    std::printf("rejoin policy: our own old link is still listed for a while: wait, do not change who we are\n");
    Script s;
    s.launch = 0;
    const u64 base = 1000000; // (long after the launch: no launch grace)
    s.At(base - 1000, State::Joined, Error::None);
    s.policy.NoteJoined();
    s.policy.NoteLoss(base);

    // the first attempt is at once (the link was healthy for long), the room says the old member is there
    u32 attempts = 0, said = 0;
    u64 times[32] = {};
    for (u64 dt = 0; dt < 35000; dt += 100) {
        const RejoinPolicy::Step step = s.At(base + dt, State::Idle, dt == 0 ? Error::LostConnection : Error::NameCollision);
        CHECK(step.alive);
        said += step.note == RejoinPolicy::Note::OldLink;
        CHECK(step.note != RejoinPolicy::Note::NameTaken && step.note != RejoinPolicy::Note::MacTaken);
        if (step.connect && attempts < 32) {
            times[attempts++] = dt;
        }
    }
    CHECK_EQ(said, 1u);
    CHECK(s.policy.prefer_real_mac());       // no identity flip
    CHECK(!s.policy.nickname_suffixed());
    CHECK(!s.policy.gave_up());
    CHECK_EQ(attempts, 18u);                  // 0, 2, 4 ... 34 s: every 2 s through the 35 s the old link may be listed
    for (u32 i = 0; i < 18; ++i) {
        CHECK_EQ(times[i], 2000u * i);
    }
    CHECK(s.policy.InOldLinkWindow(base + 34999));
    CHECK(!s.policy.InOldLinkWindow(base + 35000));

    // every error the room gives for a member that is already there is waited out inside the window ...
    for (const Error e : {Error::NameCollision, Error::MacCollision, Error::ConsoleIdCollision, Error::RoomIsFull}) {
        Script w;
        w.At(base - 1000, State::Joined, Error::None);
        w.policy.NoteLoss(base);
        const RejoinPolicy::Step step = w.At(base + 20000, State::Idle, e);
        CHECK(step.alive && step.connect);
        CHECK(w.policy.prefer_real_mac() && !w.policy.nickname_suffixed() && !w.policy.gave_up());
    }
    // ... but one that has nothing to do with it is not
    for (const Error e : {Error::WrongPassword, Error::WrongVersion, Error::HostBanned, Error::HostKicked}) {
        Script w;
        w.At(base - 1000, State::Joined, Error::None);
        w.policy.NoteLoss(base);
        CHECK(!w.At(base + 1000, State::Idle, e).alive);
        CHECK(w.policy.gave_up());
    }
    // after the window the old rules apply: the identity changes once, then it is over
    {
        Script w;
        w.At(base - 1000, State::Joined, Error::None);
        w.policy.NoteLoss(base);
        RejoinPolicy::Step step = w.At(base + 36000, State::Idle, Error::MacCollision);
        CHECK(step.alive && step.note == RejoinPolicy::Note::MacTaken && step.connect);
        CHECK(!w.policy.prefer_real_mac());
        step = w.At(base + 36100, State::Idle, Error::NameCollision);
        CHECK(step.alive && step.note == RejoinPolicy::Note::NameTaken);
        CHECK(w.policy.nickname_suffixed());
        step = w.At(base + 36200, State::Idle, Error::ConsoleIdCollision);
        CHECK(!step.alive);
        CHECK(w.policy.gave_up());
        CHECK(!w.At(base + 36300, State::Idle, Error::None).alive); // (stays given up)
    }
    // a nickname the user chose is not suffixed: the collision is fatal after the window
    {
        Script w;
        w.automatic = false;
        w.At(base - 1000, State::Joined, Error::None);
        w.policy.NoteLoss(base);
        CHECK(!w.At(base + 40000, State::Idle, Error::NameCollision).alive);
    }
    // a join ends the window
    {
        Script w;
        w.At(base - 1000, State::Joined, Error::None);
        w.policy.NoteLoss(base);
        w.policy.NoteJoined();
        CHECK(!w.policy.InOldLinkWindow(base + 1000));
        CHECK(!w.At(base + 1000, State::Idle, Error::ConsoleIdCollision).alive);
    }
}

static void TestRejoinLaunch() {
    std::printf("rejoin policy: right after the launch the room may still list this console from the game before\n");
    const u64 launch = 5000;
    Script s;
    s.launch = launch;
    // MAC taken: the room-assigned one at once; a nickname from the console is suffixed; then collisions are retried
    // for 45 s from the launch and fatal after that
    RejoinPolicy::Step step = s.At(launch + 1000, State::Idle, Error::MacCollision);
    CHECK(step.alive && step.connect && step.note == RejoinPolicy::Note::MacTaken);
    step = s.At(launch + 1100, State::Idle, Error::NameCollision);
    CHECK(step.alive && step.connect && step.note == RejoinPolicy::Note::NameTaken);
    step = s.At(launch + 1200, State::Idle, Error::ConsoleIdCollision);
    CHECK(step.alive); // (the schedule decides when)
    step = s.At(launch + 44000, State::Idle, Error::ConsoleIdCollision);
    CHECK(step.alive && step.connect);
    CHECK(!s.At(launch + 45000, State::Idle, Error::ConsoleIdCollision).alive);
    CHECK(s.policy.gave_up());
    // the room being full is fatal, also in the grace time (as it always was)
    Script f;
    f.launch = launch;
    CHECK(!f.At(launch + 1000, State::Idle, Error::RoomIsFull).alive);
}

/// 1.1.4, route B (spec 8 D-B9): the prepared Download Play child holds its identity for HoldIdentity's ms from the launch - a name, MAC or console id
/// collision is tried again with the console's MAC and the name unsuffixed, on the usual 2 s schedule, said once - and past it the rules of
/// TestRejoinLaunch. Without HoldIdentity (every other title) nothing changes; a loss of our own link (OldLink) and the errors that are no collision
/// are not held.
static void TestRejoinHold() {
    std::printf("rejoin policy: the prepared Download Play child keeps the console's MAC and name for 8 s (route B)\n");
    const u64 launch = 5000;
    {
        Script s;
        s.launch = launch;
        CHECK_EQ(s.policy.hold_ms(), 0u);
        s.policy.HoldIdentity(8000);
        CHECK_EQ(s.policy.hold_ms(), 8000u);
        u32 said = 0, attempts = 0;
        u64 times[16] = {};
        const Error errors[3] = {Error::MacCollision, Error::NameCollision, Error::ConsoleIdCollision};
        for (u64 dt = 0; dt < 8000; dt += 100) {
            const RejoinPolicy::Step step = s.At(launch + dt, State::Idle, dt == 0 ? Error::None : errors[(dt / 100) % 3]);
            CHECK(step.alive);
            CHECK(step.note != RejoinPolicy::Note::MacTaken && step.note != RejoinPolicy::Note::NameTaken);
            said += step.note == RejoinPolicy::Note::HeldIdentity;
            if (step.connect && attempts < 16) {
                times[attempts++] = dt;
            }
            CHECK(s.policy.prefer_real_mac());   // the console's MAC all along
            CHECK(!s.policy.nickname_suffixed());  // the name with no suffix
        }
        CHECK_EQ(said, 1u);
        CHECK_EQ(attempts, 4u);  // 0, 2, 4, 6 s: the usual schedule
        for (u32 i = 0; i < 4; ++i) {
            CHECK_EQ(times[i], 2000u * i);
        }
        CHECK(!s.policy.gave_up());
        // the edge: 7999 ms held, 8000 ms the rules of before (the MAC the room hands out, then the suffix)
        Script e;
        e.launch = launch;
        e.policy.HoldIdentity(8000);
        CHECK(e.At(launch + 7999, State::Idle, Error::MacCollision).note == RejoinPolicy::Note::HeldIdentity);
        CHECK(e.policy.prefer_real_mac());
        RejoinPolicy::Step step = e.At(launch + 8000, State::Idle, Error::MacCollision);
        CHECK(step.alive && step.connect && step.note == RejoinPolicy::Note::MacTaken);
        CHECK(!e.policy.prefer_real_mac());
        step = e.At(launch + 8100, State::Idle, Error::NameCollision);
        CHECK(step.alive && step.connect && step.note == RejoinPolicy::Note::NameTaken);
        CHECK(e.policy.nickname_suffixed());
        // at 8.5 s, from the start of the test above
        RejoinPolicy::Step late = s.At(launch + 8500, State::Idle, Error::MacCollision);
        CHECK(late.alive && late.note == RejoinPolicy::Note::MacTaken);
        CHECK(!s.policy.prefer_real_mac());
    }
    // each collision alone at 0, 2 and 6 s: the same identity, a new attempt 2 s after the last
    for (const Error err : {Error::MacCollision, Error::NameCollision, Error::ConsoleIdCollision}) {
        Script s;
        s.launch = launch;
        s.policy.HoldIdentity(8000);
        CHECK(s.At(launch, State::Idle, Error::None).connect);
        for (const u64 dt : {2000u, 6000u}) {
            const RejoinPolicy::Step step = s.At(launch + dt, State::Idle, err);
            CHECK(step.alive && step.connect);
            CHECK(s.policy.prefer_real_mac() && !s.policy.nickname_suffixed());
            CHECK(!s.At(launch + dt + 100, State::Idle, err).connect);  // (not before the 2 s)
        }
        CHECK(!s.policy.gave_up());
    }
    // what is no collision and no full room is not held: a wrong password gives up at once, so does a banned host
    for (const Error err : {Error::WrongPassword, Error::HostBanned}) {
        Script s;
        s.launch = launch;
        s.policy.HoldIdentity(8000);
        CHECK(!s.At(launch + 1000, State::Idle, err).alive);
        CHECK(s.policy.gave_up());
    }
    // a full room is held like a collision: Azahar's room checks its slots before any collision, so the 3DS Link app still listed in the
    // last slot is answered RoomIsFull. The same MAC and name, a new attempt 2 s after the last, said once; past the hold it gives up as before
    {
        Script s;
        s.launch = launch;
        s.policy.HoldIdentity(8000);
        CHECK(s.At(launch, State::Idle, Error::None).connect);
        RejoinPolicy::Step step = s.At(launch + 1000, State::Idle, Error::RoomIsFull);
        CHECK(step.alive && !step.connect && step.note == RejoinPolicy::Note::HeldIdentity);  // the full room at 1 s: held, not given up
        u32 attempts = 0;
        for (const u64 dt : {2000u, 4000u, 6000u, 7999u}) {
            step = s.At(launch + dt, State::Idle, Error::RoomIsFull);
            CHECK(step.alive && step.note == RejoinPolicy::Note::None);
            attempts += step.connect;
            CHECK(s.policy.prefer_real_mac() && !s.policy.nickname_suffixed());
        }
        CHECK_EQ(attempts, 3u);  // 2, 4, 6 s (7999 ms: not before the 2 s)
        CHECK(!s.policy.gave_up());
        CHECK(!s.At(launch + 8000, State::Idle, Error::RoomIsFull).alive);  // past the hold: fatal, as for every other title
        CHECK(s.policy.gave_up());
    }
    // a loss of our own link comes first: OldLink, not HeldIdentity
    {
        Script s;
        s.launch = launch;
        s.policy.HoldIdentity(8000);
        s.At(launch + 100, State::Joined, Error::None);
        s.policy.NoteJoined();
        s.policy.NoteLoss(launch + 1000);
        const RejoinPolicy::Step step = s.At(launch + 1500, State::Idle, Error::NameCollision);
        CHECK(step.alive && step.note == RejoinPolicy::Note::OldLink);
    }
    // without HoldIdentity: as before (TestRejoinLaunch), the MAC given up at the first collision
    {
        Script s;
        s.launch = launch;
        const RejoinPolicy::Step step = s.At(launch + 1000, State::Idle, Error::MacCollision);
        CHECK(step.note == RejoinPolicy::Note::MacTaken);
        CHECK(!s.policy.prefer_real_mac());
    }
}

/// After a MacCollision the console joins with a MAC the room hands out (Azahar's GenerateMacAddress draws a new one at each join). The
/// attempts after a loss ask the room for that same MAC again within the window of our own old link, so that LossGuard, which keeps the game's
/// session only for the same member, can keep it. Past the window none is asked, and a MacCollision on it past the window forgets it: never
/// a reason to give up.
static void TestRejoinRoomMac() {
    std::printf("rejoin policy: with a room-assigned MAC, a rejoin after a loss asks the room for the same one again\n");
    static const Mac kConsole = {0x00, 0x1F, 0x32, 0x00, 0x00, 0x0C};
    static const Mac kRoomA = {0x12, 0x34, 0x56, 0x00, 0x00, 0xA1};  // (what the room hands out)
    static const Mac kRoomB = {0x12, 0x34, 0x56, 0x00, 0x00, 0xB2};
    // the room as Azahar's HandleJoinRequest: the MAC asked for (when it is free), else one of its own
    const auto granted = [](const Mac& asked, const Mac& fresh) { return asked == kNoPreferredMac ? fresh : asked; };
    const u64 launch = 5000;
    const u64 t = launch + 200000;  // (in the game, long after the launch grace)
    {
        // the launch with the ghost of the game before (the name, then the MAC), then a 4 s pause of the network thread in the game
        Script s;
        s.launch = launch;
        LossGuard g;
        CHECK(s.policy.PreferredMac(launch, kConsole) == kConsole);
        CHECK(s.At(launch + 1000, State::Idle, Error::NameCollision).note == RejoinPolicy::Note::NameTaken);
        CHECK(s.At(launch + 1100, State::Idle, Error::MacCollision).note == RejoinPolicy::Note::MacTaken);
        CHECK(s.policy.PreferredMac(launch + 1100, kConsole) == kNoPreferredMac);  // (no loss: the room hands one out)
        const Mac first = granted(kNoPreferredMac, kRoomA);
        s.At(launch + 1500, State::Joined, Error::None);
        s.policy.NoteJoined(first);
        CHECK(g.OnLeft(Error::LostConnection, 4000, first, "Nick-000C", t) == LossGuard::Verdict::Wait);
        s.policy.NoteLoss(t);
        const RejoinPolicy::Step step = s.At(t, State::Idle, Error::LostConnection);
        CHECK(step.alive && step.connect);
        const Mac asked = s.policy.PreferredMac(t, kConsole);
        CHECK(asked == kRoomA);  // the room's MAC of before, not a new one
        const Mac again = granted(asked, kRoomB);
        s.At(t + 300, State::Joined, Error::None);
        s.policy.NoteJoined(again);
        CHECK(g.OnJoined(again, "Nick-000C", t + 300) == LossGuard::Outcome::Kept);  // the same member: the game's session goes on
        CHECK(!s.policy.prefer_real_mac() && !s.policy.gave_up());
        // a second loss: the same MAC again
        s.policy.NoteLoss(t + 100000);
        CHECK(s.policy.PreferredMac(t + 100000, kConsole) == kRoomA);
    }
    {
        // the room still lists our old link with that MAC: waited out as our own old link through the 35 s, always asking for it ...
        Script s;
        s.launch = launch;
        CHECK(s.At(launch + 1000, State::Idle, Error::MacCollision).note == RejoinPolicy::Note::MacTaken);
        s.At(launch + 1500, State::Joined, Error::None);
        s.policy.NoteJoined(kRoomA);
        s.policy.NoteLoss(t);
        u32 said = 0, asked_a = 0, attempts = 0;
        for (u64 dt = 0; dt < 35000; dt += 100) {
            const RejoinPolicy::Step step = s.At(t + dt, State::Idle, dt == 0 ? Error::LostConnection : Error::MacCollision);
            CHECK(step.alive);
            CHECK(step.note != RejoinPolicy::Note::MacTaken);
            said += step.note == RejoinPolicy::Note::OldLink;
            if (step.connect) {
                ++attempts;
                asked_a += s.policy.PreferredMac(t + dt, kConsole) == kRoomA;
            }
        }
        CHECK_EQ(said, 1u);
        CHECK_EQ(attempts, 18u);  // 0, 2 ... 34 s: the usual schedule
        CHECK_EQ(asked_a, 18u);   // ... always with the MAC of before
        // ... and the 36th second: the attempt of 34 s answered MacCollision past the window (someone else has that MAC now): forgotten,
        // the next attempt at once with the MAC the room hands out - never given up
        RejoinPolicy::Step step = s.At(t + 35000, State::Idle, Error::MacCollision);
        CHECK(step.alive && step.connect && step.note == RejoinPolicy::Note::MacTaken);  // the room MAC taken past the window: forgotten, not given up
        CHECK(!s.policy.gave_up());
        step = s.At(t + 35100, State::Idle, Error::MacCollision);  // (the same answer seen again before the attempt asks)
        CHECK(step.alive && !step.connect && step.note == RejoinPolicy::Note::None);
        CHECK(s.policy.PreferredMac(t + 35100, kConsole) == kNoPreferredMac);
        CHECK(!s.policy.gave_up());
        s.At(t + 36000, State::Joined, Error::None);
        s.policy.NoteJoined(kRoomB);
        s.policy.NoteLoss(t + 90000);
        CHECK(s.policy.PreferredMac(t + 90000, kConsole) == kRoomB);  // the new one is remembered in its place
    }
    {
        // past the window, or with no loss, none is asked: the room hands one out (as before)
        Script s;
        s.launch = launch;
        s.At(launch + 1000, State::Idle, Error::MacCollision);
        s.At(launch + 1500, State::Joined, Error::None);
        s.policy.NoteJoined(kRoomA);
        CHECK(s.policy.PreferredMac(t, kConsole) == kNoPreferredMac);  // no loss
        s.policy.NoteLoss(t);
        CHECK(s.policy.PreferredMac(t + RejoinPolicy::kOldLinkMs - 1, kConsole) == kRoomA);
        CHECK(s.policy.PreferredMac(t + RejoinPolicy::kOldLinkMs, kConsole) == kNoPreferredMac);  // the window's end
        // a MacCollision after asking for none is not ours to forget: the rules of before (the launch grace is over: given up)
        CHECK(!s.At(t + RejoinPolicy::kOldLinkMs, State::Idle, Error::MacCollision).alive);
    }
    {
        // the console's own MAC is asked whatever happened, and only a room-assigned one is remembered
        Script s;
        s.launch = launch;
        s.At(launch + 1500, State::Joined, Error::None);
        s.policy.NoteJoined(kConsole);
        s.policy.NoteLoss(t);
        CHECK(s.policy.PreferredMac(t, kConsole) == kConsole);
        CHECK(s.policy.PreferredMac(t + 100000, kConsole) == kConsole);
        CHECK(s.At(t + 100000, State::Idle, Error::MacCollision).note == RejoinPolicy::Note::MacTaken);
        CHECK(s.policy.PreferredMac(t + 100000, kConsole) == kNoPreferredMac);  // (the console's was never remembered as the room's)
        // the join that does not say its MAC remembers nothing
        Script n;
        n.launch = launch;
        n.At(launch + 1000, State::Idle, Error::MacCollision);
        n.At(launch + 1500, State::Joined, Error::None);
        n.policy.NoteJoined();
        n.policy.NoteLoss(t);
        CHECK(n.policy.PreferredMac(t, kConsole) == kNoPreferredMac);
    }
}

static void TestRejoinUser() {
    std::printf("rejoin policy: the user's switch, the network layer that will not start\n");
    Script s;
    s.launch = 0;
    const u64 t = 1000000;
    // switched off: a client that is not idle is stopped; nothing is tried
    s.want = false;
    RejoinPolicy::Step step = s.At(t, State::Joined, Error::None);
    CHECK(step.disconnect && !step.connect && step.alive);
    step = s.At(t + 10, State::Idle, Error::LostConnection);
    CHECK(!step.disconnect && !step.connect && step.alive);
    // switched on again: the last error is forgotten and the attempt is at once
    s.want = true;
    step = s.At(t + 5000, State::Idle, Error::LostConnection);
    CHECK(step.clear_error && step.connect && step.alive);
    // a fatal error given up on is forgotten by switching off and on
    CHECK(!s.At(t + 6000, State::Idle, Error::WrongPassword).alive);
    s.want = false;
    CHECK(s.At(t + 7000, State::Idle, Error::WrongPassword).alive);
    CHECK(!s.policy.gave_up());
    s.want = true;
    step = s.At(t + 8000, State::Idle, Error::WrongPassword);
    CHECK(step.clear_error && step.alive && step.connect);

    // the network layer that will not start: three tries, then it is over; no address: at once
    Script n;
    n.launch = 0;
    CHECK(n.At(t, State::Idle, Error::None).connect);
    CHECK(n.policy.AttemptFailed(true));
    CHECK_EQ(n.policy.failures(), 1u);
    CHECK(n.At(t + 2000, State::Idle, Error::None).connect);
    CHECK(n.policy.AttemptFailed(true));
    CHECK(n.At(t + 4000, State::Idle, Error::None).connect);
    CHECK(!n.policy.AttemptFailed(true));
    CHECK(n.policy.gave_up());
    CHECK(!n.At(t + 12000, State::Idle, Error::None).alive);
    Script h;
    CHECK(h.At(t, State::Idle, Error::None).connect);
    CHECK(!h.policy.AttemptFailed(false));
    // sockets that came up reset the count
    Script r;
    CHECK(r.At(t, State::Idle, Error::None).connect);
    CHECK(r.policy.AttemptFailed(true));
    r.policy.NetworkReady();
    CHECK_EQ(r.policy.failures(), 0u);

    // a wake-up: the next attempt is at once and the schedule starts over
    Script w;
    w.At(t, State::Idle, Error::CouldNotConnect);
    w.At(t + 2000, State::Idle, Error::CouldNotConnect);
    w.At(t + 4000, State::Idle, Error::CouldNotConnect);
    CHECK(!w.At(t + 4500, State::Idle, Error::CouldNotConnect).connect);
    w.policy.ResetBackoff();
    CHECK(w.At(t + 4600, State::Idle, Error::CouldNotConnect).connect);
    CHECK(!w.At(t + 6000, State::Idle, Error::CouldNotConnect).connect);
    CHECK(w.At(t + 6600, State::Idle, Error::CouldNotConnect).connect);
}

// The console's WiFi (the network state byte of the shared page): while it is down no attempt is made, the byte is read
// every 500 ms, and the moment it says "connected" again the attempt is at once (spec: PROVA 1 wasted 3.4 s on average
// after the WiFi was back and made 16 failing attempts out of 17 while it was down).
static void TestRejoinWifi() {
    std::printf("rejoin policy: no attempt while the WiFi is down, one at once when it is back, then every 2 s\n");
    const u64 t = 1000000;
    {
        // WiFi up and down: attempts run until the byte is looked at, none while it is down, one the instant it is back
        Script s;
        s.launch = 0;
        s.At(t, State::Joined, Error::None); // (seen connected)
        u32 connects_while_down = 0, down_notes = 0, back_notes = 0;
        u64 down_noted_at = 0, back_noted_at = 0, first_attempt_after = 0;
        s.wifi = 1;                          // the access point is gone (0 off, 1 associating, 5 the back-off: all "down")
        const u64 dropped = t + 100;
        bool seen_down = false;
        for (u64 dt = 100; dt <= 20000; dt += 50) {
            const RejoinPolicy::Step step = s.At(t + dt, State::Idle, Error::LostConnection);
            if (step.wifi == RejoinPolicy::WifiNote::Down) {
                ++down_notes;
                down_noted_at = t + dt;
                seen_down = true;
                CHECK_EQ(step.wifi_state, 1u);
            }
            if (seen_down && step.connect) {
                ++connects_while_down;
            }
            CHECK(step.alive);
        }
        CHECK_EQ(down_notes, 1u);             // said once
        CHECK_EQ(connects_while_down, 0u);    // 20 s of silence
        CHECK(s.policy.waiting_for_wifi());
        CHECK(down_noted_at - dropped <= RejoinPolicy::kWifiPollMs + 50);   // looked at within 500 ms
        // back: the next look finds it, the attempt is in the same call
        s.wifi = RejoinPolicy::kWifiConnected;
        const u64 back = t + 20000;
        for (u64 dt = 0; dt <= 7000; dt += 50) {
            const RejoinPolicy::Step step = s.At(back + dt, State::Idle, Error::NetworkUnavailable);
            if (step.wifi == RejoinPolicy::WifiNote::Back) {
                ++back_notes;
                back_noted_at = back + dt;
                CHECK(step.connect);          // at once
                CHECK(step.wifi_down_ms >= 19000 && step.wifi_down_ms <= 20000);
            } else if (step.connect && first_attempt_after == 0) {
                first_attempt_after = back + dt;
            }
        }
        CHECK_EQ(back_notes, 1u);
        CHECK(back_noted_at - back <= RejoinPolicy::kWifiPollMs);              // within one look
        CHECK(!s.policy.waiting_for_wifi());
        CHECK_EQ(first_attempt_after - back_noted_at, 2000u);                   // the retry is 2 s after that one
    }
    {
        // the retry every 2 s goes on while the attempts keep failing with the WiFi up, and stops at once when it drops again
        Script s;
        s.At(t, State::Joined, Error::None);
        u64 last = 0;
        u32 attempts = 0;
        for (u64 dt = 0; dt < 6000; dt += 100) {
            const RejoinPolicy::Step step = s.At(t + dt, State::Idle, Error::CouldNotConnect);
            if (step.connect) {
                CHECK(attempts == 0 || t + dt - last == 2000);
                last = t + dt;
                ++attempts;
            }
        }
        CHECK_EQ(attempts, 3u);
        s.wifi = 0;
        u32 more = 0;
        for (u64 dt = 6000; dt < 30000; dt += 100) {
            more += s.At(t + dt, State::Idle, Error::CouldNotConnect).connect ? 1 : 0;
        }
        CHECK(more <= 1);                    // (at most the one that was due before the byte was looked at)
        s.wifi = 2;
        CHECK(s.At(t + 30000, State::Idle, Error::CouldNotConnect).connect);   // back: at once
    }
    {
        // terminal errors do not retry, WiFi or not; the user's switch ends everything
        for (const Error e : {Error::WrongPassword, Error::WrongVersion, Error::HostKicked, Error::HostBanned}) {
            Script s;
            s.At(t, State::Joined, Error::None);
            s.wifi = 0;
            s.At(t + 1000, State::Idle, Error::None);          // (waiting for the WiFi)
            s.wifi = 2;
            const RejoinPolicy::Step step = s.At(t + 5000, State::Idle, e);
            CHECK(!step.alive && !step.connect);                // no attempt now that it is back
            CHECK(s.policy.gave_up());
        }
        Script s;
        s.At(t, State::Joined, Error::None);
        s.wifi = 0;
        s.At(t + 1000, State::Idle, Error::LostConnection);
        s.At(t + 1600, State::Idle, Error::LostConnection);
        CHECK(s.policy.waiting_for_wifi());
        s.want = false;                                         // "Connect to room" off: nothing is waited for
        s.At(t + 2000, State::Idle, Error::LostConnection);
        CHECK(!s.policy.waiting_for_wifi());
        s.wifi = 2;
        s.want = false;
        CHECK(!s.At(t + 5000, State::Idle, Error::LostConnection).connect);
    }
    {
        // a byte that never read "connected" holds nothing back (a console where it means something else is not locked out),
        // and gates from the moment it reads it
        Script s;
        s.wifi = 0;
        u32 attempts = 0;
        for (u64 dt = 0; dt < 10000; dt += 100) {
            attempts += s.At(t + dt, State::Idle, Error::NetworkUnavailable).connect ? 1 : 0;
        }
        CHECK_EQ(attempts, 5u);              // 0, 2, 4, 6, 8 s as if the byte was not there
        CHECK(!s.policy.waiting_for_wifi());
        s.wifi = 2;
        s.At(t + 10000, State::Idle, Error::NetworkUnavailable);
        s.wifi = 5;
        u32 later = 0;
        for (u64 dt = 10100; dt < 30000; dt += 100) {
            later += s.At(t + dt, State::Idle, Error::NetworkUnavailable).connect ? 1 : 0;
        }
        CHECK(later <= 1);                   // now it is known to mean something
        CHECK(s.policy.waiting_for_wifi());
    }
    {
        // the byte is read every 500 ms: a dip between two looks is not seen
        Script s;
        s.At(t, State::Idle, Error::CouldNotConnect);          // look at t (the first attempt)
        s.wifi = 0;
        const RejoinPolicy::Step early = s.At(t + 100, State::Idle, Error::CouldNotConnect);
        CHECK(early.wifi == RejoinPolicy::WifiNote::None && !s.policy.waiting_for_wifi()); // (not looked at yet)
        s.wifi = 2;
        s.At(t + 400, State::Idle, Error::CouldNotConnect);
        s.At(t + 600, State::Idle, Error::CouldNotConnect);
        CHECK(!s.policy.waiting_for_wifi());
        // a drop that is still there at the next look is seen, and only then: not at t+1000 (the look at t+600 saw 2), at t+1100
        s.wifi = 0;
        const RejoinPolicy::Step between = s.At(t + 1000, State::Idle, Error::CouldNotConnect);
        CHECK(between.wifi == RejoinPolicy::WifiNote::None && !s.policy.waiting_for_wifi());
        const RejoinPolicy::Step seen = s.At(t + 1100, State::Idle, Error::CouldNotConnect);
        CHECK(seen.wifi == RejoinPolicy::WifiNote::Down && s.policy.waiting_for_wifi());
        s.wifi = 2;
        const RejoinPolicy::Step back = s.At(t + 1700, State::Idle, Error::CouldNotConnect); // (the look after that one)
        CHECK(back.wifi == RejoinPolicy::WifiNote::Back && !s.policy.waiting_for_wifi());
        // ... and the wake-up reads it again at once
        s.At(t + 2000, State::Idle, Error::CouldNotConnect);   // (look at t+1700 .. next at t+2200)
        s.wifi = 0;
        s.policy.ResetBackoff();
        const RejoinPolicy::Step step = s.At(t + 2050, State::Idle, Error::CouldNotConnect);
        CHECK(step.wifi == RejoinPolicy::WifiNote::Down && !step.connect);
    }
}

static void TestAnnouncer() {
    std::printf("announcer: at most one message every 5 s, the newest one that came too soon is kept\n");
    Announcer a;
    CHECK(a.Offer("first", 1000) == "first");
    CHECK(a.Offer("second", 3000).empty());
    CHECK(a.Poll(5999).empty());
    CHECK(a.Offer("third", 4000).empty());      // replaces the second
    CHECK(a.Poll(6000) == "third");
    CHECK(a.Poll(6001).empty());                 // (once)
    CHECK(a.Offer("fourth", 8000).empty());      // 2 s after the last one
    CHECK(a.Poll(11000) == "fourth");
    CHECK(a.Offer("fifth", 30000) == "fifth");   // a quiet time: at once
    CHECK(a.Poll(60000).empty());
}

static void TestSleepWatch() {
    std::printf("sleep watch: the notifications, the framework's events, a sleep that was missed, one that never came\n");
    {
        // the game's notifications: sleep begins, then wake-up; the framework's events say the same afterwards
        SleepWatch w;
        CHECK(!w.sleeping());
        w.Enter(1000, true);
        CHECK(w.sleeping());
        SleepWatch::Result r = w.Update(1100, 1, 0, true);
        CHECK(!r.woke && !r.missed && !r.timed_out && w.sleeping());
        w.Woke();
        r = w.Update(1200, 1, 0, true);
        CHECK(r.apt_wake && r.woke && !w.sleeping());
        r = w.Update(1300, 1, 1, true);        // (the same wake-up, by the other road: nothing to do twice)
        CHECK(r.fw_wake && !r.woke && !r.missed);
        r = w.Update(1400, 1, 1, true);
        CHECK(!r.apt_wake && !r.fw_wake && !r.woke);
    }
    {
        // the framework's wake-up first
        SleepWatch w;
        w.Enter(1000, true);
        SleepWatch::Result r = w.Update(1100, 1, 1, true);
        CHECK(r.fw_wake && r.woke && !r.missed && !w.sleeping());
        w.Woke();
        r = w.Update(1200, 1, 1, true);
        CHECK(r.apt_wake && !r.woke);
    }
    {
        // sleep_stop off: sleeps are counted and nothing is tracked
        SleepWatch w;
        w.Enter(1000, false);
        CHECK(!w.sleeping());
        SleepWatch::Result r = w.Update(1100, 1, 1, false);
        CHECK(r.fw_wake && !r.woke && !r.missed);
    }
    {
        // the game's notifications are not seen at all: the framework's enter and exit say the console slept
        SleepWatch w;
        SleepWatch::Result r = w.Update(5000, 1, 0, true);
        CHECK(!r.woke && !r.missed);
        r = w.Update(6000, 1, 1, true);
        CHECK(r.fw_wake && r.missed && r.woke && !w.sleeping());
        r = w.Update(7000, 2, 2, true);       // a second sleep the same way
        CHECK(r.missed && r.woke);
        // ... and one the game did show is not missed
        w.Enter(8000, true);
        w.Woke();
        r = w.Update(9000, 3, 3, true);
        CHECK(r.apt_wake && r.fw_wake && r.woke && !r.missed);
    }
    {
        // a notification of a sleep that never happened: after 30 s awake it is over
        SleepWatch w;
        w.Enter(1000, true);
        SleepWatch::Result r = w.Update(1000 + SleepWatch::kWakeWaitMs, 1, 0, true);
        CHECK(!r.timed_out && !r.woke && w.sleeping());
        r = w.Update(1001 + SleepWatch::kWakeWaitMs, 1, 0, true);
        CHECK(r.timed_out && r.woke && !w.sleeping());
    }
    {
        // the game's thread stamps the sleep a little AFTER the time the watch read (two threads): it is not 30 s old, it has just begun
        SleepWatch w;
        w.Enter(5001, true);
        SleepWatch::Result r = w.Update(5000, 1, 0, true);
        CHECK(!r.timed_out && !r.woke && w.sleeping());
        r = w.Update(5001 + SleepWatch::kWakeWaitMs, 1, 0, true);
        CHECK(!r.timed_out && w.sleeping());
        r = w.Update(5002 + SleepWatch::kWakeWaitMs, 1, 0, true);
        CHECK(r.timed_out && r.woke && !w.sleeping());
    }
    {
        // `acts` is only asked for when the framework reported a wake-up that Update() has not seen (with sleep_stop=1 working
        // it out takes the engine's lock: not on every frame)
        SleepWatch w;
        CHECK(!w.NeedsActs(0));            // (the frame callback's every frame)
        CHECK(w.NeedsActs(1));             // a SLEEP_EXIT the watch has not looked at
        (void)w.Update(1000, 1, 1, false);
        CHECK(!w.NeedsActs(1));            // looked at
        CHECK(w.NeedsActs(2));
    }
}

static void TestAptSleepEvents() {
    std::printf("apt: the sleep notifications, and nothing else\n");
    // InquireNotification replies: [0] header, [1] result, [2] the notification
    const u32 enter[] = {0x000B0080, 0, 5}, wake[] = {0x000B0080, 0, 6}, query[] = {0x000B0080, 0, 3},
              cancel[] = {0x000B0080, 0, 4}, none[] = {0x000B0080, 0, 0}, home[] = {0x000B0080, 0, 1},
              failed[] = {0x000B0080, 0xD8A0CC0B, 5};
    CHECK(AptSleepEventOf(0x000B0040, enter) == AptSleepEvent::Enter);
    CHECK(AptSleepEventOf(0x000B0040, wake) == AptSleepEvent::Wake);
    CHECK(AptSleepEventOf(0x000B0040, query) == AptSleepEvent::None);   // the apps may still refuse
    CHECK(AptSleepEventOf(0x000B0040, cancel) == AptSleepEvent::None);
    CHECK(AptSleepEventOf(0x000B0040, none) == AptSleepEvent::None);
    CHECK(AptSleepEventOf(0x000B0040, home) == AptSleepEvent::None);
    CHECK(AptSleepEventOf(0x000B0040, failed) == AptSleepEvent::None);
    // What comes before the swap of the plugin's memory on an Old 3DS: the HOME button and the power button (the logs of a New 3DS: 8, then 9; on an Old 3DS a
    // power button with only 1 and 2 here left the thread in the hook and it woke up in unmapped memory), and nothing else: sleep, shutdown and "order to close" do not.
    for (const u32 signal : {1u, 2u, 8u, 9u}) {
        CHECK(AptSignalPrecedesSwap(signal));
    }
    for (const u32 signal : {0u, 3u, 4u, 5u, 6u, 7u, 10u, 11u, 12u, 0xFFFFu}) {
        CHECK(!AptSignalPrecedesSwap(signal));
    }
    CHECK(AptSignalPrecedesSwap(AptSignalOf(0x1BC00008))); // the reply word of a real console for the power button, bits above the signal included
    CHECK(AptSignalPrecedesSwap(AptSignalOf(0x1BC00001)));
    // the words of real consoles with bits in the second byte too: at 16 bits these were no button at all (issue 5: the game's thread woke up in the freed block)
    CHECK(AptSignalPrecedesSwap(AptSignalOf(0x00000608)));
    CHECK(AptSignalPrecedesSwap(AptSignalOf(0x00000601)));
    CHECK(AptSignalPrecedesSwap(AptSignalOf(0x0007E901)));
    CHECK_EQ(AptSignalOf(0x00000608), 8u);
    CHECK_EQ(AptSignalOf(0x0007E901), 1u);
    CHECK(!AptSignalPrecedesSwap(AptSignalOf(0x00000607)));
    CHECK(!AptSignalPrecedesSwap(AptSignalOf(0x00000600)));
    // bits above the signal (Mario Party: The Top 100 got 0x1BC00001 for the HOME button on a console, 2026-10-14): the signal is the low byte
    const u32 enter_hi[] = {0x000B0080, 0, 0x1BC00005}, wake_hi[] = {0x000B0080, 0, 0x1BC00006}, home_hi[] = {0x000B0080, 0, 0x1BC00001},
              only_hi[] = {0x000B0080, 0, 0x1BC00000};
    CHECK(AptSleepEventOf(0x000B0040, enter_hi) == AptSleepEvent::Enter);
    CHECK(AptSleepEventOf(0x000B0040, wake_hi) == AptSleepEvent::Wake);
    CHECK(AptSleepEventOf(0x000B0040, home_hi) == AptSleepEvent::None);
    CHECK(AptSleepEventOf(0x000B0040, only_hi) == AptSleepEvent::None);
    CHECK_EQ(AptSignalOf(0x1BC00001), 1u);
    CHECK_EQ(AptSignalOf(5), 5u);
    CHECK_EQ(AptSignalOf(0xFFFF0006), 6u);
    // the other calls of the sleep protocol carry the same words in other places and mean nothing here
    CHECK(AptSleepEventOf(0x003E0080, enter) == AptSleepEvent::None);   // ReplySleepQuery (accept = 1, reject = 0)
    CHECK(AptSleepEventOf(0x003F0040, enter) == AptSleepEvent::None);   // ReplySleepNotificationComplete
    CHECK(AptSleepEventOf(0x00010040, wake) == AptSleepEvent::None);
    CHECK(AptSleepEventOf(0, enter) == AptSleepEvent::None);
}

static void TestSleepAction() {
    std::printf("sleep action: sleep_stop 0 never acts, 1 for a console that is not hosting, 2 for a host too\n");
    for (const bool hosting : {false, true}) {
        CHECK(!SleepActsFor(0, hosting));
        CHECK(SleepActsFor(2, hosting));
    }
    CHECK(SleepActsFor(1, false));   // a client, or a console in no session
    CHECK(!SleepActsFor(1, true));   // a host keeps its lobby: it is the role that froze the console in PROVA 1
}

// The lines of the log for the players that come into the room and leave it (the plugin's Plugin::NoteRoomMembers writes them)
static void TestRoomMemberLines() {
    std::printf("room members: a line for every player that came in and every one that left, by MAC\n");
    const Mac mac_c = {0x00, 0x1F, 0x32, 0xAB, 0xCD, 0xEF};
    const RoomMemberRow a{kMacA, "Friend-A", "FINAL FANTASY EXPLORERS"};
    const RoomMemberRow b{kMacB, "Friend-D", "FINAL FANTASY EXPLORERS"};
    const RoomMemberRow c{mac_c, "Gionko", ""};
    // nobody came or left: no line, whatever else the list says (a nickname or a title can change under the same MAC)
    CHECK(RoomMemberLines({a, b}, {a, b}, 8).empty());
    CHECK(RoomMemberLines({}, {}, 8).empty());
    {
        RoomMemberRow renamed = b;
        renamed.nickname = "FriendD2";
        renamed.game = "";
        CHECK(RoomMemberLines({a, b}, {a, renamed}, 8).empty());
        CHECK(RoomMemberLines({a, b}, {b, a}, 8).empty()); // (the order of the list is not a change)
    }
    // one comes in: the name, the title the room knows, the MAC the frames are told apart by, how many there are now
    std::vector<std::string> lines = RoomMemberLines({a, b}, {a, b, c}, 8);
    CHECK_EQ(lines.size(), std::size_t(1));
    CHECK(lines.size() == 1 && lines[0] == "room: 'Gionko' joined the room (MAC 00:1F:32:AB:CD:EF): 3/8 players");
    lines = RoomMemberLines({a}, {a, b}, 4);
    CHECK(lines.size() == 1 && lines[0] == "room: 'Friend-D' [FINAL FANTASY EXPLORERS] joined the room (MAC 00:1F:32:00:00:0B): 2/4 players");
    // one leaves
    lines = RoomMemberLines({a, b, c}, {a, c}, 8);
    CHECK(lines.size() == 1 && lines[0] == "room: 'Friend-D' [FINAL FANTASY EXPLORERS] left the room (MAC 00:1F:32:00:00:0B): 2/8 players");
    // two change places in one list: the ones that came first, then the ones that left, each in the order of its list
    lines = RoomMemberLines({a, b}, {c, a}, 8);
    CHECK_EQ(lines.size(), std::size_t(2));
    CHECK(lines.size() == 2 && lines[0] == "room: 'Gionko' joined the room (MAC 00:1F:32:AB:CD:EF): 2/8 players");
    CHECK(lines.size() == 2 && lines[1] == "room: 'Friend-D' [FINAL FANTASY EXPLORERS] left the room (MAC 00:1F:32:00:00:0B): 2/8 players");
    // everybody gone, and everybody there at once
    CHECK_EQ(RoomMemberLines({a, b, c}, {}, 8).size(), std::size_t(3));
    CHECK_EQ(RoomMemberLines({}, {a, b, c}, 8).size(), std::size_t(3));
    // a nickname that looks like the rest of the line is still one line
    lines = RoomMemberLines({}, {RoomMemberRow{kMacA, "a' left the room (MAC", ""}}, 8);
    CHECK(lines.size() == 1 && lines[0] == "room: 'a' left the room (MAC' joined the room (MAC 00:1F:32:00:00:0A): 1/8 players");
}

// A player that stays in the room but plays nothing (Azahar: "is not playing") is counted out of the game's session
static void TestRoomMemberPlays() {
    std::printf("room members: a player with no title and no id plays nothing; the log says who stopped\n");
    CHECK(!RoomMemberPlays("", 0));
    CHECK(RoomMemberPlays("Kirby Battle Royale", 0x00040000001C2100ull));
    CHECK(RoomMemberPlays("IbizaCit", 0)); // (a console with the plugin that only knows its process name)
    CHECK(RoomMemberPlays("", 0x00040000001C2100ull)); // (an id alone is still a game)
    const Mac mac_c = {0x02, 0x00, 0x00, 0x00, 0x00, 0x02};
    const RoomMemberRow host{kMacA, "Friend-A", "Kirby Battle Royale"};
    const RoomMemberRow plays{mac_c, "Friend-A-PC", "Kirby Battle Royale"};
    RoomMemberRow stopped = plays;
    stopped.game = "";
    stopped.plays = false;
    // it played and plays nothing now: one line, with the title it had
    std::vector<std::string> lines = RoomMemberStoppedLines({host, plays}, {host, stopped});
    CHECK_EQ(lines.size(), std::size_t(1));
    CHECK(lines.size() == 1 &&
          lines[0] == "room: 'Friend-A-PC' [Kirby Battle Royale] stopped playing (still in the room, MAC 02:00:00:00:00:02): the game's session drops it");
    // the order of the lists does not matter; the others do not get a line
    lines = RoomMemberStoppedLines({plays, host}, {host, stopped});
    CHECK_EQ(lines.size(), std::size_t(1));
    // nothing changed, it plays again, it was not playing before, it came in not playing, it left the room: no line
    CHECK(RoomMemberStoppedLines({host, plays}, {host, plays}).empty());
    CHECK(RoomMemberStoppedLines({host, stopped}, {host, plays}).empty());
    CHECK(RoomMemberStoppedLines({host, stopped}, {host, stopped}).empty());
    CHECK(RoomMemberStoppedLines({host}, {host, stopped}).empty());
    CHECK(RoomMemberStoppedLines({host, plays}, {host}).empty());
    CHECK(RoomMemberStoppedLines({}, {}).empty());
}

// Who came and who left for the chat (ChatSink::OnPresence): by MAC, joins first, ourselves never.
static void TestRoomMemberChanges() {
    std::printf("room members: the changes the chat tells, by MAC, never our own\n");
    const Mac self = {0x00, 0x1F, 0x32, 0x01, 0x02, 0x03};
    const RoomMemberRow a{kMacA, "Friend-A", "SUPER STREET FIGHTER IV"};
    const RoomMemberRow b{kMacB, "Friend-D", ""};
    const RoomMemberRow me{self, "Gionko", "TEKKEN"};
    CHECK(RoomMemberChanges({a, me}, {a, me}, self).empty());
    RoomMemberRow a2 = a;
    a2.game = "";                                          // (the same member, another title: not a change)
    a2.nickname = "Friend-A";
    CHECK(RoomMemberChanges({a, me}, {a2, me}, self).empty());
    const auto in = RoomMemberChanges({me}, {me, a, b}, self);
    CHECK(in.size() == 2 && in[0].nickname == "Friend-A" && in[0].joined && in[1].nickname == "Friend-D" && in[1].joined);
    const auto out = RoomMemberChanges({me, a, b}, {b, me}, self);
    CHECK(out.size() == 1 && out[0].nickname == "Friend-A" && !out[0].joined);
    const auto both = RoomMemberChanges({a, me}, {b, me}, self);
    CHECK(both.size() == 2 && both[0].nickname == "Friend-D" && both[0].joined && both[1].nickname == "Friend-A" && !both[1].joined);
    CHECK(RoomMemberChanges({}, {me}, self).empty());     // (we are listed too: never told)
    CHECK(RoomMemberChanges({me}, {}, self).empty());
}

int main() {
    TestRoomMemberLines();
    TestRoomMemberChanges();
    TestRoomMemberPlays();
    TestLossGuard();
    TestLongestPause();
    TestRejoinSchedule();
    TestRejoinAfterLoss();
    TestRejoinLaunch();
    TestRejoinHold();
    TestRejoinRoomMac();
    TestRejoinUser();
    TestRejoinWifi();
    TestAnnouncer();
    TestSleepWatch();
    TestAptSleepEvents();
    TestSleepAction();
    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
