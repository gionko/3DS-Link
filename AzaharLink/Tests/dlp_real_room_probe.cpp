// The REAL Download Play (1.1.3, DlpGameMode::RealDlp: Luigi's Mansion) over a REAL azahar-room server (Tests/integration.sh): design
// analysis/luigi-azahar-2026-11-09/PROGETTO-DLP-VERO-1.1.3.md, section 7.5 (I1-I3). Every console is a genuine RoomClient (ENet) + UdsEngine
// + RealDlpNet + DlpLobby, so the frames of the announcement (1.4 KB each) and of the dialogue take the room's wire, its routing and its
// delays; the only thing not real is the game (this program plays what NETCODE.md reads in Luigi's code). It is the companion of
// Tests/dlp_room_probe.cpp (the dialect's lobby over the same room): a binary of its own because it needs the in-memory rig of the models
// (Tests/dlp_net_rig.hpp, Tests/azahar_dlp_peer.hpp), whose names would collide with that probe's.
//
//   I1  our host and our searcher of the real Download Play, two engines, two ENet members: the 5 frames of the announcement (768, 1448,
//       1448, 1448, 1464 bytes) reach the searcher WHOLE (every frame the host sent on channel 1, with its length) while its probe is
//       connected, the probe verifies the host (title, max_nodes, name), the dialogue A1..A9 runs, both lobbies end at 9 with the FIRST
//       passphrase, both engines are given back (not held, not initialised, filter off, no bind left)
//   I2  our host and a model of Azahar's Download Play client (Tests/azahar_dlp_peer.hpp) behind an ENet member of its own: the model's
//       probe reads the 5 frames within 1000 ms of its bind, a spectator is never in GetConnectingClients, the session to 9 with the first
//       passphrase, and no frame of ours would make Azahar crash or misread (the model's violations)
//   I3  20 rounds of I1 in a row with the same two members: the searcher is node 2 every time (no ghost node left by the round before),
//       no bind left, the filter off at the end, the memory of the process stable (ASan's count of allocated bytes, rounds 3..20)
//
//   I4  (1.1.4, H5) the host's wait for the children with the room's own lists (Plugin::OnRoomInfo's wiring): a guest whose entry says the
//       Download Play application is awaited in the lobby's 9; a console's member that leaves and comes back with the child (same MAC) ends
//       it at once, an Azahar that stays holds it 5 s, an Azahar that says it plays nothing for a second is seen out and back
//
//   I5  (1.1.4, route B: analysis/piano-1.1.4-2026-11-15/specifiche/8-INGRESSO-DA-3DSLINK.md 6.5) the 3DS Link app's Download Play page - its own
//       Core (ConfigApp/source/dlp_join.cpp) on a RoomClient with the page's identity (kAppTid, "Download Play (3DS Link)", "3ds-<mac>-dlp", the
//       console's MAC and nickname) - joins OUR host of Island Tour (H5's wait on, the room's lists filtered by the plugin's own AwaitsChildOf, cut
//       out of plugin.cpp), to the lobby's 9; the hand-over (ns:s faked), the polite leave of D-B10 (two rounds, then RoomClient::Stop), then the
//       prepared child's plugin: a RoomClient with the plugin's identity ("3ds-<mac>", the same MAC and nickname, the prepared title) driven by
//       RejoinPolicy with HoldIdentity(8000) as Plugin::Tick drives it
//       I5a the child 500 ms after the app's Stop: no collision, in at its first attempt; the room answered the leave (LeaveAcknowledged); the
//           host's wait sees the app out and its child back; the time from Stop to the app gone from the host's list, measured
//       I5b the app stays listed: it leaves 3 s after the child began to try. The child is refused (a collision), keeps the console's MAC and
//           name (never a room-assigned MAC, never the suffix), and is in at its first attempt after the app is gone; the host sees it back
//
//   I6  (1.1.5, analysis/dlp-invio-figlio-2026-12-04/PROGETTO.md, step 11) our host of Luigi's Mansion SENDS its child to the model of Azahar's
//       client that asks for it, behind its own ENet member. The host is wired as the plugin wires it: its room client's thread pumps the adapter
//       and the lobby after the engine's Tick (Plugin's tick callback -> DlpHub::Tick), so the fragments leave from the network thread; the feed is
//       the plugin's, with a file in memory (a synthetic CIA of 3 MB: 2185 fragments, 13 blocks) and a thread of the plugin of the test's
//       (Tests/dlp_child_feed_rig.hpp). The host's link goes through a gate that delays it and counts its datagrams by size. Three runs:
//       the room's own round trip; a round trip of 100 ms (the window holds the sender - the loopback of Docker cannot show it: at a round trip
//       of 0 a sender without its window loses nothing); the host's network thread stopped 1.5 s after the Pump that passed 100 fragments
//       (what that Pump queued goes stale in the room client's queue: the loss is seen at the block's end, the client stopped and ejected, the
//       lobby goes on, nothing hangs). Each: the CIA the client installed is the child's bytes, the room client's queue dropped nothing (cap
//       and stale), at most 16 fragments in flight (16 at 100 ms), every fragment once, in order, to the client only, one big datagram per
//       fragment (the ENet fragment of about 1.4 KB) and its tail.
//   I6t (only in the build with the plugin's ENet layer, Tests/enet3ds/build.sh: dlp_real_room_probe_3ds) the times: every datagram the HOST's
//       network thread hands to the socket waits as long as a send of the console's soc service (3, 7, 12 ms; 2.4 ms small and 9.8 ms big, the
//       console's medians), at a round trip of 0 and of 100 ms. One line "I6t,..." per run (I6's runs too) for the simulation of a session
//       (analysis/dlp-invio-figlio-2026-12-04/sim).
//
//   dlp_real_room_probe <room-host> <room-port> [scene...]     (scenes: I6; I6t in the build with the plugin's ENet layer; none: I1-I6)
//
// A test that cannot get a player into the room says so and FAILS (a room that is not there proves nothing).
#include <algorithm>
#include <cstddef>
#include <deque>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

// (the rig's helpers for the dialect's players are not used here: no warning for each of them)
#pragma GCC diagnostic ignored "-Wunused-function"
#include "dlp_net_rig.hpp"

#include "azahar_dlp_peer.hpp"
#include "azl/dlp_hub.hpp"
#include "azl/dlp_real_net.hpp"
#include "azl/link_policy.hpp"
#include "azl/room_client.hpp"
#include "azl/room_members.hpp"
#include "azl/stats.hpp"  // (I6: the room client's queue drops, and the counts of the plugin's ENet layer; read only)
#include "azl/title_rules.hpp"
#include "ctr/text_search_guard.hpp"
#include "dlp_child_feed_rig.hpp"  // (I6: the plugin's file and thread of the child's feed)
#include "dlp_join.hpp"  // (I5: the app's Core, ConfigApp/source/dlp_join.cpp)

// AwaitsChildOf as the plugin has it (the slice of plugin.cpp Tests/plugin_dlp_extract.py cuts: the H5 filter of OnRoomInfo)
namespace azl {
namespace ctr {
namespace {
#include "plugin_dlp_slice.inc"
}  // namespace
}  // namespace ctr
}  // namespace azl

// ASan's count of the bytes allocated now (sanitizer/allocator_interface.h, which the image of the tests does not carry); weak: the build with
// the plugin's ENet layer (Tests/enet3ds/build.sh) has no sanitizer, and runs I6 and I6t only
extern "C" std::size_t __sanitizer_get_current_allocated_bytes() __attribute__((weak));

extern "C" const char* __ubsan_default_options() {
    return "halt_on_error=1:print_stacktrace=1";
}

static constexpr u32 kLuigiLow = 0x001D1A00;
static constexpr u64 kLuigiChild = 0x00040001001D1A00ULL;

static void Sleep(u32 ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

static void Pass(u8 k, u8 out[9]) {
    static const char* hex = "0123456789abcdef";
    for (u32 i = 0; i < 8; ++i) {
        out[i] = static_cast<u8>(hex[(k * 7 + i * 3) & 15]);
    }
    out[8] = 0;
}

/// A frame of the UDS data path: its channel and its payload (as Tests/dlp_real_net_test.cpp's Wire reads it).
static bool Payload(const WifiPacket& w, u8* channel, std::vector<u8>* p) {
    EtherType t;
    SecureDataHeader h;
    if (w.type != WifiPacket::Type::Data || !GetFrameEtherType(w.data, &t) || t != EtherType::SecureData ||
        !ParseSecureDataHeader(w.data, &h) || h.ActualDataSize() > w.data.size()) {
        return false;
    }
    *channel = h.data_channel;
    p->assign(w.data.end() - h.ActualDataSize(), w.data.end());
    return true;
}

/// One console in the real room: its RoomClient, its engine (ticked by the room client's thread), and a record of the frames of channel 1
/// it sent and received (the announcement).
struct RoomConsole {
    RoomConsole(const std::string& host, u16 port, const char* nick) {
        config.host = host;
        config.port = port;
        config.nickname = nick;
        config.console_id_hash = std::string("real-dlp-probe-") + nick;
        config.game_name = "Test Game";
        config.game_id = 0x0004000000164800ULL;
        UdsEngine::Transport transport;
        transport.send = [this](WifiPacket& p) {
            if (!room.joined()) {
                return;
            }
            p.transmitter_address = room.mac();
            g_rules.Inspect(p);
            Note(p, &sent1);
            if (on_send) {
                on_send(p);  // (I6: the frames of the child the host puts on the wire)
            }
            room.SendWifiPacket(p);
        };
        transport.get_mac = [this] { return room.mac(); };
        engine.reset(new UdsEngine(&kernel, transport));
        target = engine.get();
        // (the callbacks are set once, before the room client runs; I2 points `target` at the model's engine instead)
        room.SetWifiCallback([this](const WifiPacket& p) {
            Note(p, &got1);
            if (UdsEngine* e = target.load()) {
                e->OnWifiPacket(p);
            }
        });
        room.SetTickCallback([this](u64 now_ms) {
            if (UdsEngine* e = target.load()) {
                e->Tick(now_ms);
            }
        });
    }
    ~RoomConsole() {
        room.Stop();
    }
    bool Join() {
        room.Start(config);
        const bool joined = WaitFor(8000, [this] {
            return room.state() == RoomClient::State::Joined ||
                   (room.state() == RoomClient::State::Idle && room.error() != RoomClient::Error::None);
        }) && room.joined();
        if (joined) {
            g_rules.AddMember(room.mac());
        }
        return joined;
    }
    void Note(const WifiPacket& w, std::vector<u32>* sizes) {
        u8 ch = 0;
        std::vector<u8> p;
        if (Payload(w, &ch, &p) && ch == RealDlpNet::kChannelAnnounce) {
            std::lock_guard<std::mutex> l(m);
            sizes->push_back(static_cast<u32>(p.size()));
        }
    }
    std::vector<u32> Sizes(std::vector<u32>* v) {
        std::lock_guard<std::mutex> l(m);
        return *v;
    }
    void ClearSizes() {
        std::lock_guard<std::mutex> l(m);
        sent1.clear();
        got1.clear();
    }
    RoomClient::Config config;
    RoomClient room;
    FakeKernel kernel;
    std::unique_ptr<UdsEngine> engine;
    std::atomic<UdsEngine*> target{nullptr};  // the engine the room's frames and ticks go to
    std::mutex m;
    std::vector<u32> sent1, got1;  // payload lengths of the frames of channel 1
    std::function<void(const WifiPacket&)> on_send;  // every frame the engine sends, before the room client takes it (set before Join)
};

/// A console of Luigi's Mansion in the real room: the adapter of the real Download Play and the lobby on it.
struct Luigi {
    Luigi(const std::string& host, u16 port, const char* nick, u8 last)
        : name(nick), con(host, port, nick), net(con.engine.get()), lobby(&net, Player::Cfg(kLuigiLow, last, nick)) {
        net.SetIdentity(Me(0xF000u + last, nick));
    }
    UdsEngine& e() {
        return *con.engine;
    }
    Mac mac() {
        return con.room.mac();
    }
    /// The network thread's turn: the adapter, then the lobby (the hub's order, design D10).
    void Pump() {
        net.Pump();
        lobby.Pump();
    }
    u32 Status() const {
        return lobby.ClientStatusWord() >> 24;
    }
    u32 Total() {
        u8 ids[4];
        u32 total = 0;
        lobby.ServerConnectingClients(ids, 4, &total);
        return total;
    }
    u32 ClientExt(u8 node) {
        u32 w = 0;
        return lobby.ServerClientState(node, &w) == 0 ? (w >> 24) : 0xFFu;
    }
    std::string name;
    RoomConsole con;
    RealDlpNet net;
    DlpLobby lobby;
};

template <typename F>
static bool PumpUntil(std::vector<Luigi*> ls, u32 ms, F cond) {
    const u64 end = platform::NowMs() + ms;
    for (;;) {
        for (Luigi* l : ls) {
            l->Pump();
        }
        if (cond()) {
            return true;
        }
        if (platform::NowMs() >= end) {
            return false;
        }
        Sleep(2);
    }
}

/// The engine is nobody's: not held, not initialised, no probe, the filter off, no bind of the adapter left (Shutdown freed them).
static bool Clean(Luigi& l, const char* who) {
    bool ok = !l.net.Holds() && !l.e().initialized() && !l.e().client_foreign_filter_enforced() && !l.net.Probing();
    UdsEngine::UnbindInfo info;
    for (u32 bind : {RealDlpNet::kHostBind, RealDlpNet::kProbeBind, RealDlpNet::kSessionBind}) {
        info.channel = 0;
        ok = ok && l.e().Unbind(bind, &info) == 0 && info.channel == 0;
    }
    if (!ok) {
        std::printf("   not clean (%s): held %d, initialised %d, filter %d, probing %d\n", who, l.net.Holds(), l.e().initialized(),
                    l.e().client_foreign_filter_enforced(), l.net.Probing());
    }
    return ok;
}

static std::string Join(const std::vector<u32>& v) {
    std::string s;
    for (u32 x : v) {
        s += (s.empty() ? "" : ",") + std::to_string(x);
    }
    return s;
}

/// The frames of channel 1 the searcher received are exactly those the host sent (same count, same lengths, in order), every length one
/// of the group's, and at least one whole group.
static void CheckAnnouncementWhole(Luigi& host, Luigi& searcher) {
    // (a frame still on the wire when the probe ended reaches the searcher a little later: wait for the counts to meet)
    WaitFor(2000, [&] { return host.con.Sizes(&host.con.sent1).size() == searcher.con.Sizes(&searcher.con.got1).size(); });
    const std::vector<u32> sent = host.con.Sizes(&host.con.sent1);
    const std::vector<u32> got = searcher.con.Sizes(&searcher.con.got1);
    if (sent != got) {
        std::printf("   announcement: sent %s / received %s\n", Join(sent).c_str(), Join(got).c_str());
    }
    CHECK(sent == got);
    u32 n768 = 0, n1448 = 0, n1464 = 0;
    for (u32 s : got) {
        CHECK(s == dlp_real::kFrame0Bytes || s == 1448 || s == dlp_real::kFrame4Bytes);
        n768 += s == dlp_real::kFrame0Bytes;
        n1448 += s == 1448;
        n1464 += s == dlp_real::kFrame4Bytes;
    }
    CHECK(n768 >= 1 && n1448 >= 3 && n1464 >= 1);
}

/// One round of I1 between `h` (host) and `c` (searcher); prints its times when `verbose`. The searcher's node id, or 0.
static u32 RoundI1(Luigi& h, Luigi& c, bool verbose) {
    const std::vector<Luigi*> both = {&h, &c};
    h.con.ClearSizes();
    c.con.ClearSizes();
    const u16 verified0 = c.net.counters().verified;
    CHECK_EQ(h.lobby.ServerInitialize(1, 0, nullptr), 0u);
    CHECK_EQ(h.lobby.ServerStartAccepting(true, 6), 0u);
    CHECK(h.net.Holds());
    CHECK_EQ(c.lobby.ClientInitialize(nullptr, 2), 0u);
    const u64 t0 = platform::NowMs();
    CHECK_EQ(c.lobby.ClientStartScan(kLuigiChild), 0u);
    GroupView v;
    const bool listed = PumpUntil(both, 6000, [&] { return c.lobby.ClientTitleInfo(h.mac(), &v) == 0; });
    CHECK(listed);
    if (!listed) {
        c.lobby.ClientFinalize();
        h.lobby.ServerFinalize();
        return 0;
    }
    const u32 t_list = static_cast<u32>(platform::NowMs() - t0);
    CHECK_EQ(Str(v.group->name), h.name);
    CHECK_EQ(v.group->child_tid_low, kLuigiLow);
    CHECK_EQ(v.group->max_nodes, 2u);
    CHECK_EQ(static_cast<u32>(c.net.counters().verified - verified0), 1u);
    CHECK(PumpUntil(both, 2000, [&] { return !c.net.Probing(); }));
    CHECK_EQ(h.Total(), 0u);  // (the spectator of the probe is never a client: NETCODE point 3)
    c.lobby.ClientStopScan();
    CheckAnnouncementWhole(h, c);
    u32 r = 0xFFFFFFFF;
    const u64 t_join = platform::NowMs();
    CHECK(c.lobby.ClientJoinBegin(h.mac(), &r) == JoinStep::Pending);
    CHECK(PumpUntil(both, 5000, [&] { return c.lobby.ClientJoinPoll(&r); }));
    CHECK_EQ(r, 0u);
    const u32 node = c.lobby.ClientStatusWord() & 0xFF;
    CHECK(PumpUntil(both, 4000, [&] { return h.ClientExt(2) == kPeerWaiting && h.net.PeerState(2) == RealDlpNet::kAuthed; }));
    CHECK_EQ(h.lobby.ServerAcceptClient(2), 0u);
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    const u64 t_sd = platform::NowMs();
    CHECK(PumpUntil(both, 4000, [&] { return h.lobby.server_state() == kSrvPassphrase; }));
    const u32 sd_ms = static_cast<u32>(platform::NowMs() - t_sd);
    u8 k = 1;
    u64 next = 0;
    const u64 t_begin = platform::NowMs();
    CHECK(PumpUntil(both, 4000, [&] {
        if (h.lobby.server_state() == kSrvPassphrase && platform::NowMs() >= next) {
            u8 nine[9];
            Pass(k++, nine);
            h.lobby.ServerSendPassphrase(nine);  // (Luigi: BeginGame every 33 ms with a new passphrase while 8)
            next = platform::NowMs() + 33;
        }
        return h.lobby.server_state() == kSrvComplete && c.Status() == 9;
    }));
    const u32 go_ms = static_cast<u32>(platform::NowMs() - t_begin);
    CHECK_EQ(h.Total(), 0u);  // (in 9 the game wants GetConnectingClients at 0: NETCODE point 6)
    u8 pass[9] = {}, first[9];
    Pass(1, first);
    CHECK_EQ(c.lobby.ClientPassphrase(pass), 0u);
    CHECK(std::memcmp(pass, first, 9) == 0);
    CHECK_EQ(c.lobby.ClientFinalize(), 0u);  // (on the game's thread, no Pump: NETCODE point 7)
    CHECK(!h.net.Holds());
    h.lobby.ServerFinalize();
    CHECK(Clean(c, "searcher"));
    CHECK(Clean(h, "host"));
    CHECK_EQ(h.net.counters().bad, 0u);
    CHECK_EQ(c.net.counters().host_bad, 0u);
    if (verbose) {
        std::printf("   listed after %u ms (%zu frames of the announcement, all received whole), join %u ms, StartDistribution -> 8 %u ms, "
                    "BeginGame -> 9 %u ms, node %u\n",
                    t_list, h.con.Sizes(&h.con.sent1).size(), static_cast<u32>(t_sd - t_join), sd_ms, go_ms, node);
    }
    return node;
}

static bool TwoIn(Luigi& a, Luigi& b) {
    if (!a.con.Join() || !b.con.Join()) {
        std::fprintf(stderr, "  (cannot continue without both players in the room)\n");
        CHECK(false);  // (a room that cannot be reached proves nothing: it is a failure, not a pass)
        return false;
    }
    return true;
}

static void TestI1(const std::string& host, u16 port) {
    std::printf("I1: our host and our searcher of the real Download Play over the real room\n");
    g_rules.Reset();
    Luigi h(host, port, "RealHost", 1), c(host, port, "RealSeek", 2);
    if (!TwoIn(h, c)) {
        return;
    }
    CHECK_EQ(RoundI1(h, c, true), 2u);
    CHECK_RULES();
}

static void TestI2(const std::string& host, u16 port) {
    std::printf("I2: our host and a model of Azahar's Download Play client behind its own ENet member\n");
    g_rules.Reset();
    Luigi h(host, port, "RealHst2", 1);
    // the model's radio: an ENet member of the real room; its own console sits alone in an in-memory room and its frames are forwarded
    RoomConsole bridge(host, port, "AzaharM");
    if (!h.con.Join() || !bridge.Join()) {
        std::fprintf(stderr, "  (cannot continue without both players in the room)\n");
        CHECK(false);
        return;
    }
    MockRoom mock;
    const Mac model_mac = bridge.room.mac();
    std::unique_ptr<AzaharDlpClient> m(new AzaharDlpClient(mock, 2, "Azahar", 11, &model_mac));
    m->con.sniff = [&bridge](const WifiPacket& p) {
        WifiPacket copy = p;
        bridge.room.SendWifiPacket(copy);
    };
    bridge.target = &m->e();
    CHECK_EQ(h.lobby.ServerInitialize(1, 0, nullptr), 0u);
    CHECK_EQ(h.lobby.ServerStartAccepting(true, 6), 0u);
    CHECK(PumpUntil({&h}, 4000, [&] { return m->Heard(h.mac()); }));
    // the probe (synchronous in the model: a thread of its own, the host pumped meanwhile)
    AzaharDlpClient::Probe pr;
    u32 max_total = 0;
    {
        std::atomic<bool> done{false};
        std::thread t([&] {
            pr = m->ProbeHost(h.mac());
            done = true;
        });
        while (!done) {
            h.Pump();
            max_total = std::max(max_total, h.Total());
            Sleep(2);
        }
        t.join();
    }
    CHECK(pr.connected);
    CHECK(pr.all);
    CHECK(!pr.ignored);
    CHECK(pr.ms_to_all <= 1000);
    CHECK_EQ(pr.child_tid, kLuigiChild);
    CHECK_EQ(pr.max_nodes, 2u);
    CHECK_EQ(Str(pr.name), h.name);
    CHECK_EQ(max_total, 0u);
    std::printf("   probe: 5/5 in %u ms from the bind, %u frames taken\n", pr.ms_to_all, m->probe_frames.load());
    CHECK(PumpUntil({&h}, 2000, [&] { return h.e().SpectatorCount() == 0; }));
    // the session
    bool joined = false;
    {
        std::atomic<bool> done{false};
        std::thread t([&] {
            joined = m->StartSession(h.mac());
            done = true;
        });
        while (!done) {
            h.Pump();
            Sleep(2);
        }
        t.join();
    }
    CHECK(joined);
    CHECK(PumpUntil({&h}, 3000, [&] { return h.Total() == 1; }));
    CHECK(PumpUntil({&h}, 4000, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; }));
    CHECK_EQ(h.ClientExt(2), static_cast<u32>(kPeerWaiting));
    CHECK_EQ(h.lobby.ServerAcceptClient(2), 0u);
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    const u64 t_sd = platform::NowMs();
    CHECK(PumpUntil({&h}, 4000, [&] { return h.lobby.server_state() == kSrvPassphrase; }));
    const u32 sd_ms = static_cast<u32>(platform::NowMs() - t_sd);
    CHECK_EQ(m->state(), static_cast<u32>(AzaharDlpClient::kWaitingForServerReady));
    const u64 t_begin = platform::NowMs();
    u64 next = t_begin;
    u32 ok = 0;
    for (u8 k = 1; h.lobby.server_state() == kSrvPassphrase && platform::NowMs() - t_begin < 4000;) {
        if (platform::NowMs() >= next) {
            u8 nine[9];
            Pass(k++, nine);
            ok += h.lobby.ServerSendPassphrase(nine) == 0;
            next += 33;
        }
        h.Pump();
        Sleep(2);
    }
    const u32 go_ms = static_cast<u32>(platform::NowMs() - t_begin);
    std::printf("   StartDistribution -> 8 %u ms, BeginGame -> 9 %u ms (BeginGame answered 0 x%u)\n", sd_ms, go_ms, ok);
    CHECK_EQ(ok, 1u);
    CHECK_EQ(h.lobby.server_state(), static_cast<u32>(kSrvComplete));
    CHECK_EQ(h.Total(), 0u);
    CHECK(PumpUntil({&h}, 2000, [&] { return m->state() == AzaharDlpClient::kComplete; }));
    u8 first[9];
    Pass(1, first);
    CHECK(m->passphrase() == std::vector<u8>(first, first + 9));
    h.lobby.ServerFinalize();
    CHECK(Clean(h, "host"));
    CHECK_EQ(h.net.counters().bad, 0u);
    m->StopSession();
    for (const std::string& s : m->violations()) {
        std::printf("   model violation: %s\n", s.c_str());
    }
    CHECK(m->violations().empty());
    CHECK(!m->session_broken);
    bridge.room.Stop();  // (the room client's thread has ended: no delivery to the model after this)
    bridge.target = nullptr;
    m.reset();
    CHECK_RULES();
}

static void TestI3(const std::string& host, u16 port) {
    std::printf("I3: 20 rounds of I1 in a row, the same two members\n");
    g_rules.Reset();
    Luigi h(host, port, "RealHst3", 1), c(host, port, "RealSek3", 2);
    if (!TwoIn(h, c)) {
        return;
    }
    std::size_t mem_after2 = 0, mem_most = 0;
    u32 ghosts = 0;
    for (u32 round = 1; round <= 20; ++round) {
        const u32 node = RoundI1(h, c, round == 1 || round == 20);
        ghosts += node != 2;
        const std::size_t now = __sanitizer_get_current_allocated_bytes();
        if (round == 2) {
            mem_after2 = now;
        }
        if (round >= 3) {
            mem_most = std::max(mem_most, now);
        }
        if (g_failures != 0) {
            std::printf("   stopped at round %u\n", round);
            break;
        }
    }
    CHECK_EQ(ghosts, 0u);
    std::printf("   allocated bytes after round 2: %zu, the most after rounds 3..20: %zu\n", mem_after2, mem_most);
    CHECK(mem_most <= mem_after2 + 64 * 1024);  // (stable: a leak of a round would add up over 18 rounds)
    CHECK(!c.e().client_foreign_filter_enforced());
    CHECK(!h.e().client_foreign_filter_enforced());
    CHECK_RULES();
}

// ---- I4 (1.1.4, H5): the host's wait for the children, with the room's own lists ---------------------------------------------------------
static constexpr u64 kDownloadPlayEur = 0x0004001000022100ULL;  // the system's Download Play application (Europe): what a guest's room entry says there
static constexpr u64 kChildOfTheGame = 0x00040001001D1A00ULL;   // what it says once its child runs (here Luigi's: the probe's game)

/// The host's RoomInfo as Plugin::OnRoomInfo gives it to the engine: the members that play, and those in the Download Play application.
static void WireRoomInfo(Luigi& h) {
    UdsEngine* const e = h.con.engine.get();
    h.con.room.SetRoomInfoCallback([e](const room::RoomInfo& info) {
        std::vector<Mac> plays, dlplay;
        for (const room::MemberInfo& m : info.members) {
            if (!m.game_name.empty() || m.game_id != 0) {
                plays.push_back(m.mac);
            }
            if (m.game_id == kDownloadPlayEur) {
                dlplay.push_back(m.mac);
            }
        }
        e->OnRoomMembers(plays);
        e->SetDownloadPlayMembers(dlplay);
    });
}

/// I4: our host (the wait on) and a model of Azahar's client whose room entry says "Download Play", behind its own ENet member, to the lobby's 9;
/// then, by `how`: 0 a console - its member leaves the room and a new one comes back with the same MAC and the child's game (the plugin of the
/// child); 1 an Azahar - it stays and its entry says the child's game; 2 an Azahar that says it plays nothing for a second, then the child.
/// What the host's game reads (GetConnectingClients) and when it reaches 0, with the room's real lists and delays.
static void RunI4(const std::string& host, u16 port, int how) {
    static const char* const kHow[] = {"a console: out of the room and back with its child", "an Azahar: it stays, its entry says the child",
                                       "an Azahar that says it plays nothing for a second, then the child"};
    std::printf("I4: the host waits for the child of %s\n", kHow[how]);
    g_rules.Reset();
    Luigi h(host, port, how == 0 ? "WaitHst0" : how == 1 ? "WaitHst1" : "WaitHst2", 1);
    h.net.SetChildWait(true);
    WireRoomInfo(h);
    std::unique_ptr<RoomConsole> bridge(new RoomConsole(host, port, "AzDlplay"));
    bridge->config.game_name = "Download Play";
    bridge->config.game_id = kDownloadPlayEur;
    const bool in_room = h.con.Join() && bridge->Join();
    CHECK(in_room);  // (a room that cannot be reached proves nothing: a failure)
    if (!in_room) {
        return;
    }
    MockRoom mock;
    const Mac model_mac = bridge->room.mac();
    std::unique_ptr<AzaharDlpClient> m(new AzaharDlpClient(mock, 2, "Azahar", 11, &model_mac));
    RoomConsole* const relay = bridge.get();
    m->con.sniff = [relay](const WifiPacket& p) {
        WifiPacket copy = p;
        relay->room.SendWifiPacket(copy);
    };
    bridge->target = &m->e();
    // the room's lists reach the host: the guest is listed in the Download Play application
    CHECK(PumpUntil({&h}, 4000, [&] { return h.e().InRoom(model_mac) && h.e().InDownloadPlay(model_mac); }));
    CHECK_EQ(h.lobby.ServerInitialize(1, 0, nullptr), 0u);
    CHECK_EQ(h.lobby.ServerStartAccepting(true, 6), 0u);
    CHECK(PumpUntil({&h}, 4000, [&] { return m->Heard(h.mac()); }));
    AzaharDlpClient::Probe pr;
    {
        std::atomic<bool> done{false};
        std::thread t([&] {
            pr = m->ProbeHost(h.mac());
            done = true;
        });
        while (!done) {
            h.Pump();
            Sleep(2);
        }
        t.join();
    }
    CHECK(pr.all);
    CHECK(PumpUntil({&h}, 2000, [&] { return h.e().SpectatorCount() == 0; }));
    bool joined = false;
    {
        std::atomic<bool> done{false};
        std::thread t([&] {
            joined = m->StartSession(h.mac());
            done = true;
        });
        while (!done) {
            h.Pump();
            Sleep(2);
        }
        t.join();
    }
    CHECK(joined);
    CHECK(PumpUntil({&h}, 4000, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; }));
    CHECK_EQ(h.lobby.ServerAcceptClient(2), 0u);
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    CHECK(PumpUntil({&h}, 4000, [&] { return h.lobby.server_state() == kSrvPassphrase; }));
    u8 first[9];
    Pass(1, first);
    CHECK_EQ(h.lobby.ServerSendPassphrase(first), 0u);
    CHECK(PumpUntil({&h}, 3000, [&] { return h.lobby.server_state() == kSrvComplete; }));
    const u64 t9 = platform::NowMs();
    CHECK_EQ(h.Total(), 1u);  // state 9: the guest of the Download Play application is awaited
    CHECK_EQ(h.ClientExt(2), 0x09u);
    CHECK(PumpUntil({&h}, 2000, [&] { return m->state() == AzaharDlpClient::kComplete; }));
    m->StopSession();
    // the jump to the child, as the plan says
    std::unique_ptr<RoomConsole> child;
    u32 out_seen_ms = 0;
    if (how == 0) {
        bridge->room.Stop();  // the Download Play application ends: its plugin leaves the room
        bridge->target = nullptr;
        CHECK(PumpUntil({&h}, 4000, [&] { return !h.e().InRoom(model_mac); }));
        out_seen_ms = static_cast<u32>(platform::NowMs() - t9);
        CHECK_EQ(h.Total(), 1u);
        // the child starts and its plugin joins, while the host's network thread goes on (it steps the wait)
        bool child_in = false;
        {
            std::atomic<bool> done{false};
            std::thread t([&] {
                Sleep(500);
                child.reset(new RoomConsole(host, port, "AzDlplay"));
                child->config.game_name = "Luigi's Mansion";
                child->config.game_id = kChildOfTheGame;
                child->config.preferred_mac = model_mac;  // (the plugin of the child joins with the console's own MAC)
                child_in = child->Join();
                done = true;
            });
            while (!done) {
                h.Pump();
                Sleep(2);
            }
            t.join();
        }
        CHECK(child_in);
        CHECK(child->room.mac() == model_mac);
    } else if (how == 1) {
        bridge->room.UpdateGameInfo("Luigi's Mansion", kChildOfTheGame);
    } else {
        bridge->room.UpdateGameInfo("", 0);
        CHECK(PumpUntil({&h}, 4000, [&] { return !h.e().InRoom(model_mac); }));
        out_seen_ms = static_cast<u32>(platform::NowMs() - t9);
        PumpUntil({&h}, 1000, [] { return false; });
        bridge->room.UpdateGameInfo("Luigi's Mansion", kChildOfTheGame);
    }
    CHECK(PumpUntil({&h}, 17000, [&] { return h.Total() == 0; }));
    const u32 waited = static_cast<u32>(platform::NowMs() - t9);
    dlp_real::ChildWait::End end = {};
    CHECK(h.net.TakeChildWaitEnd(&end));
    std::printf("   state 9 with the guest awaited: out of the room seen at +%u ms, the game reads 0 at +%u ms (the wait: %u ms, %u back, %u stayed, %u not back)\n",
                out_seen_ms, waited, static_cast<unsigned>(end.waited_ms), static_cast<unsigned>(end.back), static_cast<unsigned>(end.stayed),
                static_cast<unsigned>(end.missing));
    if (how == 1) {
        CHECK_EQ(end.stayed, 1u);  // an Azahar never leaves the room: it holds the host 5 s, no more
        CHECK(waited >= 4700 && waited <= 6000);
    } else {
        CHECK_EQ(end.back, 1u);  // seen out, then back: the end with it
        CHECK(waited < 8000);
    }
    CHECK_EQ(end.missing, 0u);
    CHECK_EQ(h.net.ChildrenAwaited(), 0u);
    h.lobby.ServerFinalize();
    CHECK(Clean(h, "host"));
    CHECK_EQ(h.net.counters().bad, 0u);
    for (const std::string& s : m->violations()) {
        std::printf("   model violation: %s\n", s.c_str());
    }
    CHECK(m->violations().empty());
    if (child) {
        child->room.Stop();
    }
    bridge->room.Stop();
    bridge->target = nullptr;
    m.reset();
    CHECK_RULES();
}

static void TestI4(const std::string& host, u16 port) {
    RunI4(host, port, 0);
    RunI4(host, port, 1);
    RunI4(host, port, 2);
}

// ---- I5 (1.1.4, route B, spec 8 6.5): the 3DS Link app's page, then the prepared child's plugin, over the real room ---------------------------
static constexpr u64 kIslandGame = 0x00040000000F8200ULL;
static constexpr u64 kIslandChild = 0x00040001000F8200ULL;
static constexpr u64 kIslandPrepared = 0x000400000F8F8200ULL;  // (the user's formula, written out)
static constexpr u16 kIslandVersion = 1040;
static constexpr u32 kChildHoldMs = 8000;  // (Sources/ctr/plugin.cpp's kChildHoldIdMs: what the prepared child gives HoldIdentity)

/// Island Tour's child Ready in the app's table, through the app's own BuildTable (the index text, its record, AM and the plugin there, a block
/// whose sizes are 0: any host's).
static std::unique_ptr<dlpjoin::Children> IslandChildren(std::vector<u64>* missing) {
    namespace dc = azl::dlp_children;
    CHECK(dlpguest::Register(kIslandPrepared, dlpguest::kFormApplication));
    dc::Row r{};
    r.child = kIslandChild;
    r.game = kIslandGame;
    r.prepared = kIslandPrepared;
    r.version = kIslandVersion;
    r.where = 'S';
    char line[dc::kRowBytes + 1];
    CHECK(dc::FormatRow(r, line) != 0);
    const std::string text = std::string(dc::kIndexHeader) + "\n" + line;
    dlpguest::Guest g;
    g.game = kIslandGame;
    g.child = kIslandChild;
    g.prepared = kIslandPrepared;
    g.child_version = kIslandVersion;
    g.state = dlpguest::GuestState::Installed;
    std::unique_ptr<dlpjoin::Children> ch(new dlpjoin::Children);
    CHECK(dlpjoin::BuildTable(
        text.data(), text.size(), {g},
        [](u64, u16* v) {
            *v = kIslandVersion;
            return dlpguest::Presence::Present;
        },
        [](u64) { return true; },
        [](u64, u8* out) {
            std::memset(out, 0, dc::kBlockBytes);
            return true;
        },
        ch.get(), missing));
    CHECK_EQ(dlpjoin::ReadyCount(ch->table), 1u);
    return ch;
}

static std::string Hex12(const Mac& m) {
    char s[16];
    std::snprintf(s, sizeof(s), "%02x%02x%02x%02x%02x%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
    return s;
}

/// The page of the app as Session::Start wires it (dlp_join.cpp): the engine on the room, the Core ticked by the room's thread after the engine,
/// the room's lists to the engine, the identity of D-B4. Its Leave is Session::Stop's: LeaveRounds, then RoomClient::Stop (the polite disconnect).
struct AppPage {
    AppPage(const std::string& host, u16 port, const char* nick, const Mac& console) : console_(console) {
        children = IslandChildren(&missing);
        UdsEngine::Transport transport;
        transport.send = [this](WifiPacket& p) {
            if (!room.joined()) {
                return;
            }
            p.transmitter_address = room.mac();
            g_rules.Inspect(p);
            room.SendWifiPacket(p);
        };
        transport.get_mac = [this] { return room.joined() ? room.mac() : console_; };
        engine.reset(new UdsEngine(&kernel, transport));
        std::u16string n;
        for (const char* p = nick; *p != '\0'; ++p) {
            n.push_back(static_cast<char16_t>(*p));
        }
        block = ::operator new(sizeof(dlpjoin::Core));
        core = dlpjoin::MakeCore(block, sizeof(dlpjoin::Core), engine.get(), console_, n, &children->table, missing);
        room.SetWifiCallback([this](const WifiPacket& p) { engine->OnWifiPacket(p); });
        room.SetWifiPrefilter([this](const u8* message, std::size_t size) { return engine->TryDiscardEncoded(message, size); });
        room.SetTickCallback([this](u64 now_ms) {
            engine->Tick(now_ms);
            core->Step(now_ms);
        });
        room.SetRoomInfoCallback([this](const room::RoomInfo& info) {
            std::vector<Mac> plays;
            for (const room::MemberInfo& m : info.members) {
                if (RoomMemberPlays(m.game_name, m.game_id)) {
                    plays.push_back(m.mac);
                }
            }
            engine->OnRoomMembers(plays);
        });
        config.host = host;
        config.port = port;
        config.nickname = nick;
        config.preferred_mac = console_;  // (D-B4: the console's own MAC - the child comes back with it)
        config.console_id_hash = "3ds-" + Hex12(console_) + "-dlp";
        config.game_name = "Download Play (3DS Link)";
        config.game_id = title_rules::kAppTid;
    }
    ~AppPage() {
        room.Stop();
        dlpjoin::EndCore(core);
        ::operator delete(block);
    }
    bool Join() {
        room.Start(config);
        const bool joined = WaitFor(8000, [this] {
            return room.state() == RoomClient::State::Joined || (room.state() == RoomClient::State::Idle && room.error() != RoomClient::Error::None);
        }) && room.joined();
        if (joined) {
            g_rules.AddMember(room.mac());
        }
        return joined;
    }
    /// Session::Stop: the two rounds after the release, then the room left politely. True when the rounds came.
    bool Leave() {
        const bool rounds = dlpjoin::LeaveRounds(*core, &platform::NowMs, &platform::SleepMs);
        room.Stop();
        return rounds;
    }
    Mac console_;
    std::unique_ptr<dlpjoin::Children> children;
    std::vector<u64> missing;
    RoomClient::Config config;
    RoomClient room;
    FakeKernel kernel;
    std::unique_ptr<UdsEngine> engine;
    void* block = nullptr;
    dlpjoin::Core* core = nullptr;
};

/// The prepared child's plugin in the room: Plugin::Connect's identity (EffectiveNickname with its suffix rule, "3ds-<mac>", the console's MAC or
/// none) driven by RejoinPolicy as Plugin::Tick drives it, HoldIdentity on as EarlyInit sets it for the prepared child.
struct PluginChild {
    PluginChild(const std::string& host, u16 port, const char* nick, const Mac& console, u64 launch_ms)
        : host_(host), port_(port), nick_(nick), console_(console), launch_ms_(launch_ms) {
        policy.HoldIdentity(kChildHoldMs);
    }
    ~PluginChild() {
        room.Stop();
    }
    /// One call of Plugin::Tick's part that joins the room.
    void Tick(u64 now) {
        if (room.state() == RoomClient::State::Idle && room.error() != RoomClient::Error::None && errors.size() < attempt_ms.size()) {
            errors.push_back(room.error());  // (how the last attempt ended)
        }
        if (room.joined() && joined_ms == 0) {
            joined_ms = now;
            joined_attempt = static_cast<u32>(attempt_ms.size());
            policy.NoteJoined();
        }
        RejoinPolicy::Input in;
        in.want_connected = true;
        in.state = room.state();
        in.error = room.error();
        in.now_ms = now;
        in.launch_ms = launch_ms_;
        in.nickname_automatic = true;  // (the console's name: the case where the policy may suffix it)
        const RejoinPolicy::Step step = policy.Update(in);
        alive = alive && step.alive;
        held += step.note == RejoinPolicy::Note::HeldIdentity;
        changed += step.note == RejoinPolicy::Note::MacTaken || step.note == RejoinPolicy::Note::NameTaken;
        if (step.clear_error) {
            room.ClearError();
        }
        if (step.connect) {
            RoomClient::Config rc;
            rc.host = host_;
            rc.port = port_;
            rc.nickname = Nickname();
            rc.preferred_mac = policy.prefer_real_mac() ? console_ : kNoPreferredMac;
            rc.console_id_hash = "3ds-" + Hex12(console_);
            rc.game_name = "Island Tour";
            rc.game_id = kIslandPrepared;
            attempt_ms.push_back(now);
            room.Start(rc);
        }
    }
    /// Plugin::EffectiveNickname for a console's own name.
    std::string Nickname() const {
        std::string name = nick_;
        if (policy.nickname_suffixed()) {
            char suffix[8];
            std::snprintf(suffix, sizeof(suffix), "-%02X%02X", console_[4], console_[5]);
            name += suffix;
        }
        return name;
    }
    std::string host_;
    u16 port_;
    std::string nick_;
    Mac console_;
    u64 launch_ms_;
    RejoinPolicy policy;
    RoomClient room;
    std::vector<u64> attempt_ms;            // when each attempt began
    std::vector<RoomClient::Error> errors;  // how each refused attempt ended
    u64 joined_ms = 0;
    u32 joined_attempt = 0;  // 1-based
    u32 held = 0, changed = 0;
    bool alive = true;
};

static s32 g_ns_rc = 0;
static u8 g_ns_bytes[16];
static s32 FakeNsS(const u8 (&info)[16]) {  // (ns:s SetWirelessRebootInfo: the console's; here the 16 bytes are kept for the check)
    std::memcpy(g_ns_bytes, info, sizeof(g_ns_bytes));
    return g_ns_rc;
}

/// I5: `lingers` false = I5a (the child 500 ms after the app's Stop), true = I5b (the app leaves 3 s after the child began to try).
static void RunI5(const std::string& host, u16 port, bool lingers) {
    std::printf("I5%s: the 3DS Link app's page joins our host, hands over and leaves; the prepared child's plugin comes in %s\n", lingers ? "b" : "a",
                lingers ? "while the room still lists the app" : "500 ms after the app's Stop");
    g_rules.Reset();
    const char* const nick = lingers ? "PageB5b" : "PageB5a";  // (the console's nickname: the app's and the child's)
    const Mac console = {0x00, 0x1F, 0x32, 0xB5, 0x00, static_cast<u8>(lingers ? 0x0B : 0x0A)};  // (a made-up console MAC)
    // (what the host's room thread writes: declared before the host, so they outlive its thread)
    std::mutex mm;
    std::vector<room::MemberInfo> members;
    u32 wrong_identity = 0;  // members with the console's nickname suffixed, or the prepared title under another MAC
    // our host of Island Tour, H5's wait on, its room's lists as Plugin::OnRoomInfo gives them (AwaitsChildOf: the plugin's own)
    RoomConsole hc(host, port, lingers ? "IslandHostB" : "IslandHostA");
    hc.config.game_name = "Island Tour";
    hc.config.game_id = kIslandGame;
    RealDlpNet hn(hc.engine.get());
    DlpLobby hl(&hn, Player::Cfg(0x000F8200, 1, "Daisy", 4));
    hn.SetIdentity(Me(0xF001, "Daisy"));
    hn.SetPlayers(4);
    hn.SetChildWait(true);  // (what MakeRealDlpHub gives a game that hosts the real Download Play)
    UdsEngine* const he = hc.engine.get();
    hc.room.SetRoomInfoCallback([&, he](const room::RoomInfo& info) {
        std::vector<Mac> plays, dlp;
        for (const room::MemberInfo& m : info.members) {
            if (RoomMemberPlays(m.game_name, m.game_id)) {
                plays.push_back(m.mac);
            }
            if (azl::ctr::AwaitsChildOf(m.game_id)) {
                dlp.push_back(m.mac);
            }
        }
        he->OnRoomMembers(plays);
        he->SetDownloadPlayMembers(dlp);
        std::lock_guard<std::mutex> l(mm);
        members = info.members;
        for (const room::MemberInfo& m : info.members) {
            wrong_identity += (m.nickname != nick && m.nickname.rfind(std::string(nick) + "-", 0) == 0) ||
                              (m.game_id == kIslandPrepared && m.mac != console);
        }
    });
    auto listed = [&](const Mac& mac, u64 game_id, const char* name) {
        std::lock_guard<std::mutex> l(mm);
        for (const room::MemberInfo& m : members) {
            if (m.mac == mac && m.game_id == game_id && m.nickname == name) {
                return true;
            }
        }
        return false;
    };
    auto app_listed = [&] {
        std::lock_guard<std::mutex> l(mm);
        for (const room::MemberInfo& m : members) {
            if (m.game_id == title_rules::kAppTid) {
                return true;
            }
        }
        return false;
    };
    std::unique_ptr<AppPage> app(new AppPage(host, port, nick, console));
    const bool in_room = hc.Join() && app->Join();
    CHECK(in_room);  // (a room that cannot be reached proves nothing: a failure)
    if (!in_room) {
        return;
    }
    CHECK(app->room.mac() == console);  // (D-B4: the app is in the room with the console's own MAC)
    std::mutex hm;
    std::atomic<bool> hstop{false};
    std::thread hthread([&] {
        while (!hstop) {
            {
                std::lock_guard<std::mutex> l(hm);
                hn.Pump();
                hl.Pump();
            }
            Sleep(3);
        }
    });
    auto host_total = [&] {
        std::lock_guard<std::mutex> l(hm);
        u8 ids[8];
        u32 total = 0;
        hl.ServerConnectingClients(ids, 8, &total);
        return total;
    };
    // the room's lists reach the host: the page (kAppTid) is one the host waits for
    CHECK(WaitFor(4000, [&] { return he->InRoom(console) && he->InDownloadPlay(console) && listed(console, title_rules::kAppTid, nick); }));
    {
        std::lock_guard<std::mutex> l(hm);
        CHECK_EQ(hl.ServerInitialize(3, 0, nullptr), 0u);
        CHECK_EQ(hl.ServerStartAccepting(true, 6), 0u);
    }
    // the page lists the host as Join, the user presses A
    const u64 t_scan = platform::NowMs();
    const bool row = WaitFor(8000, [&] {
        for (const dlpjoin::Host& h : app->core->Hosts()) {
            if (h.g.host == hc.room.mac() && dlpjoin::ShowOf(h) == dlpjoin::Show::Join && h.prepared == kIslandPrepared) {
                return true;
            }
        }
        return false;
    });
    CHECK(row);
    const u32 row_ms = static_cast<u32>(platform::NowMs() - t_scan);
    app->core->AskJoin(hc.room.mac());
    CHECK(WaitFor(6000, [&] {
        std::lock_guard<std::mutex> l(hm);
        u32 w = 0;
        return hl.ServerClientState(2, &w) == 0 && (w >> 24) == kPeerWaiting && hn.PeerState(2) == RealDlpNet::kAuthed;
    }));
    {
        std::lock_guard<std::mutex> l(hm);
        CHECK_EQ(hl.ServerAcceptClient(2), 0u);
        CHECK_EQ(hl.ServerStartDistribution(), 0u);
    }
    CHECK(WaitFor(4000, [&] {
        std::lock_guard<std::mutex> l(hm);
        return hl.server_state() == kSrvPassphrase;
    }));
    u8 nine[9];
    Pass(1, nine);
    {
        std::lock_guard<std::mutex> l(hm);
        CHECK_EQ(hl.ServerSendPassphrase(nine), 0u);
    }
    CHECK(WaitFor(4000, [&] {
        std::lock_guard<std::mutex> l(hm);
        return hl.server_state() == kSrvComplete;
    }));
    const u64 t9 = platform::NowMs();
    CHECK(WaitFor(3000, [&] { return (app->core->Word() >> 24) == kCliComplete; }));
    {
        std::lock_guard<std::mutex> l(hm);
        CHECK_EQ(hn.ChildrenAwaited(), 1u);  // state 9: the page's member is awaited (AwaitsChildOf(kAppTid))
    }
    // the hand-over (ns:s faked): the host's MAC, the FIRST passphrase, [15] = 0, the prepared title of the row
    g_ns_rc = 0;
    std::memset(g_ns_bytes, 0xFF, sizeof(g_ns_bytes));
    s32 rc = -1;
    const u64 pass_ms = app->core->passphrase_ms();
    const u64 jump = dlpjoin::HandOver(*app->core, &FakeNsS, &rc);
    CHECK_EQ(rc, 0);
    CHECK_EQ(jump, kIslandPrepared);
    const Mac host_mac = hc.room.mac();
    CHECK(std::memcmp(g_ns_bytes, host_mac.data(), 6) == 0 && std::memcmp(g_ns_bytes + 6, nine, 9) == 0 && g_ns_bytes[15] == 0);
    std::memset(g_ns_bytes, 0, sizeof(g_ns_bytes));
    std::unique_ptr<PluginChild> child;
    u64 app_gone_ms = 0, stop_ms = 0, gone_seen_ms = 0;
    bool rounds = false, ack = false;
    auto leave = [&] {
        stop_ms = platform::NowMs();
        rounds = app->Leave();
        ack = app->room.LeaveAcknowledged();
        app_gone_ms = platform::NowMs();
    };
    if (!lingers) {
        leave();
        CHECK(WaitFor(3000, [&] { return !app_listed(); }));
        gone_seen_ms = platform::NowMs();
        while (platform::NowMs() < stop_ms + 500) {
            Sleep(5);
        }
        child.reset(new PluginChild(host, port, nick, console, platform::NowMs()));
    } else {
        Sleep(200);
        child.reset(new PluginChild(host, port, nick, console, platform::NowMs()));
    }
    const u64 launch = platform::NowMs();
    for (;;) {
        const u64 now = platform::NowMs();
        child->Tick(now);
        if (lingers && stop_ms == 0 && now >= launch + 3000) {
            CHECK(child->joined_ms == 0);  // (the app is still listed: the child is not in yet)
            leave();
        }
        if (lingers && stop_ms != 0 && gone_seen_ms == 0 && !app_listed()) {
            gone_seen_ms = platform::NowMs();
        }
        if (child->joined_ms != 0 || !child->alive || now > launch + kChildHoldMs + 4000) {
            break;
        }
        Sleep(10);
    }
    CHECK(rounds);  // (D-B10: two rounds of the network thread after the release, before the room was left)
    CHECK(ack);     // (the room answered the polite disconnect: LeaveAcknowledged)
    CHECK(child->alive);
    CHECK(child->joined_ms != 0);
    CHECK(child->room.mac() == console);  // the console's own MAC, never a room-assigned one
    CHECK(child->policy.prefer_real_mac());
    CHECK(!child->policy.nickname_suffixed());  // the console's name, never the suffix
    CHECK_EQ(child->changed, 0u);
    CHECK(WaitFor(3000, [&] { return listed(console, kIslandPrepared, nick); }));  // (the room lists the child as the app was: MAC and name)
    if (!lingers) {
        CHECK_EQ(child->joined_attempt, 1u);  // no collision: in at its first attempt
        CHECK(child->errors.empty());
        CHECK_EQ(child->held, 0u);
    } else {
        CHECK(child->joined_attempt >= 2u);
        CHECK(!child->errors.empty());
        u32 collisions = 0;
        for (RoomClient::Error e : child->errors) {
            collisions += e == RoomClient::Error::NameCollision || e == RoomClient::Error::MacCollision;
        }
        CHECK_EQ(collisions, static_cast<u32>(child->errors.size()));  // refused for the app still listed (the name first: the room's order)
        CHECK_EQ(child->held, 1u);  // HeldIdentity said once
        if (child->joined_attempt >= 2) {
            // in at its first attempt after the app is gone, within the hold
            CHECK(child->attempt_ms[child->joined_attempt - 1] >= app_gone_ms);
            CHECK(child->attempt_ms[child->joined_attempt - 2] < app_gone_ms);
            CHECK(child->attempt_ms[child->joined_attempt - 1] - launch < kChildHoldMs);
        }
    }
    {
        std::lock_guard<std::mutex> l(mm);
        CHECK_EQ(wrong_identity, 0u);
    }
    // the host's wait: the app seen out and its child back
    CHECK(WaitFor(dlp_real::ChildWait::kMaxMs + 2000, [&] { return host_total() == 0; }));
    const u32 waited = static_cast<u32>(platform::NowMs() - t9);
    dlp_real::ChildWait::End end = {};
    CHECK(WaitFor(500, [&] {
        std::lock_guard<std::mutex> l(hm);
        return hn.TakeChildWaitEnd(&end);
    }));
    const u32 exit_after_pass = pass_ms != 0 && app_gone_ms > pass_ms ? static_cast<u32>(app_gone_ms - pass_ms) : 0;
    std::printf("   the host listed as Join after %u ms; from the passphrase to the room exit %u ms; Stop %u ms (rounds %d, the room answered %d); "
                "the app gone from the host's list %u ms after Stop; the child in at attempt %u (%zu refused, held %u), %u ms after its launch; "
                "the host's game reads 0 at +%u ms (back %u, stayed %u, missing %u)\n",
                row_ms, exit_after_pass, static_cast<u32>(app_gone_ms - stop_ms), rounds, ack,
                gone_seen_ms != 0 ? static_cast<u32>(gone_seen_ms - stop_ms) : 0, child->joined_attempt, child->errors.size(), child->held,
                static_cast<u32>(child->joined_ms - launch), waited, static_cast<unsigned>(end.back), static_cast<unsigned>(end.stayed),
                static_cast<unsigned>(end.missing));
    CHECK(exit_after_pass != 0 && exit_after_pass < dlp_real::ChildWait::kLeaveMs);  // (D-B1.6: out before the host takes the guest for an Azahar)
    CHECK(gone_seen_ms != 0);
    CHECK_EQ(end.back, 1u);  // route B: the page seen out, its child back with the same MAC: the end with it
    CHECK_EQ(end.stayed, 0u);
    CHECK_EQ(end.missing, 0u);
    CHECK(waited < dlp_real::ChildWait::kLeaveMs + 4000);
    CHECK_EQ(hn.counters().content, 0u);  // (the content is never asked)
    hstop = true;
    hthread.join();
    hl.ServerFinalize();
    CHECK_EQ(hn.counters().bad, 0u);
    child.reset();
    app.reset();
    hc.room.Stop();  // (its thread ends before the adapter and the lobby go)
    CHECK_RULES();
}

static void TestI5(const std::string& host, u16 port) {
    RunI5(host, port, false);
    RunI5(host, port, true);
}

// ---- I6 (1.1.5, analysis/dlp-invio-figlio-2026-12-04/PROGETTO.md, step 11): our host SENDS its child to the model of Azahar's client --------------
static constexpr u64 kLuigiGame = 0x00040000001D1A00ULL;  // Luigi's Mansion (Europe): a game of the real Download Play, it sends its child
static constexpr u64 kCiaAt = 0x3A40;                     // where the synthetic CIA starts in the image (as Tests/dlp_real_net_test.cpp; no meaning)
static constexpr u32 kI6Transfer = 3u * 1024u * 1024u;    // 3 MB: 2185 fragments, 12 whole blocks and one of a fragment
static constexpr u32 kStallMs = 1500;                     // the host's network thread stopped (the room client's queue keeps a frame 1000 ms)

#ifdef AZL_E3DS
// I6t: the time the console's soc service takes for a send, faked on the PC. Every datagram the HOST's network thread hands to the socket through the
// plugin's layer (Sources/enet/enet_3ds.c: enet_socket_send -> sendto, which the link wraps) waits this long first: `small` below kSocSendBig bytes,
// `big` from there (the two datagrams of a fragment). Nothing else waits: the bridge's network thread, the gate, the model.
static std::atomic<u32> g_send_small_us{0}, g_send_big_us{0};
static std::atomic<u64> g_host_sends{0}, g_host_big{0}, g_host_send_us{0};
static thread_local bool t_host_net = false;
extern "C" ssize_t __real_sendto(int fd, const void* buf, size_t len, int flags, const sockaddr* to, socklen_t tolen);
extern "C" ssize_t __wrap_sendto(int fd, const void* buf, size_t len, int flags, const sockaddr* to, socklen_t tolen) {
    if (!t_host_net) {
        return __real_sendto(fd, buf, len, flags, to, tolen);
    }
    const auto t0 = std::chrono::steady_clock::now();
    const u32 us = len >= kSocSendBig ? g_send_big_us.load() : g_send_small_us.load();
    if (us != 0) {
        std::this_thread::sleep_for(std::chrono::microseconds(us));
    }
    const ssize_t r = __real_sendto(fd, buf, len, flags, to, tolen);
    ++g_host_sends;
    g_host_big += len >= kSocSendBig ? 1u : 0u;
    g_host_send_us += static_cast<u64>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
    return r;
}
static constexpr const char* kBuild = "3ds";
#else
static constexpr const char* kBuild = "pc";
#endif

/// A UDP forwarder between the host's room client and the room (Tests/room_integration.cpp's UdpGate, with a delay): every datagram waits
/// `one_way_ms` in its direction - a far room, a round trip of 2 x one_way_ms, which the loopback of Docker never is. The datagrams the host sends are
/// counted, those of kSocSendBig bytes or more apart (the first of the two of a fragment: soc_send_big counts them the same way on the console).
class DelayGate {
public:
    struct Count {
        u64 big = 0, small = 0;
    };
    DelayGate(const std::string& server_host, u16 server_port, u32 one_way_ms) : delay_us_(static_cast<u64>(one_way_ms) * 1000u) {
        addrinfo hints{};
        addrinfo* found = nullptr;
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        if (getaddrinfo(server_host.c_str(), std::to_string(server_port).c_str(), &hints, &found) != 0 || found == nullptr) {
            return;
        }
        std::memcpy(&server_, found->ai_addr, sizeof(server_));
        freeaddrinfo(found);
        in_ = socket(AF_INET, SOCK_DGRAM, 0);
        out_ = socket(AF_INET, SOCK_DGRAM, 0);
        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (in_ < 0 || out_ < 0 || bind(in_, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0) {
            return;
        }
        const int ring = 1 << 20;  // (a burst of the host or of the room waits in the gate's queue, not lost in the kernel's ring)
        setsockopt(in_, SOL_SOCKET, SO_RCVBUF, &ring, sizeof(ring));
        setsockopt(out_, SOL_SOCKET, SO_RCVBUF, &ring, sizeof(ring));
        socklen_t length = sizeof(local);
        getsockname(in_, reinterpret_cast<sockaddr*>(&local), &length);
        port_ = ntohs(local.sin_port);
        thread_ = std::thread([this] { Loop(); });
    }
    ~DelayGate() {
        stop_ = true;
        if (thread_.joinable()) {
            thread_.join();
        }
        if (in_ >= 0) {
            close(in_);
        }
        if (out_ >= 0) {
            close(out_);
        }
    }
    /// The port the host's room client connects to, on 127.0.0.1; 0 if the gate could not be made.
    u16 port() const {
        return port_;
    }
    /// The datagrams the host sent so far.
    Count up() const {
        Count c;
        c.big = big_.load();
        c.small = small_.load();
        return c;
    }

private:
    struct Held {
        u64 due_us;
        std::vector<u8> bytes;
    };
    static u64 NowUs() {
        return static_cast<u64>(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }
    void Loop() {
        std::vector<u8> buffer(4096);
        std::deque<Held> up, down;  // (one delay for every datagram: each direction keeps its order)
        while (!stop_.load()) {
            u64 now = NowUs();
            while (!up.empty() && up.front().due_us <= now) {
                sendto(out_, up.front().bytes.data(), up.front().bytes.size(), 0, reinterpret_cast<const sockaddr*>(&server_), sizeof(server_));
                up.pop_front();
            }
            while (!down.empty() && down.front().due_us <= now) {
                sendto(in_, down.front().bytes.data(), down.front().bytes.size(), 0, reinterpret_cast<const sockaddr*>(&client_), sizeof(client_));
                down.pop_front();
            }
            u64 next = now + 5000;
            if (!up.empty() && up.front().due_us < next) {
                next = up.front().due_us;
            }
            if (!down.empty() && down.front().due_us < next) {
                next = down.front().due_us;
            }
            pollfd fds[2] = {{in_, POLLIN, 0}, {out_, POLLIN, 0}};
            if (poll(fds, 2, static_cast<int>((next - now + 999) / 1000)) <= 0) {
                continue;
            }
            now = NowUs();
            if ((fds[0].revents & POLLIN) != 0) {
                for (;;) {
                    sockaddr_in from{};
                    socklen_t length = sizeof(from);
                    const ssize_t n = recvfrom(in_, buffer.data(), buffer.size(), MSG_DONTWAIT, reinterpret_cast<sockaddr*>(&from), &length);
                    if (n <= 0) {
                        break;
                    }
                    client_ = from;  // (the room answers only after the host spoke: the address is known before anything goes down)
                    ++(n >= static_cast<ssize_t>(kSocSendBig) ? big_ : small_);
                    up.push_back(Held{now + delay_us_, std::vector<u8>(buffer.begin(), buffer.begin() + n)});
                }
            }
            if ((fds[1].revents & POLLIN) != 0) {
                for (;;) {
                    const ssize_t n = recvfrom(out_, buffer.data(), buffer.size(), MSG_DONTWAIT, nullptr, nullptr);
                    if (n <= 0) {
                        break;
                    }
                    down.push_back(Held{now + delay_us_, std::vector<u8>(buffer.begin(), buffer.begin() + n)});
                }
            }
        }
    }

    const u64 delay_us_;
    int in_ = -1, out_ = -1;
    u16 port_ = 0;
    sockaddr_in server_{};
    sockaddr_in client_{};
    std::atomic<u64> big_{0}, small_{0};
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

/// I6's host: Luigi's console wired as the plugin wires it. Its room client's thread runs, in its Tick, the engine's Tick and then the adapter's and the
/// lobby's Pump under the mutex that the test's commands (the game's) take too: Plugin's tick callback -> DlpHub::Tick. The fragments of the child go
/// from the network thread into the room client's queue, as on the console. `stall_at` (set before Join): after the Pump that passed that many
/// fragments the thread stops kStallMs, once.
struct SendHost {
    SendHost(const std::string& host, u16 port, const char* nick, dlp_real::ChildFeed* f)
        : con(host, port, nick), net(con.engine.get()), lobby(&net, Player::Cfg(kLuigiLow, 1, nick)), feed(f) {
        net.SetIdentity(Me(0xF001u, nick));
        con.room.SetTickCallback([this](u64 now_ms) { Tick(now_ms); });
    }
    ~SendHost() {
        con.room.Stop();  // (its thread ends before the adapter and the lobby go)
    }
    void Tick(u64 now_ms) {
#ifdef AZL_E3DS
        t_host_net = true;  // (I6t: the sends of this thread are the console's)
        // (and it is the network thread the layer's soc counters count: one per process, the last room client that started marks itself, and the
        // bridge's starts after this one - on the console the host's is the only one)
        platform::MarkNetThread();
#endif
        con.engine->Tick(now_ms);
        u32 sent = 0;
        {
            std::lock_guard<std::mutex> l(m);
            net.Pump();
            lobby.Pump();
            sent = feed->sent();
        }
        ++ticks;
        if (stall_at != 0 && !stalled.load() && sent >= stall_at) {
            stalled = true;
            stalled_after = sent;
            Sleep(kStallMs);  // (what the Pump just queued waits longer than the room client's queue keeps a frame)
        }
    }
    /// `f` under the mutex of the network work; its result by value.
    template <typename F>
    auto Locked(F f) -> typename std::decay<decltype(f())>::type {
        std::lock_guard<std::mutex> l(m);
        return f();
    }
    Mac mac() {
        return con.room.mac();
    }
    u32 ClientExt(u8 node) {  // (under the mutex)
        u32 w = 0;
        return lobby.ServerClientState(node, &w) == 0 ? (w >> 24) : 0xFFu;
    }
    RoomConsole con;
    RealDlpNet net;
    DlpLobby lobby;
    dlp_real::ChildFeed* const feed;
    std::mutex m;
    u32 stall_at = 0;
    std::atomic<bool> stalled{false};
    std::atomic<u32> stalled_after{0};
    std::atomic<u64> ticks{0};
};

/// What the host put on the wire of the session (channel 2): every fragment, in order, with its destination node; whether each one is the child's bytes
/// at its place with the length of its place, whether one went to everybody, a StartDistribution or a probe of a low label after the first one
/// (Tests/dlp_real_net_test.cpp's FragmentsOn, on the frames the host's engine hands to its room client).
struct ChildWire {
    ChildWire(const std::vector<u8>& c, u32 t) : child(c), transfer(t) {}
    void Note(const WifiPacket& w) {
        u8 ch = 0;
        std::vector<u8> p;
        SecureDataHeader h;
        if (!Payload(w, &ch, &p) || ch != RealDlpNet::kChannelDialogue || p.size() < dlp_real::kHeaderBytes || !ParseSecureDataHeader(w.data, &h)) {
            return;
        }
        std::lock_guard<std::mutex> l(mu);
        if (p[0] == 3) {
            a3_after_data += data ? 1u : 0u;
        } else if (p[0] == 5) {
            ++probes;
            labels_low += data && p[0x0D] < dlp_real::kFirstLabel ? 1u : 0u;
        }
        if (p[0] != 4) {
            return;
        }
        last_ms = platform::NowMs();
        if (!data) {
            data = true;
            first_ms = last_ms;
        }
        broadcast += AzaharDlpClient::IsBroadcastFragment(w) ? 1u : 0u;
        if (p.size() < dlp_real::kDataHeaderBytes) {
            shaped = false;
            return;
        }
        const u32 idx = LoadBE16(&p[0x18]), n = LoadBE16(&p[0x1A]);
        const u32 f = LoadBE32(&p[0x14]) * dlp_real::kBlockFragments + idx;
        sent.push_back({h.dest_node_id, f});
        shaped = shaped && idx < dlp_real::kBlockFragments && n != 0 && n == dlp_real::FragmentLength(f, transfer) &&
                 p.size() == dlp_real::kDataHeaderBytes + n && static_cast<u64>(f) * dlp_real::kFragmentBytes + n <= child.size() &&
                 std::memcmp(p.data() + dlp_real::kDataHeaderBytes, child.data() + static_cast<std::size_t>(f) * dlp_real::kFragmentBytes, n) == 0;
    }
    const std::vector<u8>& child;
    const u32 transfer;
    std::mutex mu;
    std::vector<std::pair<u16, u32>> sent;  // (destination node, fragment)
    bool data = false, shaped = true;
    u32 a3_after_data = 0, probes = 0, labels_low = 0, broadcast = 0;
    u64 first_ms = 0, last_ms = 0;
};

struct I6Run {
    const char* tag;   // the run's name in the line of figures
    const char* what;
    u32 one_way_ms;    // the gate's delay in each direction (the round trip is twice that)
    u32 stall_at;      // 0, or: the host's network thread stops kStallMs after the Pump that passed this many fragments
    u32 small_us;      // I6t: the fake time of a send of the host's network thread, below kSocSendBig bytes ...
    u32 big_us;        // ... and from there (the build with the plugin's ENet layer only)
};

static u32 g_i6_runs = 0;  // (each run's members have names of their own: the room may list those of the run before for a moment)

static void RunI6(const std::string& host, u16 port, const I6Run& k) {
    using Feed = dlp_real::ChildFeed;
    const u32 transfer = kI6Transfer, total = dlp_real::FragmentsFor(transfer);
    const u32 blocks = (total + dlp_real::kBlockFragments - 1) / dlp_real::kBlockFragments;
    const bool stall = k.stall_at != 0;
    const int failures_before = g_failures;
    std::printf("I6 %s: %s (%u bytes, %u fragments, %u blocks; round trip %u ms through the gate; sends of the host %u/%u us)\n", k.tag, k.what, transfer,
                total, blocks, 2 * k.one_way_ms, k.small_us, k.big_us);
    g_rules.Reset();
    const u32 run = ++g_i6_runs;
    const std::string host_nick = "SendH" + std::to_string(run), model_nick = "AzahM" + std::to_string(run);
    // the plugin's side: the child (synthetic) in an image of the RomFS, the source published, the title of the announcement, the plugin's thread
    const std::vector<u8> child = SyntheticChild(transfer + 0x2020u, 0x1600u + run);
    FakeChildFile file(child, kCiaAt);
    Feed feed;
    feed.Publish(ChildSource(kLuigiGame, kCiaAt, transfer, kLuigiLow));
    const std::unique_ptr<dlp_real::TitleBlock> title = ChildTitle(kLuigiLow, transfer);
    FeedServer server(feed, file.file());  // (it goes after the host's network thread ended: the members below are destroyed first)
    DelayGate gate(host, port, k.one_way_ms);
    CHECK(gate.port() != 0);
    if (gate.port() == 0) {
        return;
    }
    ChildWire wire(child, transfer);
    SendHost h("127.0.0.1", gate.port(), host_nick.c_str(), &feed);
    h.net.SetTitleBlock(title.get());
    h.net.SetChildFeed(&feed);
    h.con.on_send = [&wire](const WifiPacket& w) { wire.Note(w); };
    h.stall_at = k.stall_at;
    // the model's radio: an ENet member of the real room; its own console sits alone in an in-memory room and its frames are forwarded (as I2)
    RoomConsole bridge(host, port, model_nick.c_str());
    const bool both_in = h.con.Join() && bridge.Join();
    if (!both_in) {
        std::fprintf(stderr, "  (cannot continue without both players in the room)\n");
    }
    CHECK(both_in);
    if (!both_in) {
        return;
    }
    MockRoom mock;
    const Mac model_mac = bridge.room.mac();
    std::unique_ptr<AzaharDlpClient> m(new AzaharDlpClient(mock, 2, "Azahar", 11, &model_mac));
    m->want_content = true;
    m->con.sniff = [&bridge](const WifiPacket& p) {
        WifiPacket copy = p;
        bridge.room.SendWifiPacket(copy);
    };
    bridge.target = &m->e();
    struct Unhook {  // (the bridge's thread ends before the model goes, whichever way the run ends)
        RoomConsole& b;
        std::unique_ptr<AzaharDlpClient>& model;
        ~Unhook() {
            b.room.Stop();
            b.target = nullptr;
            model.reset();
        }
    } unhook{bridge, m};
    // the model reads the announcement (its probe keeps the title) and joins; the game accepts it (Luigi's Mansion: by hand)
    CHECK_EQ(h.Locked([&] { return h.lobby.ServerInitialize(1, 0, nullptr); }), 0u);
    CHECK_EQ(h.Locked([&] { return h.lobby.ServerStartAccepting(true, 6); }), 0u);
    CHECK(WaitFor(4000, [&] { return m->Heard(h.mac()); }));
    const AzaharDlpClient::Probe pr = m->ProbeHost(h.mac());
    CHECK(pr.all);
    CHECK_EQ(pr.transfer_size, transfer);  // (what the client counts its fragments from)
    CHECK(WaitFor(2000, [&] { return h.con.engine->SpectatorCount() == 0; }));  // (no announcement while the child travels: nobody reads it)
    const bool joined = m->StartSession(h.mac());
    CHECK(joined);
    CHECK(WaitFor(4000, [&] { return h.Locked([&] { return h.net.PeerState(2); }) == RealDlpNet::kAuthed; }));
    CHECK_EQ(h.Locked([&] { return h.lobby.ServerAcceptClient(2); }), 0u);
    // the counts before the first fragment: the room client's queue, the host's datagrams, the plugin's ENet layer
    const u32 cap0 = g_stats.tx_cap_drops, stale0 = g_stats.tx_stale_drops;
    const DelayGate::Count up0 = gate.up();
    const u64 ticks0 = h.ticks.load();
#ifdef AZL_E3DS
    const u64 soc_big0 = g_stats.soc_send_big, sends0 = g_host_sends.load(), hbig0 = g_host_big.load(), send_us0 = g_host_send_us.load();
    const u32 recv0 = g_stats.soc_calls[0], empty0 = g_stats.soc_calls[1], polls0 = g_stats.soc_calls[3];  // (the host's soc calls: recv with data, empty, poll)
    g_send_small_us = k.small_us;
    g_send_big_us = k.big_us;
#endif
    CHECK_EQ(h.Locked([&] { return h.lobby.ServerStartDistribution(); }), 0u);
    const u64 t_sd = platform::NowMs();
    // while it downloads: the lobby in 6, the client listed as starting (6), the adapter says it sends to it
    bool held = true, seen_sending = false;
    const u32 limit_ms = 60000u + static_cast<u32>(static_cast<u64>(total) * (k.small_us + k.big_us) * 2u / 1000u);
    const bool ended = WaitFor(limit_ms, [&] {
        return h.Locked([&] {
            const bool over = m->installed() || feed.counters().stopped != 0;
            if (!over) {
                held = held && h.lobby.server_state() == kSrvDistributing && h.ClientExt(2) == kPeerStarting;
                seen_sending = seen_sending || (h.net.Downloading() == 0x01 && h.net.PeerState(2) == RealDlpNet::kSending);
            }
            return over;
        });
    });
    const u32 took = static_cast<u32>(platform::NowMs() - t_sd);
    const u64 ticks = h.ticks.load() - ticks0;
    CHECK(ended);
    Sleep(300);  // (the datagrams of the last fragments reach the gate: the counts below meet)
    const DelayGate::Count up1 = gate.up();
    const u64 big = up1.big - up0.big, small = up1.small - up0.small;
    const u32 cap = g_stats.tx_cap_drops - cap0, stale_drops = g_stats.tx_stale_drops - stale0;
    u64 host_sends = 0, host_big = 0, host_send_ms = 0, soc_big = 0;
    u32 soc_recv = 0, soc_empty = 0, soc_polls = 0;
#ifdef AZL_E3DS
    g_send_small_us = 0;
    g_send_big_us = 0;
    host_sends = g_host_sends.load() - sends0;
    host_big = g_host_big.load() - hbig0;
    host_send_ms = (g_host_send_us.load() - send_us0) / 1000u;
    soc_big = g_stats.soc_send_big - soc_big0;
    soc_recv = g_stats.soc_calls[0] - recv0;
    soc_empty = g_stats.soc_calls[1] - empty0;
    soc_polls = g_stats.soc_calls[3] - polls0;
#endif
    u8 pass[9];
    Pass(1, pass);
    if (!stall) {
        CHECK(m->installed());
        CHECK(held);
        CHECK(seen_sending);
        // then START_ACK (the client 7), 8, the passphrase, 9
        CHECK(WaitFor(3000, [&] { return h.Locked([&] { return h.lobby.server_state(); }) == kSrvPassphrase; }));
        CHECK_EQ(h.Locked([&] { return h.ClientExt(2); }), static_cast<u32>(kPeerDistributed));
        CHECK_EQ(h.Locked([&] { return h.net.Downloading(); }), 0u);
        CHECK_EQ(h.Locked([&] { return h.lobby.ServerSendPassphrase(pass); }), 0u);
        CHECK(WaitFor(4000, [&] { return h.Locked([&] { return h.lobby.server_state(); }) == kSrvComplete; }));
        CHECK(WaitFor(2000, [&] { return m->state() == AzaharDlpClient::kComplete; }));
        CHECK(m->passphrase() == std::vector<u8>(pass, pass + 9));
        // the CIA the client installed is the child's first transfer_size bytes, byte for byte
        const std::vector<u8> got = m->cia();
        CHECK_EQ(got.size(), static_cast<std::size_t>(transfer));
        CHECK(got.size() == transfer && std::equal(got.begin(), got.end(), child.begin()));
        CHECK(m->install_ok());
        CHECK(!m->install_mismatch);
        CHECK(!m->no_title_info);
        CHECK_EQ(m->frags_duplicate.load() + m->frags_extra.load() + m->frags_broadcast.load() + m->frags_bad_size.load() + m->frags_block_mismatch.load(), 0u);
        CHECK_EQ(m->dist_restarts.load(), 0u);
        const AzaharDlpClient::LastAck ack = m->last_ack();
        CHECK(ack.taken && ack.finished && !ack.needs && ack.label >= dlp_real::kFirstLabel);
    }
    // the wire: every fragment once, in order, to the client only, each the child's bytes at its place; no StartDistribution after the first one
    std::vector<std::pair<u16, u32>> sent;
    bool shaped = false;
    u32 broadcast = 0, a3_after_data = 0, labels_low = 0, probes_on_wire = 0;
    u64 first_ms = 0, last_ms = 0;
    {
        std::lock_guard<std::mutex> l(wire.mu);
        sent = wire.sent;
        shaped = wire.shaped;
        broadcast = wire.broadcast;
        a3_after_data = wire.a3_after_data;
        labels_low = wire.labels_low;
        probes_on_wire = wire.probes;
        first_ms = wire.first_ms > t_sd ? wire.first_ms - t_sd : 0;
        last_ms = wire.last_ms > t_sd ? wire.last_ms - t_sd : 0;
    }
    bool in_order = true, to_client = true;
    u32 past_block = 0;
    for (u32 i = 0; i < sent.size(); ++i) {
        in_order = in_order && sent[i].second == i;
        to_client = to_client && sent[i].first == 2;
        past_block += sent[i].second >= dlp_real::kBlockFragments ? 1u : 0u;
    }
    CHECK(in_order);
    CHECK(to_client);
    CHECK(shaped);
    CHECK_EQ(broadcast, 0u);  // (unicast only: a fragment to everybody would reach every member of the room)
    CHECK_EQ(a3_after_data, 0u);
    CHECK_EQ(labels_low, 0u);
    // the feed: the window, the file read once and only up to transfer_size, everything given back
    const Feed::Counters c = h.Locked([&] { return feed.counters(); });
    CHECK(c.in_flight_max <= dlp_real::kSendWindow);
    if (2u * k.one_way_ms * 1000u > dlp_real::kSendWindow * (k.small_us + k.big_us)) {
        CHECK_EQ(c.in_flight_max, dlp_real::kSendWindow);  // (the round trip of a far room: the window holds the sender)
    }  // (when sending a window's worth takes longer than the round trip, the sends hold it: the window is not reached)
    CHECK_EQ(file.opens.load(), 1);
    CHECK(file.furthest.load() <= kCiaAt + transfer);  // nothing read past transfer_size
    CHECK(WaitFor(1000, [&] { return feed.phase() == Feed::kIdle; }));
    CHECK(file.Balanced());
    std::vector<Feed::Note> notes;
    std::string events;
    {
        static const char* const kEvent[] = {"None", "Start", "End", "Stop", "Refuse"};
        Feed::Note n;
        while (feed.TakeNote(&n)) {  // (the plugin's thread takes them: here the test)
            events += (events.empty() ? "" : " ") + std::string(kEvent[static_cast<u8>(n.event) < 5 ? static_cast<u8>(n.event) : 0]);
            notes.push_back(n);
        }
    }
    // the adapter: nobody ejected for the content, no H3 guest
    CHECK_EQ(h.Locked([&] { return h.net.counters().content; }), 0u);
    CHECK_EQ(h.Locked([&] { return h.net.counters().bad; }), 0u);
    Mac guest = {};
    CHECK(!h.Locked([&] { return h.net.TakeContentGuest(&guest); }));
    if (!stall) {
        CHECK_EQ(static_cast<u32>(sent.size()), total);
        CHECK_EQ(c.fragments, total);
        CHECK_EQ(feed.taken(), total);
        CHECK_EQ(file.furthest.load(), kCiaAt + transfer);
        CHECK_EQ(events, std::string("Start End"));
        CHECK(notes.size() == 2 && notes[0].mac == m->mac() && notes[0].total == total && notes[1].fragments == total);
        // the room client's queue dropped nothing: neither for its caps (the ENet backlog over 64 KB) nor for age
        CHECK_EQ(cap, 0u);
        CHECK_EQ(stale_drops, 0u);
        // one big datagram per whole fragment (ENet's fragment of the frame of 1.5 KB, about 1.4 KB) and its tail: two per fragment; the last
        // fragment, short (768 bytes of 1440), goes whole in one small datagram
        const u32 whole = transfer / dlp_real::kFragmentBytes;
        CHECK(big >= whole && big <= total + total / 20);  // (ENet's resends: a few in a hundred with slow sends, whose time counts in the round trip)
        CHECK(small >= total);
#ifdef AZL_E3DS
        CHECK_EQ(host_big, big);  // (the host's network thread handed them to the socket: the gate saw each one)
        CHECK_EQ(soc_big, host_big);  // (and the plugin's layer counted them as the console counts them: the bridge sends no big one)
#endif
    } else {
        // the host's network thread stopped 1.5 s: what its Pump had queued went stale, the client's count went on without it, the probe at the
        // block's end saw it (D6): the send stopped, the client ejected, nothing of the next block sent; the lobby goes on without it
        CHECK(h.stalled.load());
        CHECK(!m->installed());
        CHECK_EQ(events, std::string("Start Stop"));
        CHECK(notes.size() == 2 && notes[1].cause == Feed::Cause::Lost && notes[1].mac == m->mac());
        CHECK_EQ(past_block, 0u);  // (seen at the block's end: nothing of the next block went)
        const u32 units = m->units(), lost = dlp_real::kBlockFragments - units;
        CHECK(units < dlp_real::kBlockFragments && lost <= dlp_real::kSendPerPump);
        CHECK(stale_drops >= lost);  // (the room client's queue threw them away: the stall was longer than it keeps a frame)
        CHECK_EQ(cap, 0u);
        CHECK(WaitFor(2000, [&] { return m->e().status() != NetworkStatus::ConnectedAsClient; }));  // (stopped: ejected)
        CHECK(WaitFor(3000, [&] { return h.Locked([&] { return h.lobby.server_state(); }) == kSrvPassphrase; }));
        CHECK_EQ(h.Locked([&] { return h.lobby.ServerSendPassphrase(pass); }), 0u);
        CHECK(WaitFor(4000, [&] { return h.Locked([&] { return h.lobby.server_state(); }) == kSrvComplete; }));
        std::printf("   stopped at the block's end after %u ms: %u fragments sent, %u lost in the queue (stale drops +%u), the stall after %u\n", took,
                    static_cast<u32>(sent.size()), lost, stale_drops, h.stalled_after.load());
    }
    CHECK_EQ(h.Locked([&] { return h.net.Downloading(); }), 0u);
    CHECK(h.con.room.joined());  // (no hang: the host's network thread is alive and in the room)
    h.Locked([&] { return h.lobby.ServerFinalize(); });
    m->StopSession();
    for (const std::string& s : m->violations()) {
        std::printf("   model violation: %s\n", s.c_str());
    }
    CHECK(m->violations().empty());
    CHECK(!m->session_broken);
    if (!stall) {
        const double kbs = took != 0 ? static_cast<double>(transfer) / 1024.0 / (took / 1000.0) : 0.0;
        std::printf("   installed after %u ms (first fragment at %llu ms): %.0f KB/s, %u probes on the wire (%u asked again), at most %u in flight; datagrams of the "
                    "host: %llu big, %llu small; queue drops +%u cap +%u stale\n",
                    took, static_cast<unsigned long long>(first_ms), kbs, probes_on_wire, c.asked_again, c.in_flight_max, static_cast<unsigned long long>(big),
                    static_cast<unsigned long long>(small), cap, stale_drops);
    }
    // the line of figures for the simulation of a session (analysis/dlp-invio-figlio-2026-12-04/sim): the columns of TestI6's header
    std::printf("I6t,%s,%s,%u,%u,%u,%u,%u,%u,%u,%llu,%llu,%llu,%llu,%llu,%u,%u,%u,%u,%llu,%llu,%llu,%llu,%u,%u,%u,%u,%u,%d\n", kBuild, k.tag, k.small_us, k.big_us,
                2 * k.one_way_ms, transfer, total, blocks, took, static_cast<unsigned long long>(first_ms), static_cast<unsigned long long>(last_ms),
                static_cast<unsigned long long>(big), static_cast<unsigned long long>(small), static_cast<unsigned long long>(ticks), c.in_flight_max, c.probes,
                c.asked_again, c.stale, static_cast<unsigned long long>(host_sends), static_cast<unsigned long long>(host_big),
                static_cast<unsigned long long>(host_send_ms), static_cast<unsigned long long>(soc_big), cap, stale_drops, soc_recv, soc_empty, soc_polls,
                g_failures == failures_before ? 1 : 0);
    CHECK_RULES();
}

static void TestI6(const std::string& host, u16 port) {
    std::printf("I6: our host sends its child to the model of Azahar's client over the real room (%s build)\n", kBuild);
    std::printf("I6t,build,run,small_us,big_us,rtt_ms,transfer,fragments,blocks,took_ms,first_ms,last_ms,big,small,ticks,in_flight_max,probes,asked_again,"
                "stale_answers,host_sends,host_big,host_send_ms,soc_big,cap_drops,stale_drops,soc_recv,soc_recv_empty,soc_polls,ok\n");
    RunI6(host, port, {"base", "the room's own round trip", 0, 0, 0, 0});
    RunI6(host, port, {"rtt100", "a round trip of 100 ms: the window holds the sender", 50, 0, 0, 0});
    RunI6(host, port, {"stall", "the host's network thread stopped 1.5 s after 100 fragments", 0, 100, 0, 0});
}

#ifdef AZL_E3DS
/// I6t: the times of a send with the console's soc service faked under the plugin's ENet layer, for the simulation of a session.
static void TestI6t(const std::string& host, u16 port) {
    std::printf("I6t: the times, every send of the host's network thread as slow as the console's\n");
    static const I6Run kRuns[] = {
        {"d3.7", "sends of 3.7 ms (a console's soc at rest)", 0, 0, 3700, 3700},
        {"d7", "sends of 7 ms", 0, 0, 7000, 7000},
        {"d12", "sends of 12 ms (a console's soc under load)", 0, 0, 12000, 12000},
        {"d3.7r100", "sends of 3.7 ms, a round trip of 100 ms", 50, 0, 3700, 3700},
        {"d12r100", "sends of 12 ms, a round trip of 100 ms", 50, 0, 12000, 12000},
        {"d3.7r300", "sends of 3.7 ms, a round trip of 300 ms", 150, 0, 3700, 3700},
        {"console", "the console's sends (2.4 ms small, 9.8 ms big), a round trip of 100 ms", 50, 0, 2400, 9800},
    };
    for (const I6Run& k : kRuns) {
        RunI6(host, port, k);
    }
}
#endif

/// Only the scenes named after the room (Tests/integration.sh runs the build with the plugin's ENet layer this way: I6 and I6t).
static int Scenes(const std::string& host, u16 port, int n, char** names) {
    for (int i = 0; i < n; ++i) {
        const std::string s = names[i];
        if (s == "I6") {
            TestI6(host, port);
#ifdef AZL_E3DS
        } else if (s == "I6t") {
            TestI6t(host, port);
#endif
        } else {
            std::fprintf(stderr, "unknown scene '%s' (I6; I6t in the build with the plugin's ENet layer, Tests/enet3ds/build.sh)\n", names[i]);
            return 2;
        }
    }
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: %s <room-host> <room-port> [scene...]   (scenes: I6; I6t in the build with the plugin's ENet layer)\n", argv[0]);
        return 2;
    }
    const std::string host = argv[1];
    const u16 port = static_cast<u16>(std::atoi(argv[2]));
    std::printf("dlp_real_room_probe: the real Download Play over the real room (%s:%u)\n", host.c_str(), port);
    if (argc > 3) {
        return Scenes(host, port, argc - 3, argv + 3);
    }
    TestI1(host, port);
    TestI2(host, port);
    TestI3(host, port);
    TestI4(host, port);
    TestI5(host, port);
    TestI6(host, port);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
