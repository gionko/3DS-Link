// The HOST of the real Download Play (1.1.3, phase F3 of analysis/luigi-azahar-2026-11-09/PROGETTO-DLP-VERO-1.1.3.md): our DlpLobby on
// the adapter RealDlpNet (azl/dlp_real_net.hpp), in front of a model of Azahar's Download Play client (Tests/azahar_dlp_peer.hpp,
// Azahar's dlp_clt_base.cpp transcribed). Same rig as Tests/dlp_real_engine_test.cpp (engines joined by the in-memory room of
// Tests/mock_room.hpp, real time, the Azahar-peer rule checker on every frame our engines send); the host's game is Luigi's Mansion
// (2018) as the console log shows it: one client, manual acceptance, channel 6, AcceptClient when the client is in, StartDistribution,
// then SendWirelessRebootPassphrase every 33 ms with a NEW passphrase while the state is 8 (NETCODE.md, point 2).
//
// Scenarios (design 7.3):
//   R1   the whole sequence with a client at RTT 0: the model reads the 5 frames within 1000 ms of its bind; GetConnectingClients stays 0
//        while it is a spectator and after its goodbye (NETCODE point 3); the Auth before the acceptance (point 5); the client 7 at the
//        ack of StartDistribution, 9 with the FIRST passphrase; the lobby 9 within 2000 ms of the BeginGame, with GetConnectingClients 0
//        (point 6) and the engine given back; StartDistribution -> final within 600 ms; no violation of Azahar's rules
//   R1b  no frame of channel 1 without a spectator; a group at once when one comes (5 frames, their lengths, ONE per Pump), then one
//        every 500 ms; none once it has left, none while the host no longer accepts
//   R4   the same sequence at RTT 100 / 300 / 500 (it passes) and 700 (the outcome and the START -> START_ACK time printed: the
//        threshold is annotated, the lobby's graces are not touched)
//   R5   losses: a frame 1..4 of a group (the probe closes with the next group); the first A3 (resent at 400 ms); the final with the
//        notices of its first 500 ms (resent: the client gets it); every final (sent 4 times, the lobby ends at its 2000 ms)
//   R6b  a third console in a game's session with binds of channel 1: what it receives of the announcement with and without a spectator
//   R7   spectator -> goodbye -> client within 100 ms and within 2 s (same MAC) -> goodbye within 3 s: the Auth is answered, the client's
//        only goodbye is not swallowed (D16c), no ghost in GetConnectingClients, the dialogue starts again from the Auth
//   R9   malformed packets from a client (short, size field wrong, unknown type, a host's packet, too long for the buffer, a notice ack
//        without its 9, an ack in a state that does not take it): counted, never acted on, the bind never stuck, the sequence goes on;
//        a client that asks for the content is ejected
//   R12  a full network: a second Azahar searcher gets no answer (timeout after 3 s), no announcement, the game goes on
//   R14  the lobby's START and GO repeated every 200 ms, and the game's BeginGame every 33 ms with new passphrases: A3 does not start
//        again, the finals are not counted again, the passphrase is the first; a GO to a client that has not finished: no final until it has
//   H5   (1.1.4) the host's wait for the children: a client the room lists in the Download Play application at its final is awaited in 9
//        until it is back in the room (or a new lobby voids it); not one that plays the game itself, nor with the wait off
//   +    the game-thread calls of the adapter (Send, Receive, Members, the clock) allocate nothing; a node that leaves frees its dialogue
//   X1   (2026-12-07, step 1 of analysis/dlp-invio-figlio-2026-12-04/PROGETTO.md) the model of Azahar's client WITH the child's content against
//        the model of Azahar's host that sends it (Tests/azahar_dlp_host.hpp: dlp_srvr.cpp:678-707 and 804-837 transcribed): two transcriptions
//        of the same emulator agree. The client counts ceil(transfer_size / 1440) fragments from the announcement, Azahar's host sends up to the
//        CIA's whole length: the fragments past the total are extras the client drops (the danger of copying Azahar, STUDIO 1.3); the CIA put
//        together is the file's first ceil(transfer_size / 1440) x 1440 bytes, byte for byte: Azahar's host reads its fragments from the whole
//        CIA, so the last one the client counts is a whole 1440 and goes past transfer_size into the meta block (found by this test,
//        2026-12-07: STUDIO 1.7's "last fragment of 224 bytes" is what a sender of exactly transfer_size sends, not Azahar's host); the client
//        is 7 and then 9 with the passphrase. Four sizes, synthetic CIAs.
//   X2   the same with a fault of the host (not Azahar's: what the model must show): a fragment skipped (the block's Finish says finished=0 and
//        the download never ends), one sent twice (the indexes move: a wrong CIA installed), one sent to everybody (counted), a second
//        StartDistribution after the first block (the counts start again, the set does not: never installed)
// 1.1.5, steps 4-7 of analysis/dlp-invio-figlio-2026-12-04/PROGETTO.md: OUR host SENDS the child to an Azahar that asks for it (azl/dlp_child_feed.hpp,
// the plugin's side played by Tests/dlp_child_feed_rig.hpp: a synthetic CIA in an image in memory, no Nintendo data):
//   FEED the feed alone, its clock given: which games send, the sizes, the length of every fragment (the last one short: exactly transfer_size
//        bytes), the probes, the window and the barrier, the answers (fit, lost, stale), the labels round the clock, the times (a probe again
//        after 2 s, 30 s of silence, 90 s on the last probe, an installation that answers after 60 s, a feed that stalls, an open that never
//        comes), the plugin's side (open, size, memory, a read that fails, a stop while it opens), the notes; every open closed, every ring back
//   T2   Luigi's host with the feed and the title, an Azahar client that asks for the child: the lobby holds its state 6 while it downloads, the
//        CIA installed is the child's first transfer_size bytes, byte for byte (1, 181, 182, 183, 364 and 365 fragments, 5 MB, about 32 MB, and
//        365 fragments 100 ms away, where the window holds the sender); no fragment twice, none extra, none to everybody, no StartDistribution
//        after the first, never more than 16 in flight, nothing read past transfer_size; then START_ACK, 8, the passphrase, 9
//   T4   two Azahar that ask: one at a time, the second after the first's last answer
//   T4b  (the review of 2026-12-08, F1) three Azahar: the line is oldest first. Two wait while the first downloads, the higher node in line first,
//        and they are sent the child in the order they came (two Azahar cannot tell it from the order of the nodes: the first that asks starts at once)
//   T5   faults: a fragment lost on the way (seen at the block's end: stopped, nothing installed, nothing of the next block sent), the answer to
//        the block's probe lost (asked again with a new label, no fragment again), the plugin's read failing half way, the client leaving,
//        the lobby closed half way (the feed given back), the last answer 5 s late (an installation: asked again, no stop)
//   T6   a group of the announcement went out without the title (before SetTitleBlock): today's ejection
//   T8   every condition that fails gives today's ejection, its count and its H3 guest: no feed, nothing published, a game that does not
//        send, another child, another size, the plugin's open, its memory, a file shorter than the child, an open that never comes
//   T10  (the review of 2026-12-08, R1) HOME on an Old 3DS host in the middle of a send: while the gate of the plugin's threads is closed no
//        fragment and no probe goes (it would wait in the room client's queue the whole HOME and be thrown away as stale at the resume); then
//        the send goes on where it was, the child installed whole, nothing sent twice
//
//   g++ -std=c++17 -O1 -g -Wall -Wextra -Wno-unused-parameter -IIncludes -ITests -pthread -fsanitize=address,undefined
//       Tests/dlp_real_net_test.cpp Sources/azl/dlp_real_net.cpp Sources/azl/dlp_real_wire.cpp dlph_wire.o <the core sources of Tests/run.sh>
#include "dlp_net_rig.hpp"

#include <algorithm>

#include "azahar_dlp_host.hpp"
#include "azahar_dlp_peer.hpp"
#include "azl/dlp_real_net.hpp"
#include "azl/swap_gate.hpp"  // (T10: the gate of the plugin's threads, as an Old 3DS has it)
#include "dlp_child_feed_rig.hpp"

extern "C" const char* __ubsan_default_options() {
    return "halt_on_error=1:print_stacktrace=1";
}

static constexpr u32 kLuigiLow = 0x001D1A00;
static constexpr u64 kLuigiChild = 0x00040001001D1A00ULL;
static constexpr u32 kInvalid = 0xE0A0AC01;

static void Sleep(u32 ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

/// The host: a console, the adapter, the lobby on it.
struct RHost {
    RHost(MockRoom& room, u8 last, const char* name) : con(room, last), net(con.engine.get()), lobby(&net, Player::Cfg(kLuigiLow, last, name)) {}
    UdsEngine& e() {
        return *con.engine;
    }
    const Mac& mac() const {
        return con.mac;
    }
    /// The network thread's turn: the adapter first, then the lobby (as the hub will do it, design D10).
    void Pump() {
        net.Pump();
        lobby.Pump();
    }
    u32 Total() {
        u8 ids[4];
        u32 total = 0xFF;
        lobby.ServerConnectingClients(ids, 4, &total);
        return total;
    }
    u32 ClientExt(u16 node) {
        u32 w = 0;
        return lobby.ServerClientState(node, &w) == 0 ? (w >> 24) : 0xFF;
    }
    Console con;
    RealDlpNet net;
    DlpLobby lobby;
};

/// What the host put on the wire, as DLP packets (the payload of its SecureData frames).
class Wire {
public:
    struct Sent {
        u64 ms;
        u8 channel;
        u16 dest;
        std::vector<u8> p;
    };
    explicit Wire(Console& c) {
        c.sniff = [this](const WifiPacket& w) {
            Sent s;
            if (!Decode(w, &s)) {
                return;
            }
            std::lock_guard<std::mutex> l(m_);
            v_.push_back(std::move(s));
        };
    }
    static bool Decode(const WifiPacket& w, Sent* s) {
        EtherType t;
        SecureDataHeader h;
        if (w.type != WifiPacket::Type::Data || !GetFrameEtherType(w.data, &t) || t != EtherType::SecureData ||
            !ParseSecureDataHeader(w.data, &h) || h.ActualDataSize() > w.data.size()) {
            return false;
        }
        s->ms = platform::NowMs();
        s->channel = h.data_channel;
        s->dest = h.dest_node_id;
        s->p.assign(w.data.end() - h.ActualDataSize(), w.data.end());
        return true;
    }
    /// Packets of `channel` (and of `type` / `idx` if given).
    u32 Count(u8 channel, int type = -1, int idx = -1) {
        std::lock_guard<std::mutex> l(m_);
        u32 n = 0;
        for (const Sent& s : v_) {
            n += s.channel == channel && (type < 0 || (s.p.size() > 12 && s.p[0] == type)) && (idx < 0 || (s.p.size() > 12 && s.p[12] == idx));
        }
        return n;
    }
    std::vector<Sent> All() {
        std::lock_guard<std::mutex> l(m_);
        return v_;
    }
    void Clear() {
        std::lock_guard<std::mutex> l(m_);
        v_.clear();
    }

private:
    std::mutex m_;
    std::vector<Sent> v_;
};

/// The DLP packet a frame carries, for the drop filters: channel, type, index (false = no DLP packet).
static bool DlpOf(const WifiPacket& w, u8* channel, u8* type, u8* idx) {
    Wire::Sent s;
    if (!Wire::Decode(w, &s) || s.p.size() < 16) {
        return false;
    }
    *channel = s.channel;
    *type = s.p[0];
    *idx = s.p[12];
    return true;
}

template <typename F>
static bool PumpUntil(RHost& h, u32 ms, F cond) {
    const u64 end = platform::NowMs() + ms;
    for (;;) {
        h.Pump();
        if (cond()) {
            return true;
        }
        if (platform::NowMs() >= end) {
            return false;
        }
        Sleep(2);
    }
}
/// Runs `f` (a call of the model that blocks) while the host is pumped.
template <typename F>
static void Pumping(RHost& h, F f, u32* max_total = nullptr) {
    std::atomic<bool> done{false};
    std::thread t([&] {
        f();
        done = true;
    });
    while (!done) {
        h.Pump();
        if (max_total) {
            const u32 total = h.Total();
            *max_total = total > *max_total ? total : *max_total;
        }
        Sleep(2);
    }
    t.join();
}

/// Luigi's host up to the state 2 (one client, manual acceptance, channel 6).
static void OpenLuigi(RHost& h, u32 max_clients = 1) {
    CHECK_EQ(h.lobby.ServerInitialize(max_clients, 0, nullptr), 0u);
    CHECK_EQ(h.lobby.ServerStartAccepting(true, 6), 0u);
    CHECK(h.net.Holds());
}

static void Pass(u8 k, u8 out[9]) {
    static const char* hex = "0123456789abcdef";
    for (u32 i = 0; i < 8; ++i) {
        out[i] = static_cast<u8>(hex[(k * 7 + i * 3) & 15]);
    }
    out[8] = 0;
}

/// The model's probe of the host, the host pumped meanwhile; the most GetConnectingClients said during it.
static AzaharDlpClient::Probe ProbeOf(RHost& h, AzaharDlpClient& m, u32* max_total) {
    CHECK(PumpUntil(h, 3000, [&] { return m.Heard(h.mac()); }));
    AzaharDlpClient::Probe pr;
    Pumping(h, [&] { pr = m.ProbeHost(h.mac()); }, max_total);
    return pr;
}

struct Outcome {
    bool authed_before_accept = false;
    bool start_acked = false;
    u32 start_to_ack_ms = 0;  // StartDistribution -> START_ACK in the lobby
    u32 sd_to_final_ms = 0;   // StartDistribution -> the client took the final
    u32 begin_to_9_ms = 0;    // the first BeginGame -> the lobby's 9
    u32 begin_results_ok = 0, begin_results_invalid = 0;
    u32 client_at_ack = 0;     // the client's state when the lobby got the START_ACK (7: it took the StartDistribution)
};

/// Luigi's sequence after the client's join: AcceptClient, StartDistribution, BeginGame every 33 ms while 8. First passphrase = Pass(1).
static Outcome RunGame(RHost& h, AzaharDlpClient& m) {
    Outcome o;
    o.authed_before_accept = PumpUntil(h, 4000, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; });
    CHECK_EQ(h.ClientExt(2), static_cast<u32>(kPeerWaiting));
    CHECK_EQ(h.lobby.ServerAcceptClient(2), 0u);
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    const u64 t_sd = platform::NowMs();
    o.start_acked = PumpUntil(h, 3000, [&] {
        return h.ClientExt(2) == kPeerDistributed || h.lobby.server_state() != kSrvDistributing;
    }) && h.ClientExt(2) == kPeerDistributed;
    o.start_to_ack_ms = static_cast<u32>(platform::NowMs() - t_sd);
    o.client_at_ack = m.state();
    CHECK(PumpUntil(h, 3000, [&] { return h.lobby.server_state() == kSrvPassphrase; }));
    // the game: BeginGame every 33 ms with a new passphrase while the state is 8
    const u64 t_begin = platform::NowMs();
    u64 next = t_begin;
    for (u8 k = 1; h.lobby.server_state() == kSrvPassphrase && platform::NowMs() - t_begin < 4000;) {
        if (platform::NowMs() >= next) {
            u8 nine[9];
            Pass(k++, nine);
            const u32 r = h.lobby.ServerSendPassphrase(nine);
            o.begin_results_ok += r == 0;
            o.begin_results_invalid += r == kInvalid;
            next += 33;
        }
        h.Pump();
        Sleep(2);
    }
    o.begin_to_9_ms = static_cast<u32>(platform::NowMs() - t_begin);
    const u64 fin = m.first_ms(6, 1);
    o.sd_to_final_ms = fin >= t_sd ? static_cast<u32>(fin - t_sd) : 0xFFFFFFFFu;
    return o;
}

static void CheckModel(AzaharDlpClient& m) {
    for (const std::string& v : m.violations()) {
        std::printf("   model violation: %s\n", v.c_str());
    }
    CHECK(m.violations().empty());
    CHECK(!m.session_broken);
}

// ---------------------------------------------------------------------------------------------------------------------

static void R1_Sequence(u32 rtt, bool must_pass) {
    std::printf("R1/R4: Luigi's host and an Azahar client, RTT %u ms\n", rtt);
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    AzaharDlpClient m(room, 2, "Azahar");
    m.rtt_ms = rtt;
    Wire wire(h.con);
    Ticker ticker({&h.e(), &m.e()});
    OpenLuigi(h);
    u32 max_total = 0;
    const AzaharDlpClient::Probe pr = ProbeOf(h, m, &max_total);
    CHECK(pr.connected);
    CHECK(pr.all);
    CHECK(!pr.ignored);
    CHECK(pr.ms_to_all <= 1000);
    CHECK_EQ(pr.child_tid, kLuigiChild);
    CHECK_EQ(pr.max_nodes, 2u);
    CHECK_EQ(Str(pr.name), std::string("Host"));
    CHECK_EQ(max_total, 0u);  // (a spectator is never in GetConnectingClients: NETCODE point 3)
    CHECK(PumpUntil(h, 1000, [&] { return h.e().SpectatorCount() == 0; }));
    CHECK_EQ(h.Total(), 0u);
    std::printf("   probe: 5/5 in %u ms from the bind, %u frames taken\n", pr.ms_to_all, m.probe_frames.load());
    // the announcement stops with the spectator
    const u32 ann = h.net.counters().announce;
    PumpUntil(h, 700, [] { return false; });
    CHECK_EQ(h.net.counters().announce, ann);
    // the session
    bool joined = false;
    Pumping(h, [&] { joined = m.StartSession(h.mac()); });
    CHECK(joined);
    CHECK_EQ(m.state(), AzaharDlpClient::kJoined);
    CHECK(PumpUntil(h, 2000, [&] { return h.Total() == 1; }));
    const Outcome o = RunGame(h, m);
    std::printf("   START -> START_ACK %u ms, StartDistribution -> final %u ms, BeginGame -> 9 %u ms; BeginGame answered 0 x%u, invalid x%u\n",
                o.start_to_ack_ms, o.sd_to_final_ms, o.begin_to_9_ms, o.begin_results_ok, o.begin_results_invalid);
    CHECK(o.authed_before_accept);
    CHECK(!o.start_acked || o.client_at_ack == AzaharDlpClient::kWaitingForServerReady);
    CHECK_EQ(o.begin_results_ok, 1u);
    CHECK_EQ(h.lobby.server_state(), static_cast<u32>(kSrvComplete));
    CHECK_EQ(h.Total(), 0u);  // (in 9 the game wants GetConnectingClients at 0 before it ends the hosting: NETCODE point 6)
    CHECK(!h.net.Holds());
    CHECK(!h.e().initialized());
    if (must_pass) {
        CHECK(o.start_acked);
        CHECK(o.begin_to_9_ms <= 2100);
        CHECK(PumpUntil(h, 1000, [&] { return m.state() == AzaharDlpClient::kComplete; }));
        u8 first[9];
        Pass(1, first);
        CHECK(m.passphrase() == std::vector<u8>(first, first + 9));
        if (rtt == 0) {
            CHECK(o.sd_to_final_ms <= 600);
            CHECK(o.begin_to_9_ms <= 600);  // (the GO_ACK came: the lobby did not wait for its grace)
        }
    } else {
        std::printf("   RTT %u: %s (the START grace is %u ms)\n", rtt,
                    o.start_acked ? "the client made it" : "the client was expelled at the START grace, as with the dialect", DlpLobby::kStartGraceMs);
        if (!o.start_acked) {
            CHECK(m.state() != AzaharDlpClient::kComplete);
        }
    }
    // the client's own packets were all what it answers; our host's all the right lengths
    for (const Wire::Sent& s : wire.All()) {
        if (s.channel == 2) {
            const dlp_real::Packet p = dlp_real::ParseFromHost(s.p.data(), s.p.size());
            CHECK(p.kind != dlp_real::Kind::None);
        }
    }
    CHECK_EQ(h.net.counters().bad, 0u);
    m.StopSession();
    CheckModel(m);
    CHECK_RULES();
}

/// H5 (1.1.4): the host's wait for the children. One Azahar client through Luigi's sequence to the lobby's 9, the room's lists given by hand:
/// `wait` the adapter's switch (MakeRealDlpHub), `in_dlplay` whether the room lists the client in the Download Play application at its final.
/// Then, by `after`: 0 the client leaves the room and comes back (its child), 1 the lobby starts again (HostOpen voids the wait), 2 nothing.
static void H5_One(bool wait, bool in_dlplay, int after) {
    std::printf("H5: the wait %s, the client %s the Download Play application, %s\n", wait ? "on" : "off", in_dlplay ? "in" : "not in",
                after == 0 ? "it leaves the room and comes back" : after == 1 ? "a new lobby" : "nothing more");
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    AzaharDlpClient m(room, 2, "Azahar");
    Ticker ticker({&h.e(), &m.e()});
    CHECK(!h.net.child_wait_on());  // (an adapter nobody told does not wait)
    h.net.SetChildWait(wait);
    CHECK_EQ(h.net.child_wait_on(), wait);
    h.e().OnRoomMembers({h.mac(), m.mac()});
    h.e().SetDownloadPlayMembers(in_dlplay ? std::vector<Mac>{m.mac()} : std::vector<Mac>{});
    OpenLuigi(h);
    u32 max_total = 0;
    const AzaharDlpClient::Probe pr = ProbeOf(h, m, &max_total);
    CHECK(pr.all);
    bool joined = false;
    Pumping(h, [&] { joined = m.StartSession(h.mac()); });
    CHECK(joined);
    CHECK(PumpUntil(h, 2000, [&] { return h.Total() == 1; }));
    CHECK_EQ(h.net.ChildrenAwaited(), 0u);  // (nothing before the final)
    const Outcome o = RunGame(h, m);
    CHECK_EQ(o.begin_results_ok, 1u);
    CHECK_EQ(h.lobby.server_state(), static_cast<u32>(kSrvComplete));
    CHECK(!h.net.Holds());  // (the Download Play's network is gone whatever the wait)
    const bool waits = wait && in_dlplay;
    CHECK_EQ(h.net.ChildrenAwaited(), waits ? 0x01u : 0u);
    CHECK_EQ(h.Total(), waits ? 1u : 0u);  // (state 9: the game waits for 0)
    CHECK_EQ(h.ClientExt(2), waits ? 0x09u : 0xFFu);
    dlp_real::ChildWait::End end = {};
    CHECK(!h.net.TakeChildWaitEnd(&end));
    if (!waits) {
        PumpUntil(h, 300, [] { return false; });
        CHECK_EQ(h.Total(), 0u);
        CHECK(!h.net.TakeChildWaitEnd(&end));
    } else if (after == 0) {
        const u64 t9 = platform::NowMs();
        h.e().OnRoomMembers({h.mac()});  // its Download Play application ends: out of the room
        PumpUntil(h, 400, [] { return false; });
        CHECK_EQ(h.Total(), 1u);
        h.e().OnRoomMembers({h.mac(), m.mac()});  // the child is in the room
        CHECK(PumpUntil(h, 1000, [&] { return h.Total() == 0; }));
        const u32 waited = static_cast<u32>(platform::NowMs() - t9);
        CHECK(waited < 2000);  // (nobody else to wait for: the end with the one back)
        CHECK_EQ(h.net.ChildrenAwaited(), 0u);
        CHECK(h.net.TakeChildWaitEnd(&end));
        CHECK_EQ(end.back, 1u);
        CHECK_EQ(end.stayed, 0u);
        CHECK_EQ(end.missing, 0u);
        CHECK(end.waited_ms >= 400 && end.waited_ms < 2000);
        CHECK(!h.net.TakeChildWaitEnd(&end));  // (once)
        std::printf("   state 9 with the client awaited, out of the room and back: the end after %u ms\n", static_cast<unsigned>(end.waited_ms));
    } else if (after == 1) {
        CHECK_EQ(h.lobby.ServerFinalize(), 0u);
        CHECK_EQ(h.net.ChildrenAwaited(), 0x01u);  // (Finalize alone: the adapter still counts, the lobby in 0 does not ask)
        OpenLuigi(h);                              // HostOpen: the wait of the last lobby is void
        CHECK_EQ(h.net.ChildrenAwaited(), 0u);
        CHECK_EQ(h.Total(), 0u);
        PumpUntil(h, 300, [] { return false; });
        CHECK(!h.net.TakeChildWaitEnd(&end));
        CHECK_EQ(h.lobby.ServerFinalize(), 0u);
    }
    CHECK_EQ(h.net.counters().bad, 0u);
    m.StopSession();
    CheckModel(m);
    CHECK_RULES();
}

static void H5_Wait() {
    H5_One(true, true, 0);
    H5_One(true, true, 1);
    H5_One(true, false, 2);   // a guest that plays the game itself (Luigi's Mansion, Mario Kart 7 with their copies): never waited for
    H5_One(false, true, 2);   // the wait off: as before
}

static void R1b_Announcement() {
    std::printf("R1b: the announcement only with a spectator\n");
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    Console spec(room, 3), spec2(room, 4);
    Wire wire(h.con);
    Ticker ticker({&h.e(), spec.engine.get(), spec2.engine.get()});
    OpenLuigi(h);
    PumpUntil(h, 1200, [] { return false; });
    CHECK_EQ(wire.Count(1), 0u);
    CHECK_EQ(h.net.counters().announce, 0u);
    // a spectator: a group at once, ONE frame per Pump
    u16 name[kNameUnits] = {'S', 'p'};
    CHECK_EQ(spec.engine->InitializeForLobby(0x5E, name), 0u);
    // (review of 1.1.3: the host may count the spectator and send the group's first frame inside the wait below, before t_in is read:
    // the first group is checked between the connect and 100 ms after the wait, never as an unsigned difference that wraps)
    const u64 t_conn = platform::NowMs();
    CHECK_EQ(spec.engine->ConnectBeginDlp(h.mac(), 11, ConnectionType::Spectator), 0u);
    CHECK(PumpUntil(h, 3000, [&] { return spec.engine->ConnectPoll() == 1; }));
    const u64 t_in = platform::NowMs();
    u32 most_per_pump = 0;
    const u64 end = t_in + 1700;
    while (platform::NowMs() < end) {
        const u32 before = h.net.counters().announce;
        h.Pump();
        const u32 d = h.net.counters().announce - before;
        most_per_pump = d > most_per_pump ? d : most_per_pump;
        Sleep(RealDlpNet::kPumpMs + 1);
    }
    CHECK_EQ(most_per_pump, 1u);
    const std::vector<Wire::Sent> all = wire.All();
    std::vector<u64> groups;
    u32 frames = 0;
    for (const Wire::Sent& s : all) {
        if (s.channel != 1) {
            continue;
        }
        ++frames;
        CHECK_EQ(s.dest, 0xFFFFu);
        const dlp_real::Packet p = dlp_real::ParseAnnounce(s.p.data(), s.p.size());
        CHECK(p.kind == dlp_real::Kind::Announce);
        if (p.index == 0) {
            groups.push_back(s.ms);
            CHECK_EQ(dlp_real::AnnounceChildTid(s.p.data()), kLuigiChild);
            CHECK_EQ(dlp_real::AnnounceMaxNodes(s.p.data()), 2u);
        }
    }
    std::printf("   %zu groups (%u frames) in 1.7 s; the first %lld ms after the spectator came\n", groups.size(), frames,
                groups.empty() ? 0LL : static_cast<long long>(groups[0]) - static_cast<long long>(t_in));
    CHECK(!groups.empty() && groups[0] >= t_conn && groups[0] <= t_in + 100);
    CHECK(groups.size() >= 3 && groups.size() <= 5);
    for (std::size_t i = 1; i < groups.size(); ++i) {
        CHECK(groups[i] - groups[i - 1] >= 480 && groups[i] - groups[i - 1] <= 600);
    }
    // the 5 frames of a group in order, with their lengths
    u32 order = 0;
    bool lengths = true;
    for (const Wire::Sent& s : all) {
        if (s.channel == 1) {
            static const std::size_t len[5] = {768, 1448, 1448, 1448, 1464};
            lengths = lengths && s.p.size() > 12 && s.p[12] == order % 5 && s.p.size() == len[order % 5];
            ++order;
        }
    }
    CHECK(lengths);
    // a second spectator right after a group began: its group follows the one under way, not the next period
    CHECK(PumpUntil(h, 700, [&] { return h.net.counters().announce % 5 == 1; }));  // (frame 0 of a group just went)
    u16 name2[kNameUnits] = {'S', 'q'};
    CHECK_EQ(spec2.engine->InitializeForLobby(0x5F, name2), 0u);
    CHECK_EQ(spec2.engine->ConnectBeginDlp(h.mac(), 11, ConnectionType::Spectator), 0u);
    CHECK(PumpUntil(h, 3000, [&] { return spec2.engine->ConnectPoll() == 1; }));
    const u64 t_in2 = platform::NowMs();
    const u32 zeros = wire.Count(1, 1, 0);
    CHECK(PumpUntil(h, 250, [&] { return wire.Count(1, 1, 0) > zeros; }));
    std::printf("   a second spectator: a group %u ms after it came\n", static_cast<u32>(platform::NowMs() - t_in2));
    CHECK_EQ(spec2.engine->DisconnectNetwork(), 0u);
    CHECK(PumpUntil(h, 1000, [&] { return h.e().SpectatorCount() == 1; }));
    spec2.engine->Shutdown();
    // it leaves: no more
    CHECK_EQ(spec.engine->DisconnectNetwork(), 0u);
    CHECK(PumpUntil(h, 1000, [&] { return h.e().SpectatorCount() == 0; }));
    PumpUntil(h, 50, [] { return false; });
    const u32 after = wire.Count(1);
    PumpUntil(h, 900, [] { return false; });
    CHECK_EQ(wire.Count(1), after);
    // a spectator while the host no longer accepts (HostUpdate, accepting 0): it is let in - Azahar's host never closes, and an Azahar
    // searcher refused would wait 3 s inside its emulation and ask again (review of 1.1.3, protocol point 2) - but it reads nothing;
    // a client is refused (the beacon's attribute 0x2)
    const u32 ann_closed = h.net.counters().announce;
    CHECK_EQ(h.lobby.ServerEndAccepting(), 0u);
    CHECK_EQ(spec.engine->ConnectBeginDlp(h.mac(), 11, ConnectionType::Spectator), 0u);
    CHECK(PumpUntil(h, 3000, [&] { return spec.engine->ConnectPoll() == 1; }));
    CHECK(PumpUntil(h, 1000, [&] { return h.e().SpectatorCount() == 1; }));
    PumpUntil(h, 900, [] { return false; });
    CHECK_EQ(wire.Count(1), after);
    CHECK_EQ(h.net.counters().announce, ann_closed);
    CHECK_EQ(spec2.engine->InitializeForLobby(0x5F, name2), 0u);
    CHECK_EQ(spec2.engine->ConnectBeginDlp(h.mac(), 11, ConnectionType::Client), 0u);
    bool ever_in = false;  // (the engine refuses it: never a node, not even one the lobby would throw out a Pump later)
    PumpUntil(h, 700, [&] {
        u16 me = 0, mask = 0;
        h.e().NodeSnapshot(&me, &mask);
        ever_in = ever_in || (mask & 2u) != 0 || spec2.engine->ConnectPoll() == 1;
        return false;
    });
    CHECK(!ever_in);
    CHECK(spec2.engine->ConnectPoll() != 1);
    CHECK_EQ(h.Total(), 0u);
    spec2.engine->Shutdown();
    // accepting again (HostUpdate, accepting 1): the spectator still in gets a group at once
    CHECK_EQ(h.lobby.ServerStartAccepting(true, 6), 0u);
    CHECK(PumpUntil(h, 150, [&] { return wire.Count(1, 1, 0) > 0 && wire.Count(1) > after; }));
    spec.engine->Shutdown();
    h.lobby.ServerFinalize();
    CHECK(!h.net.Holds());
    CHECK_RULES();
}

/// R5: frames lost on the way to the model.
static void R5_Losses() {
    std::printf("R5: losses (a frame of a group, the first A3, the first final and its notices, every final)\n");
    for (u8 lost_idx = 1; lost_idx <= 4; ++lost_idx) {
        g_rules.Reset();
        MockRoom room;
        RHost h(room, 1, "Host");
        AzaharDlpClient m(room, 2, "Azahar");
        std::atomic<bool> dropped{false};
        m.con.drop = [&](const WifiPacket& w) {
            u8 ch, type, idx;
            if (!dropped && DlpOf(w, &ch, &type, &idx) && ch == 1 && idx == lost_idx) {
                dropped = true;
                return true;
            }
            return false;
        };
        Ticker ticker({&h.e(), &m.e()});
        OpenLuigi(h);
        u32 max_total = 0;
        const AzaharDlpClient::Probe pr = ProbeOf(h, m, &max_total);
        CHECK(dropped);
        CHECK(pr.all);
        CHECK(pr.ms_to_all >= 300 && pr.ms_to_all <= 1000);  // (with the next group)
        std::printf("   frame %u lost: 5/5 in %u ms\n", lost_idx, pr.ms_to_all);
        h.lobby.ServerFinalize();
        CheckModel(m);
        CHECK_RULES();
    }
    // the first A3; the first final with the notices of its first 500 ms; every final; the first Auth; the first Finish
    for (int c = 0; c < 5; ++c) {
        g_rules.Reset();
        MockRoom room;
        RHost h(room, 1, "Host");
        AzaharDlpClient m(room, 2, "Azahar");
        std::atomic<u64> first_final{0};
        std::atomic<u32> dropped{0};
        m.con.drop = [&](const WifiPacket& w) {
            u8 ch, type, idx;
            if (!DlpOf(w, &ch, &type, &idx) || ch != 2) {
                return false;
            }
            bool d = false;
            if (c == 0) {
                d = type == 3 && dropped == 0;
            } else if (c == 1 && type == 6) {
                if (idx == 1 && first_final == 0) {
                    first_final = platform::NowMs();
                }
                d = first_final != 0 && platform::NowMs() - first_final < 450;
            } else if (c == 2) {
                d = type == 6;
            } else if (c == 3) {
                d = type == 2 && dropped == 0;
            } else if (c == 4) {
                d = type == 5 && dropped == 0;
            }
            dropped += d ? 1 : 0;
            return d;
        };
        Ticker ticker({&h.e(), &m.e()});
        OpenLuigi(h);
        u32 max_total = 0;
        CHECK(ProbeOf(h, m, &max_total).all);
        bool joined = false;
        Pumping(h, [&] { joined = m.StartSession(h.mac()); });
        CHECK(joined);
        const Outcome o = RunGame(h, m);
        CHECK(dropped > 0);
        CHECK_EQ(h.lobby.server_state(), static_cast<u32>(kSrvComplete));
        if (c == 0) {
            CHECK(o.start_acked);
            CHECK(h.net.counters().dist >= 2);
            CHECK(PumpUntil(h, 1000, [&] { return m.state() == AzaharDlpClient::kComplete; }));
            std::printf("   first A3 lost: START_ACK after %u ms, %u A3 sent\n", o.start_to_ack_ms, h.net.counters().dist);
        } else if (c == 1) {
            CHECK(PumpUntil(h, 1000, [&] { return m.state() == AzaharDlpClient::kComplete; }));
            CHECK(h.net.counters().final >= 2);
            std::printf("   first final lost (with %u packets): the client completed, %u finals sent, 9 after %u ms\n", dropped.load(),
                        h.net.counters().final, o.begin_to_9_ms);
        } else if (c >= 3) {
            CHECK(o.authed_before_accept);
            CHECK(o.start_acked);
            CHECK(PumpUntil(h, 1000, [&] { return m.state() == AzaharDlpClient::kComplete; }));
            if (c == 3) {
                CHECK(h.net.counters().auth >= 2);
            } else {
                CHECK(h.net.counters().finish >= 2);
            }
            std::printf("   first %s lost: %u sent, START_ACK after %u ms\n", c == 3 ? "Auth" : "Finish",
                        c == 3 ? h.net.counters().auth : h.net.counters().finish, o.start_to_ack_ms);
        } else {
            CHECK_EQ(h.net.counters().final, RealDlpNet::kFinalTries);
            CHECK(o.begin_to_9_ms >= DlpLobby::kGoGraceMs && o.begin_to_9_ms <= DlpLobby::kGoGraceMs + 300);
            CHECK(m.state() != AzaharDlpClient::kComplete);  // (documented: the client stays in 7 until its game gives up)
            std::printf("   every final lost: %u finals sent, the lobby 9 at its grace (%u ms), the client in %u\n",
                        h.net.counters().final, o.begin_to_9_ms, m.state());
        }
        m.StopSession();
        CheckModel(m);
        CHECK_RULES();
    }
}

/// R6b: a game's session in the same room, with binds of channel 1.
static void R6b_ThirdConsole() {
    std::printf("R6b: a game's session in the room hears the announcement only while a spectator is in\n");
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    AzaharDlpClient m(room, 2, "Azahar");
    Console gh(room, 5), gc(room, 6);
    Ticker ticker({&h.e(), &m.e(), gh.engine.get(), gc.engine.get()});
    u32 ev = 0;
    CHECK_EQ(gh.engine->Initialize(MakeNode(0xB1, "GameHost", 0), kTestSharedMemory, kTestVersion, &ev), 0u);
    NetworkInfo ni = MakeNetworkInfo(2, 0);
    ni.channel = 6;
    CHECK_EQ(gh.engine->BeginHostingNetwork(reinterpret_cast<const u8*>(&ni), sizeof(ni)), 0u);
    CHECK_EQ(gc.engine->Initialize(MakeNode(0xB2, "GameGst", 0), kTestSharedMemory, kTestVersion, &ev), 0u);
    u8 info[0x3C] = {};
    std::memcpy(info, gh.mac.data(), 6);
    info[6] = 6;
    CHECK_EQ(gc.engine->ConnectBegin(info, sizeof(info), 1), 0u);
    CHECK(WaitFor(3000, [&] { return gc.engine->ConnectPoll() == 1; }));
    CHECK_EQ(gc.engine->Bind(7, 0x2000, 1, 1, &ev), 0u);       // (the game's own host is node 1 too)
    CHECK_EQ(gc.engine->Bind(8, 0x2000, 1, 0xFFFF, &ev), 0u);  // (and from anybody)
    CHECK_EQ(gh.engine->Bind(7, 0x2000, 1, 0xFFFF, &ev), 0u);
    auto drain = [&](Console& c, u32 bind) {
        u32 frames = 0;
        std::vector<u8> buf(0x800);
        for (;;) {
            u32 n = 0;
            u16 src = 0;
            if (c.engine->PullPacket(bind, 0x800, buf.data(), 0x800, &n, &src) != 0 || n == 0) {
                return frames;
            }
            ++frames;
        }
    };
    OpenLuigi(h);
    PumpUntil(h, 1200, [] { return false; });
    CHECK_EQ(drain(gc, 7) + drain(gc, 8) + drain(gh, 7), 0u);
    u32 max_total = 0;
    CHECK(ProbeOf(h, m, &max_total).all);
    const u32 c7 = drain(gc, 7), c8 = drain(gc, 8), h7 = drain(gh, 7);
    std::printf("   during one probe (%u frames of the announcement sent): the game's client took %u (bind from node 1) + %u (from anybody), "
                "the game's host %u\n",
                h.net.counters().announce, c7, c8, h7);
    CHECK_EQ(h7, 0u);  // (a host drops the frames of other networks)
    PumpUntil(h, 1200, [] { return false; });
    CHECK_EQ(drain(gc, 7) + drain(gc, 8) + drain(gh, 7), 0u);
    h.lobby.ServerFinalize();
    gc.engine->Shutdown();
    gh.engine->Shutdown();
    CheckModel(m);
    CHECK_RULES();
}

/// R7: spectator -> goodbye -> client (same MAC) within `gap_ms` -> goodbye within 3 s.
static void R7_Rejoin(u32 gap_ms) {
    std::printf("R7: spectator, goodbye, client after %u ms, goodbye\n", gap_ms);
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    AzaharDlpClient m(room, 2, "Azahar");
    Ticker ticker({&h.e(), &m.e()});
    OpenLuigi(h);
    u32 max_total = 0;
    CHECK(ProbeOf(h, m, &max_total).all);
    PumpUntil(h, gap_ms, [] { return false; });
    bool joined = false;
    Pumping(h, [&] { joined = m.StartSession(h.mac()); });
    CHECK(joined);
    CHECK(PumpUntil(h, 1500, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; }));  // (the Auth is answered)
    CHECK_EQ(h.Total(), 1u);
    PumpUntil(h, 800, [] { return false; });
    m.StopSession();  // (one Deauthentication)
    CHECK(PumpUntil(h, 1500, [&] { return h.Total() == 0; }));  // (not swallowed: no ghost)
    CHECK_EQ(h.net.PeerState(2), RealDlpNet::kFree);
    u16 me = 0, mask = 0;
    h.e().NodeSnapshot(&me, &mask);
    CHECK_EQ(mask, 1u);
    // it comes back: the dialogue starts from the Auth
    Pumping(h, [&] { joined = m.StartSession(h.mac()); });
    CHECK(joined);
    const u32 auths = h.net.counters().auth;
    CHECK(PumpUntil(h, 1500, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; }));
    CHECK(h.net.counters().auth > auths);
    // the game puts it out (DisconnectClient): its dialogue ends at once, then the node goes
    CHECK_EQ(h.lobby.ServerDisconnectClient(2), 0u);
    CHECK_EQ(h.net.PeerState(2), RealDlpNet::kEjected);
    CHECK(PumpUntil(h, 1500, [&] { return h.Total() == 0 && h.net.PeerState(2) == RealDlpNet::kFree; }));
    m.StopSession();
    h.lobby.ServerFinalize();
    CheckModel(m);
    CHECK_RULES();
}

/// R9: what a client may send that is not what the host takes.
static void R9_Malformed() {
    std::printf("R9: malformed packets from a client, and a client that wants the content\n");
    {
        g_rules.Reset();
        MockRoom room;
        RHost h(room, 1, "Host");
        AzaharDlpClient m(room, 2, "Azahar");
        Ticker ticker({&h.e(), &m.e()});
        OpenLuigi(h);
        u32 max_total = 0;
        CHECK(ProbeOf(h, m, &max_total).all);
        bool joined = false;
        Pumping(h, [&] { joined = m.StartSession(h.mac()); });
        CHECK(joined);
        CHECK(PumpUntil(h, 1500, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; }));
        auto raw = [&](std::vector<u8> p) { CHECK_EQ(m.e().SendTo(1, 2, static_cast<u32>(p.size()), 0, p.data(), p.size()), 0u); };
        auto hdr = [](u8 type, u32 len, u8 idx) {
            std::vector<u8> p(len, 0);
            p[0] = type;
            p[1] = 2;
            if (len >= 16) {
                p[4] = static_cast<u8>(len >> 8);
                p[5] = static_cast<u8>(len);
                p[6] = 2;
                p[12] = idx;
            }
            return p;
        };
        std::vector<u8> wrong_size = hdr(2, 0x18, 0);
        wrong_size[5] = 0x19;
        std::vector<u8> no_nine = hdr(6, 0x18, 0);
        no_nine[0x10] = 1;  // (+0x14 is not 9)
        std::vector<u8> huge = hdr(2, 1478, 0);
        const u16 bad0 = h.net.counters().bad, ign0 = h.net.counters().ignored;
        raw(std::vector<u8>(10, 0x02));  // shorter than the header
        raw(wrong_size);                 // the size field is not the length
        raw(hdr(9, 0x18, 0));            // unknown type
        raw(hdr(2, 0x14, 1));            // an Auth (a host's packet) from a client
        raw(huge);                       // longer than the adapter's buffer: taken out cut, refused
        raw(no_nine);                    // a notice ack without its 9
        std::vector<u8> ack = hdr(2, 0x18, 0);
        ack[0x10] = 1;
        raw(ack);                        // a second AuthAck: a well-formed late copy
        std::vector<u8> nine = hdr(6, 0x18, 0);
        nine[0x10] = 1;
        nine[0x14] = 9;
        raw(nine);                       // a notice ack before any final: well-formed, out of its state
        std::vector<u8> fin_content = hdr(5, 0x1C, 0);
        fin_content[0x10] = 1;
        fin_content[0x15] = 1;
        raw(fin_content);                // a Finish ack (still downloading) before any Finish
        PumpUntil(h, 300, [] { return false; });
        std::printf("   refused %u, ignored %u\n", h.net.counters().bad - bad0, h.net.counters().ignored - ign0);
        CHECK_EQ(h.net.counters().bad - bad0, 6u);
        CHECK_EQ(h.net.counters().ignored - ign0, 3u);
        CHECK_EQ(h.net.PeerState(2), RealDlpNet::kAuthed);
        u8 from = 0, msg[16];
        u32 size = 0;
        CHECK(!h.net.Receive(&from, msg, sizeof(msg), &size));  // (no ack earned)
        // the bind is not stuck: the sequence goes on to the end
        const Outcome o = RunGame(h, m);
        CHECK(o.start_acked);
        CHECK_EQ(h.lobby.server_state(), static_cast<u32>(kSrvComplete));
        CHECK(PumpUntil(h, 1000, [&] { return m.state() == AzaharDlpClient::kComplete; }));
        m.StopSession();
        CheckModel(m);
        CHECK_RULES();
    }
    {
        g_rules.Reset();
        MockRoom room;
        RHost h(room, 1, "Host");
        AzaharDlpClient m(room, 2, "Azahar");
        m.want_content = true;
        Ticker ticker({&h.e(), &m.e()});
        OpenLuigi(h);
        u32 max_total = 0;
        CHECK(ProbeOf(h, m, &max_total).all);
        bool joined = false;
        Pumping(h, [&] { joined = m.StartSession(h.mac()); });
        CHECK(joined);
        const Outcome o = RunGame(h, m);
        CHECK(!o.start_acked);
        CHECK_EQ(h.net.counters().content, 1u);
        CHECK_EQ(h.lobby.server_state(), static_cast<u32>(kSrvComplete));
        CHECK(m.e().status() != NetworkStatus::ConnectedAsClient);  // (ejected)
        std::printf("   a client that wants the content: ejected, the lobby 9 after %u ms of BeginGame\n", o.begin_to_9_ms);
        m.StopSession();
        CheckModel(m);
        CHECK_RULES();
    }
    {
        // a Finish ack that says "still downloading", while the host waits for it: no START_ACK; the right one then goes on
        g_rules.Reset();
        MockRoom room;
        RHost h(room, 1, "Host");
        AzaharDlpClient m(room, 2, "Azahar");
        m.answer_finish = false;
        Ticker ticker({&h.e(), &m.e()});
        OpenLuigi(h);
        bool joined = false;
        Pumping(h, [&] { joined = m.StartSession(h.mac()); });
        CHECK(joined);
        CHECK(PumpUntil(h, 1500, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; }));
        CHECK_EQ(h.lobby.ServerAcceptClient(2), 0u);
        CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
        CHECK(PumpUntil(h, 800, [&] { return h.net.PeerState(2) == RealDlpNet::kFinWait; }));
        std::vector<u8> a6(0x1C, 0);
        a6[0] = 5;
        a6[1] = 2;
        a6[5] = 0x1C;
        a6[6] = 2;
        a6[0x10] = 1;
        a6[0x14] = 1;
        a6[0x15] = 1;  // needs_content
        CHECK_EQ(m.e().SendTo(1, 2, 0x1C, 0, a6.data(), a6.size()), 0u);
        PumpUntil(h, 150, [] { return false; });
        CHECK_EQ(h.net.PeerState(2), RealDlpNet::kFinWait);
        CHECK_EQ(h.ClientExt(2), static_cast<u32>(kPeerStarting));
        m.answer_finish = true;
        CHECK(PumpUntil(h, 1000, [&] { return h.ClientExt(2) == kPeerDistributed; }));
        h.lobby.ServerFinalize();
        m.StopSession();
        CheckModel(m);
        CHECK_RULES();
    }
}

/// R12: the network is full; a second Azahar searcher.
static void R12_Full() {
    std::printf("R12: a second searcher when the network is full\n");
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    AzaharDlpClient a(room, 2, "AzaharA"), b(room, 3, "AzaharB");
    Ticker ticker({&h.e(), &a.e(), &b.e()});
    OpenLuigi(h);
    u32 max_total = 0;
    CHECK(ProbeOf(h, a, &max_total).all);
    bool joined = false;
    Pumping(h, [&] { joined = a.StartSession(h.mac()); });
    CHECK(joined);
    CHECK(PumpUntil(h, 1500, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; }));
    const u32 ann = h.net.counters().announce;
    const AzaharDlpClient::Probe pb = ProbeOf(h, b, &max_total);
    CHECK(!pb.connected);
    CHECK_EQ(b.timeouts.load(), 1u);
    CHECK_EQ(h.net.counters().announce, ann);
    CHECK_EQ(max_total, 1u);
    const Outcome o = RunGame(h, a);
    CHECK(o.start_acked);
    CHECK(PumpUntil(h, 1000, [&] { return a.state() == AzaharDlpClient::kComplete; }));
    a.StopSession();
    CheckModel(a);
    CheckModel(b);
    CHECK_RULES();
}

/// R14: the lobby's resends and the game's BeginGame storm.
static void R14_Idempotent() {
    std::printf("R14: START and GO repeated, BeginGame every 33 ms with new passphrases\n");
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    AzaharDlpClient m(room, 2, "Azahar");
    m.answer_dist = false;
    Ticker ticker({&h.e(), &m.e()});
    OpenLuigi(h);
    u32 max_total = 0;
    CHECK(ProbeOf(h, m, &max_total).all);
    bool joined = false;
    Pumping(h, [&] { joined = m.StartSession(h.mac()); });
    CHECK(joined);
    CHECK(PumpUntil(h, 1500, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; }));
    CHECK_EQ(h.lobby.ServerAcceptClient(2), 0u);
    // a GO before the client is ready: kept, no final yet
    static const u8 kStart[2] = {1, 0};
    u8 go[11] = {3, 9};
    Pass(40, go + 2);
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    const u64 t_sd = platform::NowMs();
    CHECK(PumpUntil(h, 200, [&] { return h.net.PeerState(2) == RealDlpNet::kDistWait; }));
    {
        CountNews news;  // (the game-thread calls allocate nothing)
        for (int i = 0; i < 20; ++i) {
            CHECK(h.net.Send(2, kStart, 2));
        }
        CHECK(h.net.Send(2, go, sizeof(go)));
        u8 from = 0, msg[16];
        u32 size = 0;
        CHECK(!h.net.Receive(&from, msg, sizeof(msg), &size));
        u8 nodes[kMaxPlayers];
        CHECK_EQ(h.net.Members(nodes), 2u);
        (void)h.net.NowMs();
        (void)h.net.NowTicks();
        CHECK_EQ(news.count(), 0u);
    }
    PumpUntil(h, 1100 - static_cast<u32>(platform::NowMs() - t_sd), [] { return false; });
    const u32 dist = h.net.counters().dist;
    std::printf("   1.1 s of the lobby's START every 200 ms: %u A3 (the adapter's own 400 ms)\n", dist);
    CHECK_EQ(dist, 3u);
    CHECK_EQ(h.net.counters().final, 0u);
    m.answer_dist = true;
    CHECK(PumpUntil(h, 1500, [&] { return h.ClientExt(2) == kPeerDistributed || h.lobby.server_state() != kSrvDistributing; }));
    CHECK_EQ(h.ClientExt(2), static_cast<u32>(kPeerDistributed));
    CHECK(PumpUntil(h, 500, [&] { return h.lobby.server_state() == kSrvPassphrase; }));
    // the adapter's first passphrase is the GO given above (40): the lobby's own is refused by the adapter, and the game's are refused by the lobby
    m.answer_notice = false;  // (so that the finals are all resent: their count must not start again)
    const u64 t_begin = platform::NowMs();
    u64 next = t_begin;
    for (u8 k = 1; platform::NowMs() - t_begin < 2600;) {
        if (platform::NowMs() >= next && h.lobby.server_state() == kSrvPassphrase) {
            u8 nine[9];
            Pass(k++, nine);
            h.lobby.ServerSendPassphrase(nine);
            u8 again[11] = {3, 9};
            Pass(static_cast<u8>(100 + k), again + 2);
            h.net.Send(2, again, sizeof(again));  // (and a GO with yet another passphrase, straight to the adapter)
            next += 33;
        }
        h.Pump();
        Sleep(2);
    }
    std::printf("   %u finals sent, the client has \"%s\"\n", h.net.counters().final, m.passphrase().empty() ? "" : reinterpret_cast<const char*>(m.passphrase().data()));
    CHECK_EQ(h.net.counters().final, RealDlpNet::kFinalTries);
    CHECK_EQ(h.lobby.server_state(), static_cast<u32>(kSrvComplete));
    CHECK(m.state() == AzaharDlpClient::kComplete);
    u8 first[9];
    Pass(40, first);
    CHECK(m.passphrase() == std::vector<u8>(first, first + 9));
    m.StopSession();
    CheckModel(m);
    CHECK_RULES();
}

/// R14b: the adapter alone (no lobby to end it at its grace), two clients: the finals stop at kFinalTries, the notices go on, a START to a
/// client already past the Auth does not start the distribution again, a client the lobby gave no GO gets no final.
static void R14b_FinalsBounded() {
    std::printf("R14b: the adapter alone, a client that never answers the notice and one that gets no GO\n");
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    AzaharDlpClient m(room, 2, "Azahar"), m3(room, 3, "AzaharC");
    m.answer_notice = false;
    Ticker ticker({&h.e(), &m.e(), &m3.e()});
    OpenLuigi(h, 2);
    bool joined = false, joined3 = false;
    Pumping(h, [&] { joined = m.StartSession(h.mac()); });
    CHECK(joined);
    Pumping(h, [&] { joined3 = m3.StartSession(h.mac()); });
    CHECK(joined3);
    auto pump_net = [&](u32 ms, auto cond) {
        const u64 end = platform::NowMs() + ms;
        while (!cond() && platform::NowMs() < end) {
            h.net.Pump();
            Sleep(2);
        }
        return cond();
    };
    CHECK(pump_net(1500, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed && h.net.PeerState(3) == RealDlpNet::kAuthed; }));
    static const u8 kStart[2] = {1, 0};
    CHECK(h.net.Send(2, kStart, 2));
    CHECK(h.net.Send(3, kStart, 2));
    CHECK(pump_net(1500, [&] { return h.net.PeerState(2) == RealDlpNet::kReady && h.net.PeerState(3) == RealDlpNet::kReady; }));
    u8 from = 0, msg[16];
    u32 size = 0;
    u32 acks = 0, from_mask = 0;
    while (h.net.Receive(&from, msg, sizeof(msg), &size)) {
        CHECK_EQ(size, 2u);
        CHECK_EQ(msg[0], 2u);  // START_ACK
        from_mask |= 1u << from;
        ++acks;
    }
    CHECK_EQ(acks, 2u);
    CHECK_EQ(from_mask, (1u << 2) | (1u << 3));
    const u32 dist = h.net.counters().dist;
    CHECK(h.net.Send(2, kStart, 2));  // (a START once the client is ready: nothing)
    u8 go[11] = {3, 9};
    Pass(7, go + 2);
    CHECK(h.net.Send(2, go, sizeof(go)));  // (node 2 only)
    pump_net(3200, [] { return false; });
    std::printf("   %u finals, %u notices in 3.2 s\n", h.net.counters().final, h.net.counters().notice);
    CHECK_EQ(h.net.counters().final, RealDlpNet::kFinalTries);
    CHECK(h.net.counters().notice >= 20);
    CHECK_EQ(h.net.counters().dist, dist);
    CHECK_EQ(h.net.PeerState(2), RealDlpNet::kGoWait);
    CHECK_EQ(h.net.PeerState(3), RealDlpNet::kReady);
    CHECK(!h.net.Receive(&from, msg, sizeof(msg), &size));  // (no GO_ACK without an A9)
    CHECK(m.state() == AzaharDlpClient::kComplete);
    CHECK(m3.state() == AzaharDlpClient::kWaitingForServerReady);
    CHECK_EQ(m3.received(6, 1), 0u);
    h.lobby.ServerFinalize();
    CHECK(!h.net.Holds());
    m.StopSession();
    m3.StopSession();
    CheckModel(m);
    CheckModel(m3);
    CHECK_RULES();
}

/// The engine is nobody's after the lobby ends in every state, the adapter's calls without the engine refuse cleanly.
static void Release_Paths() {
    std::printf("Release: HostClose / Finalize in every state of the host, and the searcher's calls of phase F4\n");
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    AzaharDlpClient m(room, 2, "Azahar");
    Ticker ticker({&h.e(), &m.e()});
    // a game's session already up: HostOpen refuses and touches nothing
    u32 ev = 0;
    CHECK_EQ(h.e().Initialize(MakeNode(0xC1, "Game", 0), kTestSharedMemory, kTestVersion, &ev), 0u);
    CHECK_EQ(h.lobby.ServerInitialize(1, 0, nullptr), 0u);
    CHECK_EQ(h.lobby.ServerStartAccepting(true, 6), static_cast<u32>(R_BUSY));
    CHECK(!h.net.Holds());
    CHECK(h.e().initialized());
    CHECK_EQ(h.e().Shutdown(), 0u);
    // the searcher's calls with nobody to find (phase F4: Tests/dlp_real_client_test.cpp): nothing listed, no join, the engine not kept
    CHECK(h.net.ScanOpen());
    HeardGroup hg;
    CHECK(!h.net.ScanRead(0, &hg));
    CHECK(!h.net.ConnectBegin(m.mac(), Me(1, "x")));  // (no beacon of that MAC: "not found")
    CHECK_EQ(h.net.ConnectPoll(), -1);
    h.net.ScanClose();
    CHECK(!h.net.Holds());
    CHECK(!h.e().initialized());
    // the host closed in 2 (with a client in), in 6, in 8: the engine is given back, its bind with it
    for (int stop = 0; stop < 3; ++stop) {
        CHECK_EQ(h.lobby.ServerInitialize(1, 0, nullptr), 0u);
        CHECK_EQ(h.lobby.ServerStartAccepting(true, 6), 0u);
        bool joined = false;
        Pumping(h, [&] { joined = m.StartSession(h.mac()); });
        CHECK(joined);
        CHECK(PumpUntil(h, 1500, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; }));
        if (stop >= 1) {
            CHECK_EQ(h.lobby.ServerAcceptClient(2), 0u);
            CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
        }
        if (stop == 2) {
            CHECK(PumpUntil(h, 2000, [&] { return h.lobby.server_state() == kSrvPassphrase; }));
        }
        CHECK(h.lobby.OnGameUdsStarting());  // (the game's nwm::UDS Initialize, no network thread: RunHere)
        CHECK(!h.net.Holds());
        CHECK(!h.e().initialized());
        CHECK_EQ(h.net.PeerState(2), RealDlpNet::kFree);
        u8 from = 0, msg[16];
        u32 size = 0;
        CHECK(!h.net.Receive(&from, msg, sizeof(msg), &size));
        CHECK(!h.net.Send(2, msg, 2));
        h.Pump();  // (nothing: not hosting)
        CHECK(!h.e().initialized());
        m.StopSession();
        h.lobby.ServerFinalize();
    }
    CheckModel(m);
    CHECK_RULES();
}

// ---------------------------------------------------------------------------------------------------------------------
// X1, X2: the two models of Azahar against each other (no code of ours in between).

static std::vector<u8> SyntheticCia(u32 size, u32 seed) {
    std::vector<u8> v(size);
    u32 x = seed;
    for (u32 i = 0; i < size; ++i) {
        x = x * 1103515245u + 12345u;
        v[i] = static_cast<u8>(x >> 16);
    }
    return v;
}

template <class F>
static bool WaitMs(u32 ms, F done) {
    const u64 t0 = platform::NowMs();
    while (!done()) {
        if (platform::NowMs() - t0 > ms) {
            return false;
        }
        Sleep(2);
    }
    return true;
}

struct ModelRun {
    u32 transfer;
    u32 title;
    int skip = -1, twice = -1, broadcast = -1, restart_after_blocks = -1;
};

/// An Azahar host with the child `cia` (its first `transfer` bytes announced) and an Azahar client that does not have it: the probe, the
/// session, the StartDistribution; returns when the client has installed or `wait_ms` have passed.
static void RunModels(const ModelRun& r, AzaharDlpHost& srv, AzaharDlpClient& m, const std::vector<u8>& cia, u32 wait_ms) {
    srv.fault_skip = r.skip;
    srv.fault_twice = r.twice;
    srv.fault_broadcast = r.broadcast;
    srv.fault_restart_after_blocks = r.restart_after_blocks;
    srv.SetContent(cia, r.transfer);
    m.want_content = true;
    srv.StartHosting(false, 6);
    const AzaharDlpClient::Probe pr = m.ProbeHost(srv.mac());
    CHECK(pr.all);
    CHECK_EQ(pr.transfer_size, r.transfer);  // (frame 0, +0x38: what the client counts from)
    CHECK(m.StartSession(srv.mac()));
    CHECK(WaitMs(3000, [&] { return srv.client_state(2) == AzaharDlpHost::Accepted; }));
    srv.StartDistribution();
    WaitMs(wait_ms, [&] { return m.installed(); });
}

static void X1_ModelsAgree() {
    std::printf("X1: Azahar's client with the content against Azahar's host that sends it\n");
    const ModelRun kRuns[] = {
        {200u * 1440u + 224u, 200u * 1440u + 224u + 0x2020u},  // 201 fragments, the last of 224 bytes; Azahar's host sends 5 more
        {364u * 1440u, 364u * 1440u + 0x40u},                    // two whole blocks: the last fragment closes a block
        {182u * 1440u + 1u, 182u * 1440u + 1u + 5000u},          // one byte in the second block
        {1000u, 1000u + 0x2020u},                                // one fragment
    };
    for (const ModelRun& r : kRuns) {
        g_rules.Reset();
        MockRoom room;
        AzaharDlpHost srv(room, 1, "AzHost");
        AzaharDlpClient m(room, 2, "Azahar");
        Ticker ticker({&srv.e(), &m.e()});
        const std::vector<u8> cia = SyntheticCia(r.title, r.transfer);
        RunModels(r, srv, m, cia, 20000);
        const u32 total = (r.transfer + 1439) / 1440, title_frags = (r.title + 1439) / 1440;
        const u32 sent = std::min(title_frags, (total + 181) / 182 * 182);
        CHECK(m.installed());
        CHECK(m.install_ok());
        CHECK_EQ(m.total(), total);
        CHECK_EQ(m.units(), total);
        const std::vector<u8> got = m.cia();
        const u32 installed = std::min(total * 1440u, r.title);  // (the last fragment whole, from the CIA: see X1 above)
        CHECK_EQ(got.size(), installed);
        CHECK(got.size() == installed && std::equal(got.begin(), got.end(), cia.begin()));
        CHECK(!m.install_mismatch);
        CHECK(WaitMs(3000, [&] { return srv.client_state(2) == AzaharDlpHost::DistributeDone; }));
        CHECK_EQ(m.state(), static_cast<u32>(AzaharDlpClient::kWaitingForServerReady));
        CHECK_EQ(srv.fragments_sent.load(), sent);
        CHECK_EQ(m.frags_extra.load(), sent - total);  // (Azahar's host goes on to the CIA's length inside the last block)
        CHECK_EQ(m.frags_duplicate.load() + m.frags_broadcast.load() + m.frags_bad_size.load() + m.frags_block_mismatch.load(), 0u);
        CHECK_EQ(m.dist_restarts.load(), 0u);
        CHECK_EQ(srv.out_of_order.load(), 0u);
        CHECK(!m.no_title_info);
        const AzaharDlpClient::LastAck ack = m.last_ack();
        CHECK(ack.taken && ack.finished && !ack.needs);
        CHECK_EQ(ack.seq_ack, (total - 1) / 182);  // (the last fragment does not move the block on: dlp_clt_base.cpp:757-777)
        u32 extras_said = 0;
        for (const std::string& v : m.violations()) {
            extras_said += v.compare(0, 18, "content: an extra ") == 0;
        }
        CHECK_EQ(m.violations().size(), sent - total);
        CHECK_EQ(extras_said, sent - total);
        const u8 pass[9] = {'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 0};
        CHECK_EQ(srv.BeginGame(pass), 0);
        CHECK(WaitMs(2000, [&] { return m.state() == AzaharDlpClient::kComplete; }));
        CHECK(m.passphrase() == std::vector<u8>(pass, pass + 9));
        m.StopSession();
        CHECK_EQ(m.radio_overwritten.load(), 0u);  // (the model's queue never pushed a frame out: Azahar's has no limit)
        CHECK(!m.session_broken);
        srv.Finalize();
        CHECK(srv.violations().empty());
        std::printf("   transfer %u: %u fragments, %u sent by Azahar's host, %u extras dropped, %u bytes installed (%u past transfer_size), identical\n",
                    r.transfer, total, sent, sent - total, installed, installed - r.transfer);
    }
}

static void X2_ModelFaults() {
    std::printf("X2: the client's model in front of a host's faults\n");
    const u32 transfer = 3u * 182u * 1440u - 100u, title = transfer + 0x2020u;  // 546 fragments, three blocks
    const std::vector<u8> cia = SyntheticCia(title, 77);
    {
        // a fragment skipped (the second block's): the client cannot tell which; the block's Finish says so, and the download never ends
        g_rules.Reset();
        MockRoom room;
        AzaharDlpHost srv(room, 1, "AzHost");
        AzaharDlpClient m(room, 2, "Azahar");
        Ticker ticker({&srv.e(), &m.e()});
        ModelRun r{transfer, title};
        r.skip = 200;
        RunModels(r, srv, m, cia, 1500);
        CHECK(!m.installed());
        CHECK_EQ(m.units(), 363u);
        const AzaharDlpClient::LastAck ack = m.last_ack();
        CHECK(ack.taken && !ack.finished && ack.needs);
        CHECK_EQ(ack.seq_ack, 1u);  // (Azahar's host waits for 2: it asks again and again, nothing moves)
        CHECK_EQ(srv.client_state(2), static_cast<u8>(AzaharDlpHost::NeedsContent));
        CHECK(srv.content_finishes.load() > 3u);
        CHECK(m.violations().empty());  // (a loss leaves no trace in what the client takes: only the counts say it)
        m.StopSession();
        srv.Finalize();
    }
    {
        // a fragment sent twice: counted twice, the indexes after it move by one, the CIA installed is not the host's
        g_rules.Reset();
        MockRoom room;
        AzaharDlpHost srv(room, 1, "AzHost");
        AzaharDlpClient m(room, 2, "Azahar");
        Ticker ticker({&srv.e(), &m.e()});
        ModelRun r{transfer, title};
        r.twice = 200;
        RunModels(r, srv, m, cia, 10000);
        CHECK(m.installed());
        CHECK_EQ(m.frags_duplicate.load(), 1u);
        CHECK(m.frags_block_mismatch.load() >= 1u);  // (the block moved on one fragment early: the next one's block field is behind)
        CHECK(m.install_mismatch);
        const std::vector<u8> got = m.cia();
        CHECK(!(got.size() == transfer && std::equal(got.begin(), got.end(), cia.begin())));
        bool said = false;
        for (const std::string& v : m.violations()) {
            said |= v.find("twice") != std::string::npos;
        }
        CHECK(said);
        m.StopSession();
        srv.Finalize();
    }
    {
        // a fragment sent to everybody: taken like the others (the radio delivers it to the bind), and counted
        g_rules.Reset();
        MockRoom room;
        AzaharDlpHost srv(room, 1, "AzHost");
        AzaharDlpClient m(room, 2, "Azahar");
        Ticker ticker({&srv.e(), &m.e()});
        ModelRun r{transfer, title};
        r.broadcast = 10;
        RunModels(r, srv, m, cia, 20000);
        CHECK(m.installed());
        CHECK_EQ(m.frags_broadcast.load(), 1u);
        const std::vector<u8> got = m.cia();
        CHECK(got.size() == 546u * 1440u && std::equal(got.begin(), got.end(), cia.begin()));
        bool said = false;
        for (const std::string& v : m.violations()) {
            said |= v.find("everybody") != std::string::npos;
        }
        CHECK(said);
        m.StopSession();
        srv.Finalize();
    }
    {
        // a second StartDistribution after the first block: the counts start again, the set does not, the block's Finish says 0
        g_rules.Reset();
        MockRoom room;
        AzaharDlpHost srv(room, 1, "AzHost");
        AzaharDlpClient m(room, 2, "Azahar");
        Ticker ticker({&srv.e(), &m.e()});
        ModelRun r{transfer, title};
        r.restart_after_blocks = 1;
        RunModels(r, srv, m, cia, 1500);
        CHECK(!m.installed());
        CHECK_EQ(m.dist_restarts.load(), 1u);
        CHECK(srv.out_of_order.load() >= 1u);
        bool said = false;
        for (const std::string& v : m.violations()) {
            said |= v.find("StartDistribution after") != std::string::npos;
        }
        CHECK(said);
        m.StopSession();
        srv.Finalize();
    }
    {
        // a client that asks for the content without the title of that host in its memory (no probe): Azahar ends the session, sending nothing
        g_rules.Reset();
        MockRoom room;
        AzaharDlpHost srv(room, 1, "AzHost");
        AzaharDlpClient m(room, 2, "Azahar");
        Ticker ticker({&srv.e(), &m.e()});
        srv.SetContent(cia, transfer);
        m.want_content = true;
        srv.StartHosting(false, 6);
        CHECK(m.StartSession(srv.mac()));
        CHECK(WaitMs(3000, [&] { return srv.client_state(2) == AzaharDlpHost::Accepted; }));
        srv.StartDistribution();
        CHECK(WaitMs(2000, [&] { return m.left.load(); }));
        CHECK(m.no_title_info);
        CHECK_EQ(srv.received(3), 0u);
        CHECK_EQ(srv.fragments_sent.load(), 0u);
        m.StopSession();
        srv.Finalize();
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// 1.1.5: OUR host sends the child (azl/dlp_child_feed.hpp). FEED: the feed alone, on a clock of its own.

using Feed = dlp_real::ChildFeed;
using Cause = Feed::Cause;
static constexpr u64 kLuigiGame = 0x00040000001D1A00ULL;    // Luigi's Mansion (Europe): its row of azl/title_rules.hpp says RealDlp
static constexpr u64 kKirbyTdGame = 0x000400000010C000ULL;  // Kirby Triple Deluxe: a game of the dialect (Lobby), never one that sends
static constexpr u64 kCiaAt = 0x3A40;                       // where the CIA starts in the synthetic image (a number of no meaning)
static const Mac kGuestMac = {0x00, 0x1F, 0x32, 0x00, 0x00, 0x02};

/// An Azahar client's counts as dlp_clt_base.cpp keeps them (Tests/azahar_dlp_peer.hpp has the whole client): what a fragment does to them, and
/// what its answer to a probe says.
struct MiniClient {
    explicit MiniClient(u32 transfer) : total(dlp_real::FragmentsFor(transfer)) {}
    void Take(u32 block_field, u32 index, const u8* p, u32 n) {
        if (!downloading) {
            ++extras;
            return;
        }
        mismatches += block_field != block || index >= dlp_real::kBlockFragments ? 1u : 0u;
        duplicates += set.emplace(index + dlp_real::kBlockFragments * block, std::vector<u8>(p, p + n)).second ? 0u : 1u;
        if (++units == total) {
            downloading = false;
        } else if (units % dlp_real::kBlockFragments == 0) {
            ++block;
        }
    }
    bool finished() const {
        return units % dlp_real::kBlockFragments == 0 || units == total;
    }
    std::vector<u8> Installed() const {
        std::vector<u8> v;
        for (const auto& f : set) {
            v.insert(v.end(), f.second.begin(), f.second.end());
        }
        return v;
    }
    u32 total, units = 0, block = 0;
    bool downloading = true;
    u32 extras = 0, mismatches = 0, duplicates = 0;
    std::map<u32, std::vector<u8>> set;
};

/// The feed between the plugin's side (Serve at every turn of kTurnMs, for `serve_turns` turns) and an Azahar client `delay` turns away each way;
/// the network's side does what the adapter does: Begin, Started once open (OpenFailed meanwhile), then Next / Went / Ask up to kSendPerPump a
/// turn, Check, and Answer for what comes back (Complete at Done, Stop at Lost). The client installs for `install_turns` when its last fragment is
/// in: what reaches it meanwhile waits, then it is all answered in order (Azahar installs before it answers).
class FeedSim {
public:
    static constexpr u32 kTurnMs = 10;
    FeedSim(u32 transfer, u32 seed) : child(SyntheticChild(transfer + 0x2020u, seed)), file(child, kCiaAt), client(transfer), transfer_(transfer) {
        feed.Publish(ChildSource(kLuigiGame, kCiaAt, transfer, kLuigiLow));
    }
    ~FeedSim() {
        feed.Drop(file.file());
    }
    /// Turns until the feed lets the node go (End, Stop, or an open that failed) or `turns` pass; true = it let it go.
    bool Run(u32 turns) {
        if (!begun_) {
            begun_ = true;
            CHECK(feed.Begin(3, kGuestMac, now_));
            CHECK_EQ(feed.phase(), Feed::kWantOpen);
        }
        for (u32 k = 0; k < turns && !ended; ++k) {
            Turn();
        }
        return ended;
    }
    std::vector<u8> child;
    FakeChildFile file;
    Feed feed;
    MiniClient client;
    // knobs
    u32 delay = 1;
    int lose_frag = -1;           // this fragment never reaches the client
    int lose_answer = -1;         // the client's answer to its probe number k (from 0) never comes back
    u32 install_turns = 0;
    u32 serve_turns = 0xFFFFFFFFu;
    u32 answers_from = 0;         // no answer comes back before this turn (they wait: the eviction of the probes' places)
    // what happened
    bool ended = false, done = false, stopped = false, aborted = false;
    Cause cause = Cause::None;
    u32 turn = 0, ended_turn = 0, max_in_flight = 0;
    bool barrier_ok = true, window_ok = true;
    std::vector<u8> labels;

private:
    struct ToClient {
        u32 at;
        bool probe;
        u32 frag;
        u8 label;
        std::vector<u8> bytes;
    };
    struct ToFeed {
        u32 at;
        u8 label;
        bool finished, needs;
        u32 seq_ack;
    };
    void End(Cause why, bool* flag) {
        *flag = true;
        ended = true;
        cause = why;
        ended_turn = turn;
    }
    void Probe() {
        const u8 label = feed.Ask(now_);
        labels.push_back(label);
        to_client_.push_back({turn + delay, true, 0, label, {}});
    }
    void Turn() {
        ++turn;
        now_ += kTurnMs;
        if (turn <= serve_turns) {
            feed.Serve(file.file());
        }
        // the network's side
        if (feed.node() != 0 && !started_) {
            Cause why = Cause::None;
            if (feed.phase() == Feed::kOpen) {
                feed.Started(now_);
                started_ = true;
            } else if (feed.OpenFailed(now_, &why)) {
                feed.Abort(why);
                End(why, &aborted);
                return;
            }
        }
        if (feed.node() != 0 && started_) {
            for (u32 k = 0; k < dlp_real::kSendPerPump; ++k) {
                u32 f = 0;
                u16 n = 0;
                const u8* src = feed.Next(&f, &n);
                if (src == nullptr) {
                    break;
                }
                barrier_ok = barrier_ok && (f % dlp_real::kBlockFragments != 0 || feed.confirmed() == f);
                window_ok = window_ok && f - feed.confirmed() < dlp_real::kSendWindow && f == feed.sent();
                to_client_.push_back({turn + delay, false, f, 0, std::vector<u8>(src, src + n)});
                if (feed.Went(now_)) {
                    Probe();
                }
                max_in_flight = std::max(max_in_flight, feed.sent() - feed.confirmed());
            }
            Cause why = Cause::None;
            const Feed::Due due = feed.Check(now_, &why);
            if (due == Feed::Due::Ask) {
                Probe();
            } else if (due == Feed::Due::Stop) {
                feed.Stop(why);
                End(why, &stopped);
                return;
            }
        }
        // the client takes what reached it, in order, unless it is installing
        while (!to_client_.empty() && to_client_.front().at <= turn && turn >= busy_until_) {
            const ToClient pk = to_client_.front();
            to_client_.pop_front();
            if (!pk.probe) {
                if (static_cast<int>(pk.frag) == lose_frag) {
                    continue;
                }
                const bool last = client.downloading && client.units + 1 == client.total;
                client.Take(pk.frag / dlp_real::kBlockFragments, pk.frag % dlp_real::kBlockFragments, pk.bytes.data(), static_cast<u32>(pk.bytes.size()));
                if (last) {
                    busy_until_ = turn + install_turns;
                }
            } else if (answered_++ != lose_answer) {
                to_feed_.push_back({turn + delay, pk.label, client.finished(), client.downloading, client.block});
            }
        }
        // the answers that came back
        while (!to_feed_.empty() && to_feed_.front().at <= turn && turn >= answers_from) {
            const ToFeed a = to_feed_.front();
            to_feed_.pop_front();
            if (feed.node() == 0) {
                continue;  // (the adapter takes them as late copies)
            }
            const Feed::Answered r = feed.Answer(a.label, a.finished, a.needs, a.seq_ack, now_);
            if (r == Feed::Answered::Done) {
                feed.Complete();
                End(Cause::None, &done);
                return;
            }
            if (r == Feed::Answered::Lost) {
                feed.Stop(Cause::Lost);
                End(Cause::Lost, &stopped);
                return;
            }
        }
    }
    u32 transfer_;
    u32 now_ = 100000;
    bool begun_ = false, started_ = false;
    u32 busy_until_ = 0;
    int answered_ = 0;
    std::deque<ToClient> to_client_;
    std::deque<ToFeed> to_feed_;
};

/// The notes of a feed, in order, as "Start End" (the plugin's thread takes them: here the test).
static std::string Notes(Feed& feed, std::vector<Feed::Note>* out = nullptr) {
    static const char* const kEvent[] = {"None", "Start", "End", "Stop", "Refuse"};
    std::string s;
    Feed::Note n;
    while (feed.TakeNote(&n)) {
        s += (s.empty() ? "" : " ") + std::string(kEvent[static_cast<u8>(n.event) < 5 ? static_cast<u8>(n.event) : 0]);
        if (out != nullptr) {
            out->push_back(n);
        }
    }
    return s;
}

static void FEED_Alone() {
    std::printf("FEED: the child's feed alone, on a clock of its own\n");
    // which games send, what each fragment and each probe is
    for (u32 low : {0x000DD400u, 0x000F8100u, 0x000F8200u, 0x00119300u, 0x00119B00u, 0x00183600u, 0x0017C600u, 0x00030700u, 0x00030800u, 0x00030600u,
                    0x00030A00u, 0x0008B400u, 0x001D1A00u, 0x001D1900u, 0x001D1800u, 0x001D4F00u}) {
        CHECK(dlp_real::SendsChildIf(true, 0x0004000000000000ULL | low));
        CHECK(!dlp_real::SendsChildIf(false, 0x0004000000000000ULL | low));  // (kSendChild off: nobody)
        CHECK(!dlp_real::SendsChild(0x0004000100000000ULL | low));          // (a child's id is no game's)
    }
    // 12/12: the other way round. Every id of every RealDlp row of the table is one of kSendingToday and sends: a new RealDlp row sends by being one (D2/D3: no list of
    // its own), and a row put in without its ids in dlp_child_feed.hpp is seen here, at once, and not by a guest.
    {
        std::size_t real_ids = 0;
        for (std::size_t r = 0; r < title_rules::kRowCount; ++r) {
            if (title_rules::kRows[r].dlp.mode != DlpGameMode::RealDlp) {
                continue;
            }
            for (std::size_t i = 0; i < title_rules::kMaxRegions && title_rules::kRows[r].low[i] != 0; ++i) {
                const u64 tid = 0x0004000000000000ULL | title_rules::kRows[r].low[i];
                bool listed = false;
                for (const u64 game : dlp_real::kSendingToday) {
                    listed = listed || game == tid;
                }
                CHECK(listed);
                CHECK(dlp_real::SendsChild(tid));
                ++real_ids;
            }
        }
        CHECK_EQ(real_ids, sizeof(dlp_real::kSendingToday) / sizeof(dlp_real::kSendingToday[0]));
    }
    CHECK(dlp_real::kSendChild);
    CHECK(dlp_real::SendsChild(kLuigiGame));
    CHECK(!dlp_real::SendsChild(kKirbyTdGame));                // the dialect (Lobby)
    CHECK(!dlp_real::SendsChild(0x00040000001C2100ULL));       // Kirby Battle Royale (ProbeOnly)
    CHECK(!dlp_real::SendsChild(0x000400000004C100ULL));       // an id with no row
    CHECK_EQ(dlp_real::kFeedRingBytes, 2u * 8u * 1440u);
    CHECK_EQ(dlp_real::FragmentLength(0, 1000), 1000u);
    CHECK_EQ(dlp_real::FragmentLength(0, 1440), 1440u);
    CHECK_EQ(dlp_real::FragmentLength(1, 1440), 0u);
    CHECK_EQ(dlp_real::FragmentLength(1, 1441), 1u);
    CHECK_EQ(dlp_real::FragmentLength(180, 180u * 1440u + 224u), 224u);
    CHECK_EQ(dlp_real::FragmentLength(181, 180u * 1440u + 224u), 0u);
    CHECK(dlp_real::ProbeAfter(8, 400) && !dlp_real::ProbeAfter(7, 400) && dlp_real::ProbeAfter(182, 400) && dlp_real::ProbeAfter(190, 400));
    CHECK(!dlp_real::ProbeAfter(189, 400) && dlp_real::ProbeAfter(400, 400) && !dlp_real::ProbeAfter(399, 400) && dlp_real::ProbeAfter(1, 1));
    CHECK(dlp_real::MaySend(15, 0, 400) && !dlp_real::MaySend(16, 0, 400) && dlp_real::MaySend(16, 1, 400));       // the window
    CHECK(!dlp_real::MaySend(182, 181, 400) && dlp_real::MaySend(182, 182, 400) && dlp_real::MaySend(0, 0, 1));    // the barrier
    CHECK(!dlp_real::MaySend(400, 400, 400) && !dlp_real::MaySend(1, 1, 1));                                     // never past the total
    CHECK(dlp_real::AnswerFits(8, 400, false, true, 0) && dlp_real::AnswerFits(182, 400, true, true, 1) && dlp_real::AnswerFits(190, 400, false, true, 1));
    CHECK(!dlp_real::AnswerFits(182, 400, false, true, 0) && !dlp_real::AnswerFits(8, 400, false, false, 0) && !dlp_real::AnswerFits(8, 400, true, true, 0));
    CHECK(dlp_real::AnswerFits(400, 400, true, false, 2) && !dlp_real::AnswerFits(400, 400, true, true, 2) && dlp_real::AnswerFits(364, 364, true, false, 1));
    CHECK(!dlp_real::AnswerFits(16, 400, false, true, 1));
    const u32 transfer = 400u * 1440u - 100u;  // 400 fragments, three blocks
    {
        // the whole transfer, answers one turn away each way
        FeedSim s(transfer, 1);
        CHECK(s.Run(5000));
        CHECK(s.done);
        CHECK(!s.client.downloading);
        const std::vector<u8> got = s.client.Installed();
        CHECK(got.size() == transfer && std::equal(got.begin(), got.end(), s.child.begin()));
        CHECK_EQ(s.client.duplicates + s.client.extras + s.client.mismatches, 0u);
        const Feed::Counters& c = s.feed.counters();
        CHECK_EQ(c.fragments, 400u);
        CHECK_EQ(c.probes, 51u);  // 22 in a block, one at its end, three times, and the last: 23 + 23 + 4 + 1
        CHECK_EQ(c.asked_again, 0u);
        CHECK_EQ(c.stale, 0u);
        CHECK(c.in_flight_max <= dlp_real::kSendWindow && s.window_ok && s.barrier_ok);
        CHECK_EQ(c.begun, 1u);
        CHECK_EQ(c.started, 1u);
        CHECK_EQ(c.ended, 1u);
        CHECK_EQ(s.file.furthest.load(), kCiaAt + transfer);  // nothing read past transfer_size
        CHECK_EQ(s.file.ring_bytes.load(), dlp_real::kFeedRingBytes);
        CHECK_EQ(s.file.source_cia_at.load(), kCiaAt);
        CHECK_EQ(s.feed.phase(), Feed::kDone);
        s.feed.Serve(s.file.file());  // (the plugin's next Tick gives the file and the ring back)
        CHECK_EQ(s.feed.phase(), Feed::kIdle);
        CHECK(s.file.Balanced());
        CHECK_EQ(s.labels.front(), dlp_real::kFirstLabel);
        CHECK_EQ(s.feed.taken(), 400u);  // (1.1.5, step 8: what the plugin's thread reads for its line of progress)
        std::vector<Feed::Note> notes;
        CHECK_EQ(Notes(s.feed, &notes), std::string("Start End"));
        CHECK(notes.size() == 2 && notes[0].mac == kGuestMac && notes[1].fragments == 400u && notes[1].total == 400u);
        CHECK(notes.size() == 2 && notes[0].node == 3 && notes[1].node == 3);  // (the node the send began with: the log's, never a MAC)
        std::printf("   400 fragments: %u probes, at most %u in flight, done in %u turns\n", c.probes, c.in_flight_max, s.ended_turn);
    }
    {
        // answers ten turns away: the window holds the sender at 16, the block's first fragment waits for the answer to the block's end
        FeedSim s(transfer, 2);
        s.delay = 10;
        CHECK(s.Run(20000));
        CHECK(s.done);
        CHECK_EQ(s.feed.counters().in_flight_max, dlp_real::kSendWindow);
        CHECK(s.window_ok && s.barrier_ok);
        const std::vector<u8> got = s.client.Installed();
        CHECK(got.size() == transfer && std::equal(got.begin(), got.end(), s.child.begin()));
    }
    {
        // a fragment lost on the way: seen at the end of its block, never later; nothing of the next block sent
        FeedSim s(transfer, 3);
        s.lose_frag = 10;
        CHECK(s.Run(5000));
        CHECK(s.stopped && s.cause == Cause::Lost);
        CHECK_EQ(s.feed.sent(), dlp_real::kBlockFragments);
        CHECK_EQ(s.client.units, 181u);
        CHECK(s.client.downloading);
        CHECK_EQ(Notes(s.feed), std::string("Start Stop"));
    }
    {
        // the last fragment lost: the last probe's answer still needs content
        FeedSim s(transfer, 4);
        s.lose_frag = 399;
        CHECK(s.Run(5000));
        CHECK(s.stopped && s.cause == Cause::Lost);
        CHECK_EQ(s.feed.sent(), 400u);
        CHECK(s.client.downloading);
    }
    {
        // the answer to the block's probe lost: asked again after kProbeResendMs with a new label, no fragment sent again
        FeedSim s(transfer, 5);
        s.lose_answer = 22;  // (probes 0..21 inside the first block, 22 at its end)
        CHECK(s.Run(5000));
        CHECK(s.done);
        CHECK(s.feed.counters().asked_again >= 1u);
        CHECK_EQ(s.client.duplicates, 0u);
        CHECK_EQ(s.feed.counters().fragments, 400u);
        CHECK(s.ended_turn >= dlp_real::kProbeResendMs / FeedSim::kTurnMs);
        std::set<u8> distinct(s.labels.begin(), s.labels.end());
        CHECK_EQ(distinct.size(), s.labels.size());
    }
    {
        // Azahar installs for 60 s before it answers the last probe: asked again every 2 s, no stop (90 s on the last probe)
        FeedSim s(transfer, 6);
        s.install_turns = 6000;
        CHECK(s.Run(20000));
        CHECK(s.done);
        CHECK(s.feed.counters().asked_again >= 25u);
        CHECK(s.feed.counters().stale >= 1u);  // (the places of the first probes went to the later ones: their answers are late copies)
        std::printf("   an installation of 60 s: done after %u turns, %u probes asked again, %u answers stale\n", s.ended_turn,
                    s.feed.counters().asked_again, s.feed.counters().stale);
    }
    {
        // ... 90 s and more: stopped for silence
        FeedSim s(transfer, 7);
        s.install_turns = 9001;
        CHECK(s.Run(20000));
        CHECK(s.stopped && s.cause == Cause::Silence);
    }
    {
        // every packet 30 s away: 30 s of silence with fragments in flight, stopped (not the last probe: 30 s, not 90)
        FeedSim s(transfer, 8);
        s.delay = 3001;
        CHECK(s.Run(20000));
        CHECK(s.stopped && s.cause == Cause::Silence);
        CHECK(s.ended_turn >= dlp_real::kSendSilenceMs / FeedSim::kTurnMs && s.ended_turn <= dlp_real::kSendSilenceMs / FeedSim::kTurnMs + 3);
        CHECK(s.feed.counters().asked_again >= 10u);
    }
    {
        // the plugin's thread stops serving after the first turn: nothing in flight and nothing to send for 30 s, stopped
        FeedSim s(transfer, 9);
        s.serve_turns = 1;
        CHECK(s.Run(20000));
        CHECK(s.stopped && s.cause == Cause::Stall);
        CHECK_EQ(s.feed.sent(), dlp_real::kFeedRingFragments);
        CHECK_EQ(s.feed.confirmed(), dlp_real::kFeedRingFragments);
    }
    {
        // the probes' places: answers that wait 7 s while the probe is asked again three times - the first two are late copies (stale)
        FeedSim s(16u * 1440u - 5u, 10);
        s.answers_from = 700;
        CHECK(s.Run(2000));
        CHECK(s.done);
        CHECK_EQ(s.feed.counters().probes, 5u);
        CHECK_EQ(s.feed.counters().asked_again, 3u);
        CHECK_EQ(s.feed.counters().stale, 2u);
    }
    {
        // the labels go round: 260 probes, 0x10..0xFF and 0x10 again
        FeedSim s(2052u * 1440u, 11);
        CHECK(s.Run(20000));
        CHECK(s.done);
        CHECK_EQ(s.labels.size(), 260u);
        CHECK(s.labels.size() == 260 && s.labels[0] == 0x10 && s.labels[239] == 0xFF && s.labels[240] == 0x10);
    }
    {
        // the open never comes: given up at kFeedOpenMs, not a millisecond before
        Feed f;
        f.Publish(ChildSource(kLuigiGame, kCiaAt, transfer, kLuigiLow));
        CHECK(f.Begin(2, kGuestMac, 1000));
        CHECK(!f.Begin(3, kGuestMac, 1000));  // (one at a time)
        Cause why = Cause::None;
        CHECK(!f.OpenFailed(1000 + dlp_real::kFeedOpenMs - 1, &why));
        CHECK(f.OpenFailed(1000 + dlp_real::kFeedOpenMs, &why));
        CHECK(why == Cause::Open);
        f.Abort(why);
        CHECK_EQ(f.node(), 0u);
        std::vector<Feed::Note> notes;
        CHECK_EQ(Notes(f, &notes), std::string("Refuse"));
        CHECK(notes.size() == 1 && notes[0].node == 2 && notes[0].cause == Cause::Open);
        CHECK_EQ(f.taken(), 0u);
    }
    // the plugin's side: the open, the size, the memory, a read that fails
    for (int fault = 0; fault < 4; ++fault) {
        FeedSim s(transfer, 20 + fault);
        if (fault == 0) {
            s.file.fail_open = true;
        } else if (fault == 1) {
            s.file.size_cut = 0x2021;  // (the image one byte shorter than cia_at + transfer_size)
        } else if (fault == 2) {
            s.file.fail_alloc = true;
        } else {
            s.file.fail_read_at = 3;
        }
        CHECK(s.Run(5000));
        static const Cause kWant[4] = {Cause::Open, Cause::Short, Cause::Memory, Cause::Read};
        CHECK(s.cause == kWant[fault]);
        CHECK(fault == 3 ? s.stopped : s.aborted);
        CHECK_EQ(Notes(s.feed), std::string(fault == 3 ? "Start Stop" : "Refuse"));
        if (fault == 3) {
            CHECK(s.feed.counters().fragments <= 3u * dlp_real::kFeedHalfFragments);  // (at most what the three good reads gave)
        }
        s.feed.Serve(s.file.file());
        CHECK_EQ(s.feed.phase(), Feed::kIdle);
        CHECK(s.file.Balanced());
        CHECK_EQ(s.file.open_calls.load(), 1);
    }
    {
        // the network's side stops while the plugin's thread is in the open: what it opened is given back, nothing is left held
        const std::vector<u8> child = SyntheticChild(transfer, 30);
        FakeChildFile file(child, kCiaAt);
        file.open_delay_ms = 300;
        Feed f;
        f.Publish(ChildSource(kLuigiGame, kCiaAt, transfer, kLuigiLow));
        {
            FeedServer server(f, file.file());
            CHECK(f.Begin(2, kGuestMac, 5));
            CHECK(WaitMs(2000, [&] { return file.open_calls.load() == 1; }));
            f.Stop(Cause::Closed);
            CHECK(WaitMs(2000, [&] { return f.phase() == Feed::kIdle; }));
            CHECK(file.Balanced());
            CHECK_EQ(file.opens.load(), 1);
        }
        CHECK_EQ(Notes(f), std::string("Stop"));
    }
    {
        // the notes: a full ring drops the newest, counted
        Feed f;
        for (u32 i = 0; i < dlp_real::kFeedNotes + 1; ++i) {
            f.Refuse(static_cast<u8>(2 + i % 7), kGuestMac, Cause::Game);
        }
        CHECK_EQ(f.counters().notes_lost, 1u);
        std::vector<Feed::Note> notes;
        Notes(f, &notes);
        CHECK_EQ(notes.size(), static_cast<std::size_t>(dlp_real::kFeedNotes));
        CHECK(!notes.empty() && notes[0].cause == Cause::Game && notes[0].event == Feed::Event::Refuse);
        for (std::size_t i = 0; i < notes.size(); ++i) {
            CHECK_EQ(notes[i].node, static_cast<u8>(2 + i % 7));  // (each refusal with its client's node)
        }
        // what a feed with nothing published offers
        CHECK(f.Offers(kLuigiLow, 1000) == Cause::NoSource);
        f.Publish(ChildSource(kLuigiGame, kCiaAt, 1000, kLuigiLow));
        CHECK(f.Offers(kLuigiLow, 1000) == Cause::None);
        CHECK(f.Offers(kLuigiLow + 1, 1000) == Cause::Child);
        CHECK(f.Offers(kLuigiLow, 1001) == Cause::Size);
        CHECK(f.Offers(kLuigiLow, 0) == Cause::Size);
        Feed g;
        g.Publish(ChildSource(kKirbyTdGame, kCiaAt, 1000, kLuigiLow));
        CHECK(g.Offers(kLuigiLow, 1000) == Cause::Game);
        Feed z;
        z.Publish(ChildSource(kLuigiGame, kCiaAt, 0, kLuigiLow));
        CHECK(z.Offers(kLuigiLow, 0) == Cause::Size);  // (no transfer: nothing to send, even to a client that counts none)
        Feed none;
        CHECK(!none.Begin(2, kGuestMac, 0));  // (nothing published: nothing begins)
        CHECK_EQ(none.phase(), Feed::kIdle);
    }
}

// ---------------------------------------------------------------------------------------------------------------------
// T2..T8: Luigi's host with the feed, in front of Azahar's client that asks for the child.

/// What the plugin gives a host that sends its child: the child (synthetic) in an image of the RomFS, the source published, the title for the
/// announcement. The plugin's thread is a FeedServer of the test.
struct Sender {
    Sender(u32 transfer_size, u32 seed, bool publish = true)
        : child(SyntheticChild(transfer_size + 0x2020u, seed)), file(child, kCiaAt), title(ChildTitle(kLuigiLow, transfer_size)), transfer(transfer_size) {
        if (publish) {
            feed.Publish(ChildSource(kLuigiGame, kCiaAt, transfer, kLuigiLow));
        }
    }
    std::vector<u8> child;
    FakeChildFile file;
    Feed feed;
    std::unique_ptr<dlp_real::TitleBlock> title;
    u32 transfer;
};

/// An Azahar reads the host's announcement (its probe keeps the title), joins; the game accepts it (Luigi's Mansion: by hand).
static void JoinOne(RHost& h, AzaharDlpClient& m, u8 node, u32 transfer) {
    u32 max_total = 0;
    const AzaharDlpClient::Probe pr = ProbeOf(h, m, &max_total);
    CHECK(pr.all);
    CHECK_EQ(pr.transfer_size, transfer);  // (what the client counts its fragments from)
    bool joined = false;
    Pumping(h, [&] { joined = m.StartSession(h.mac()); });
    CHECK(joined);
    CHECK(PumpUntil(h, 4000, [&] { return h.net.PeerState(node) == RealDlpNet::kAuthed; }));
    CHECK_EQ(h.lobby.ServerAcceptClient(node), 0u);
}

/// The lobby from 8 to 9 with the first passphrase; every client in `ms` has it.
static void PassTo9(RHost& h, std::initializer_list<AzaharDlpClient*> ms) {
    CHECK(PumpUntil(h, 3000, [&] { return h.lobby.server_state() == kSrvPassphrase; }));
    u8 pass[9];
    Pass(1, pass);
    CHECK_EQ(h.lobby.ServerSendPassphrase(pass), 0u);
    CHECK(PumpUntil(h, 4000, [&] { return h.lobby.server_state() == kSrvComplete; }));
    for (AzaharDlpClient* m : ms) {
        CHECK(PumpUntil(h, 2000, [&] { return m->state() == AzaharDlpClient::kComplete; }));
        CHECK(m->passphrase() == std::vector<u8>(pass, pass + 9));
    }
}

/// The fragments the host put on the wire, in the order sent: (destination, fragment number) and whether each is what it must be - the
/// child's bytes at its place, the length of its place (the last one short), its index inside its block.
struct WireFragments {
    std::vector<std::pair<u16, u32>> sent;
    bool shaped = true;
    u32 a3_after_data = 0, probes = 0, labels_low = 0;
};
static WireFragments FragmentsOn(Wire& wire, const std::vector<u8>& child, u32 transfer) {
    WireFragments out;
    bool data = false;
    for (const Wire::Sent& s : wire.All()) {
        if (s.channel != RealDlpNet::kChannelDialogue || s.p.size() < dlp_real::kHeaderBytes) {
            continue;
        }
        if (s.p[0] == 3) {
            out.a3_after_data += data ? 1u : 0u;
        } else if (s.p[0] == 5) {
            ++out.probes;
            out.labels_low += data && s.p[0x0D] < dlp_real::kFirstLabel ? 1u : 0u;
        }
        if (s.p[0] != 4) {
            continue;
        }
        data = true;
        if (s.p.size() < dlp_real::kDataHeaderBytes) {
            out.shaped = false;
            continue;
        }
        const u32 block = LoadBE32(&s.p[0x14]);
        const u32 idx = LoadBE16(&s.p[0x18]), n = LoadBE16(&s.p[0x1A]);
        const u32 f = block * dlp_real::kBlockFragments + idx;
        out.sent.push_back({s.dest, f});
        const bool shaped = idx < dlp_real::kBlockFragments && n == dlp_real::FragmentLength(f, transfer) && n != 0 &&
                            s.p.size() == dlp_real::kDataHeaderBytes + n && static_cast<u64>(f) * 1440u + n <= child.size() &&
                            std::memcmp(s.p.data() + dlp_real::kDataHeaderBytes, child.data() + static_cast<std::size_t>(f) * 1440u, n) == 0;
        out.shaped = out.shaped && shaped;
    }
    return out;
}

/// T2: one Azahar asks for a child of `transfer` bytes; its answers `rtt` ms away.
static void T2_SendOne(u32 transfer, u32 rtt) {
    const u32 total = dlp_real::FragmentsFor(transfer);
    std::printf("T2: Luigi's host sends its child to an Azahar that asks for it: %u bytes, %u fragments, answers %u ms away\n", transfer, total, rtt);
    Sender s(transfer, transfer ^ (rtt << 8));
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    h.net.SetTitleBlock(s.title.get());
    h.net.SetChildFeed(&s.feed);
    AzaharDlpClient m(room, 2, "Azahar");
    m.want_content = true;
    m.rtt_ms = rtt;
    Wire wire(h.con);
    FeedServer server(s.feed, s.file.file());
    Ticker ticker({&h.e(), &m.e()});
    OpenLuigi(h);
    JoinOne(h, m, 2, transfer);
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    const u64 t_sd = platform::NowMs();
    // while it downloads: the lobby in 6, the client listed as starting (6), the adapter says it sends to it
    bool held = true, seen_sending = false;
    const bool installed = PumpUntil(h, 20000 + total * 6, [&] {
        if (!m.installed()) {
            held = held && h.lobby.server_state() == kSrvDistributing && h.ClientExt(2) == kPeerStarting;
            seen_sending = seen_sending || (h.net.Downloading() == 0x01 && h.net.PeerState(2) == RealDlpNet::kSending);
        }
        return m.installed();
    });
    const u32 took = static_cast<u32>(platform::NowMs() - t_sd);
    CHECK(installed);
    CHECK(held);
    CHECK(seen_sending);
    // then START_ACK (the client 7), 8, the passphrase, 9
    CHECK(PumpUntil(h, 3000, [&] { return h.lobby.server_state() == kSrvPassphrase; }));
    CHECK_EQ(h.ClientExt(2), static_cast<u32>(kPeerDistributed));
    CHECK_EQ(h.net.Downloading(), 0u);
    PassTo9(h, {&m});
    // the CIA the client installed is the child's first transfer_size bytes, byte for byte
    const std::vector<u8> got = m.cia();
    CHECK_EQ(got.size(), static_cast<std::size_t>(transfer));
    CHECK(got.size() == transfer && std::equal(got.begin(), got.end(), s.child.begin()));
    CHECK(m.install_ok());
    CHECK(!m.install_mismatch);
    CHECK(!m.no_title_info);
    CHECK_EQ(m.frags_duplicate.load() + m.frags_extra.load() + m.frags_broadcast.load() + m.frags_bad_size.load() + m.frags_block_mismatch.load(), 0u);
    CHECK_EQ(m.dist_restarts.load(), 0u);
    const AzaharDlpClient::LastAck ack = m.last_ack();
    CHECK(ack.taken && ack.finished && !ack.needs && ack.label >= dlp_real::kFirstLabel);
    // the wire: every fragment once, in order, to the client only, each the child's bytes at its place
    const WireFragments w = FragmentsOn(wire, s.child, transfer);
    bool in_order = w.sent.size() == total;
    for (u32 i = 0; i < w.sent.size(); ++i) {
        in_order = in_order && w.sent[i].first == 2 && w.sent[i].second == i;
    }
    CHECK_EQ(static_cast<u32>(w.sent.size()), total);
    CHECK(in_order);
    CHECK(w.shaped);
    CHECK_EQ(w.a3_after_data, 0u);  // (no StartDistribution after the first fragment: the client's counts would start again)
    CHECK_EQ(w.labels_low, 0u);
    // the feed and the plugin's side
    const Feed::Counters c = s.feed.counters();
    CHECK_EQ(c.fragments, total);
    CHECK(c.in_flight_max <= dlp_real::kSendWindow);
    if (rtt >= 100 && total > 4 * dlp_real::kSendWindow) {
        CHECK_EQ(c.in_flight_max, dlp_real::kSendWindow);  // (the window holds the sender: it never runs ahead of the answers)
    }
    CHECK_EQ(s.file.furthest.load(), kCiaAt + transfer);  // nothing read past transfer_size
    CHECK_EQ(s.file.source_transfer.load(), transfer);
    CHECK_EQ(s.file.opens.load(), 1);
    CHECK(WaitMs(1000, [&] { return s.feed.phase() == Feed::kIdle; }));
    CHECK(s.file.Balanced());
    std::vector<Feed::Note> notes;
    CHECK_EQ(Notes(s.feed, &notes), std::string("Start End"));
    CHECK(notes.size() == 2 && notes[0].mac == m.mac() && notes[0].total == total && notes[1].fragments == total);
    CHECK(notes.size() == 2 && notes[0].node == 2 && notes[1].node == 2);  // (the client's node: JoinOne's)
    CHECK_EQ(s.feed.taken(), total);
    // the adapter: nobody ejected for the content, no H3 guest
    CHECK_EQ(h.net.counters().content, 0u);
    CHECK_EQ(h.net.counters().bad, 0u);
    Mac guest = {};
    CHECK(!h.net.TakeContentGuest(&guest));
    std::printf("   installed after %u ms: %u fragments, %u probes on the wire (%u asked again), at most %u in flight\n", took, total, w.probes,
                c.asked_again, c.in_flight_max);
    m.StopSession();
    CHECK_EQ(m.radio_overwritten.load(), 0u);
    CheckModel(m);
    CHECK_RULES();
}

static void T2_Sends() {
    for (u32 transfer : {1000u, 180u * 1440u + 224u, 182u * 1440u, 182u * 1440u + 1u, 364u * 1440u, 364u * 1440u + 700u, 5u * 1024u * 1024u, 32401664u}) {
        T2_SendOne(transfer, 0);
    }
    T2_SendOne(364u * 1440u + 700u, 100);  // 365 fragments, the answers 100 ms away: the window holds the sender
}

/// T4: two Azahar ask: one at a time, the second after the first's last answer.
static void T4_Queue() {
    std::printf("T4: two Azahar ask for the child: one at a time\n");
    const u32 transfer = 500u * 1440u - 77u, total = dlp_real::FragmentsFor(transfer);
    Sender s(transfer, 44);
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    h.net.SetTitleBlock(s.title.get());
    h.net.SetChildFeed(&s.feed);
    AzaharDlpClient a(room, 2, "AzaharA"), b(room, 3, "AzaharB");
    a.want_content = true;
    b.want_content = true;
    Wire wire(h.con);
    FeedServer server(s.feed, s.file.file());
    Ticker ticker({&h.e(), &a.e(), &b.e()});
    OpenLuigi(h, 2);
    JoinOne(h, a, 2, transfer);
    JoinOne(h, b, 3, transfer);
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    bool one_at_a_time = true, both_lined = false, held = true;
    CHECK(PumpUntil(h, 30000, [&] {
        one_at_a_time = one_at_a_time && !(h.net.PeerState(2) == RealDlpNet::kSending && h.net.PeerState(3) == RealDlpNet::kSending);
        both_lined = both_lined || h.net.Downloading() == 0x03;
        if (!(a.installed() && b.installed())) {
            held = held && h.lobby.server_state() == kSrvDistributing;
        }
        return a.installed() && b.installed();
    }));
    CHECK(one_at_a_time);
    CHECK(both_lined);
    CHECK(held);
    PassTo9(h, {&a, &b});
    for (AzaharDlpClient* m : {&a, &b}) {
        const std::vector<u8> got = m->cia();
        CHECK(got.size() == transfer && std::equal(got.begin(), got.end(), s.child.begin()));
        CHECK_EQ(m->frags_duplicate.load() + m->frags_extra.load() + m->frags_broadcast.load() + m->frags_block_mismatch.load(), 0u);
    }
    std::vector<Feed::Note> notes;
    CHECK_EQ(Notes(s.feed, &notes), std::string("Start End Start End"));
    CHECK(notes.size() == 4 && notes[0].mac == notes[1].mac && notes[2].mac == notes[3].mac && notes[0].mac != notes[2].mac);
    CHECK(notes.size() == 4 && (notes[0].mac == a.mac() || notes[0].mac == b.mac()) && (notes[2].mac == a.mac() || notes[2].mac == b.mac()));
    // the wire: all of the first's fragments, then all of the second's
    const WireFragments w = FragmentsOn(wire, s.child, transfer);
    CHECK_EQ(static_cast<u32>(w.sent.size()), 2 * total);
    u32 switches = 0;
    for (std::size_t i = 1; i < w.sent.size(); ++i) {
        switches += w.sent[i].first != w.sent[i - 1].first ? 1u : 0u;
    }
    CHECK_EQ(switches, 1u);
    CHECK(w.shaped);
    CHECK_EQ(s.feed.counters().fragments, 2 * total);
    CHECK_EQ(s.feed.counters().begun, 2u);
    CHECK_EQ(s.file.opens.load(), 2);
    CHECK(WaitMs(1000, [&] { return s.feed.phase() == Feed::kIdle; }));
    CHECK(s.file.Balanced());
    CHECK_EQ(h.net.counters().content, 0u);
    a.StopSession();
    b.StopSession();
    CheckModel(a);
    CheckModel(b);
    CHECK_RULES();
}

/// T4b (the review of 2026-12-08, F1): three Azahar ask. While the first (a, node 2) downloads, c (node 4) gets in line and then b (node 3): the
/// line is oldest first - the stamp of the A4 that put a client in it, never its node - so c is sent the child before b. (With two Azahar the
/// order of the line cannot be told from that of the nodes: the first one that asks starts at once.) b and c keep their A4 until the loop lets
/// them go, c first and then b; the adapter resends the A3 every 400 ms meanwhile.
static void T4b_LineOfThree() {
    std::printf("T4b: three Azahar, two in line while the first downloads, node 4 before node 3: the oldest in line first\n");
    const u32 transfer = 1200u * 1440u - 77u;
    Sender s(transfer, 45);
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    h.net.SetTitleBlock(s.title.get());
    h.net.SetChildFeed(&s.feed);
    AzaharDlpClient a(room, 2, "AzaharA"), b(room, 3, "AzaharB"), c(room, 4, "AzaharC");
    a.want_content = true;
    b.want_content = true;
    c.want_content = true;
    Wire wire(h.con);
    FeedServer server(s.feed, s.file.file());
    Ticker ticker({&h.e(), &a.e(), &b.e(), &c.e()});
    OpenLuigi(h, 3);
    JoinOne(h, a, 2, transfer);
    JoinOne(h, b, 3, transfer);
    JoinOne(h, c, 4, transfer);
    b.answer_dist = false;
    c.answer_dist = false;
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    const u64 t0 = platform::NowMs();
    u64 t_c = 0, t_b = 0;
    bool c_let = false, b_let = false, both_waiting = false;
    CHECK(PumpUntil(h, 60000, [&] {
        const u8 sa = h.net.PeerState(2), sb = h.net.PeerState(3), sc = h.net.PeerState(4);
        if (!c_let && sa == RealDlpNet::kSending) {
            c.answer_dist = true;
            c_let = true;
        }
        if (c_let && !b_let && sc == RealDlpNet::kSendWait) {
            t_c = platform::NowMs() - t0;
            b.answer_dist = true;
            b_let = true;
        }
        if (b_let && t_b == 0 && sb == RealDlpNet::kSendWait) {
            t_b = platform::NowMs() - t0;
        }
        both_waiting = both_waiting || (sa == RealDlpNet::kSending && sb == RealDlpNet::kSendWait && sc == RealDlpNet::kSendWait);
        return a.installed() && b.installed() && c.installed();
    }));
    std::printf("   c in line at %llu ms, b at %llu ms; both waiting while a downloads: %s\n", static_cast<unsigned long long>(t_c),
                static_cast<unsigned long long>(t_b), both_waiting ? "yes" : "no");
    CHECK(both_waiting);  // (b and c in line together while a downloads: the line had to choose)
    PassTo9(h, {&a, &b, &c});
    for (AzaharDlpClient* m : {&a, &b, &c}) {
        const std::vector<u8> got = m->cia();
        CHECK(got.size() == transfer && std::equal(got.begin(), got.end(), s.child.begin()));
        CHECK_EQ(m->frags_duplicate.load() + m->frags_extra.load() + m->frags_broadcast.load() + m->frags_block_mismatch.load(), 0u);
    }
    std::vector<Feed::Note> notes;
    CHECK_EQ(Notes(s.feed, &notes), std::string("Start End Start End Start End"));
    std::string order;
    for (std::size_t i = 0; i < notes.size(); i += 2) {
        order += notes[i].mac == a.mac() ? "a" : notes[i].mac == b.mac() ? "b" : notes[i].mac == c.mac() ? "c" : "?";
    }
    std::printf("   the order of the sends: %s (the oldest in line first: acb)\n", order.c_str());
    CHECK_EQ(order, std::string("acb"));
    // the wire: all of a's fragments, then all of c's, then all of b's
    const WireFragments w = FragmentsOn(wire, s.child, transfer);
    std::string dests;
    for (std::size_t i = 0; i < w.sent.size(); ++i) {
        if (i == 0 || w.sent[i].first != w.sent[i - 1].first) {
            dests += static_cast<char>('0' + w.sent[i].first);
        }
    }
    CHECK_EQ(dests, std::string("243"));
    CHECK(w.shaped);
    CHECK(WaitMs(1000, [&] { return s.feed.phase() == Feed::kIdle; }));
    CHECK(s.file.Balanced());
    a.StopSession();
    b.StopSession();
    c.StopSession();
    CheckModel(a);
    CheckModel(b);
    CheckModel(c);
    CHECK_RULES();
}

/// T5: what goes wrong while it sends.
struct T5Case {
    const char* what;
    int lose_frag;          // a fragment lost on its way to the client
    bool lose_block_answer; // the client's answer to the probe that closes the first block, once
    u32 hold_final_ms;      // the client's answers to the last probe lost for this long (an installation)
    int fail_read_at;       // the plugin's read (from 0) that fails, and every one after it
    int mid;                // 1: the client leaves at 100 fragments; 2: the game ends the lobby there; 3: the game disconnects it there
    Cause stop;             // None: the child installed
};

static void T5_One(const T5Case& k) {
    std::printf("T5: %s\n", k.what);
    const u32 transfer = 400u * 1440u - 300u, total = dlp_real::FragmentsFor(transfer);
    Sender s(transfer, 55);
    s.file.fail_read_at = k.fail_read_at;
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    h.net.SetTitleBlock(s.title.get());
    h.net.SetChildFeed(&s.feed);
    AzaharDlpClient m(room, 2, "Azahar");
    m.want_content = true;
    std::atomic<bool> lost_frag{false}, lost_answer{false};
    std::atomic<u64> first_final{0};
    std::atomic<u32> finals_dropped{0};
    m.con.drop = [&](const WifiPacket& p) {
        Wire::Sent x;
        if (k.lose_frag < 0 || lost_frag || !Wire::Decode(p, &x) || x.channel != 2 || x.p.size() < dlp_real::kDataHeaderBytes || x.p[0] != 4) {
            return false;
        }
        const u32 f = LoadBE32(&x.p[0x14]) * dlp_real::kBlockFragments + LoadBE16(&x.p[0x18]);
        if (f != static_cast<u32>(k.lose_frag)) {
            return false;
        }
        lost_frag = true;
        return true;
    };
    h.con.drop = [&](const WifiPacket& p) {
        Wire::Sent x;
        if (!Wire::Decode(p, &x) || x.channel != 2 || x.p.size() != dlp_real::kFinishAckBytes || x.p[0] != 5) {
            return false;
        }
        const bool finished = x.p[0x14] != 0, needs = x.p[0x15] != 0;
        if (k.lose_block_answer && !lost_answer && finished && needs && LoadBE32(&x.p[0x16]) == 1) {
            lost_answer = true;
            return true;
        }
        if (k.hold_final_ms != 0 && !needs) {
            const u64 now = platform::NowMs();
            u64 first = first_final.load();
            if (first == 0) {
                first_final = now;
                first = now;
            }
            if (now - first < k.hold_final_ms) {
                ++finals_dropped;
                return true;
            }
        }
        return false;
    };
    Wire wire(h.con);
    FeedServer server(s.feed, s.file.file());
    Ticker ticker({&h.e(), &m.e()});
    OpenLuigi(h);
    JoinOne(h, m, 2, transfer);
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    bool acted = false;
    const bool ended = PumpUntil(h, 30000, [&] {
        if (k.mid != 0 && !acted && m.units() >= 100) {
            acted = true;
            if (k.mid == 1) {
                m.StopSession();  // (its session ends: Unbind, Disconnect - the node goes)
            } else if (k.mid == 3) {
                CHECK_EQ(h.lobby.ServerDisconnectClient(2), 0u);  // (the game ejects it: the lobby's Kick)
            } else {
                CHECK_EQ(h.lobby.ServerFinalize(), 0u);
            }
        }
        return k.stop == Cause::None ? m.installed() && h.lobby.server_state() == kSrvPassphrase : s.feed.counters().stopped != 0;
    });
    CHECK(ended);
    const WireFragments w = FragmentsOn(wire, s.child, transfer);
    CHECK(w.shaped);
    std::vector<Feed::Note> notes;
    if (k.stop == Cause::None) {
        const std::vector<u8> got = m.cia();
        CHECK(got.size() == transfer && std::equal(got.begin(), got.end(), s.child.begin()));
        CHECK_EQ(static_cast<u32>(w.sent.size()), total);  // (no fragment sent again)
        CHECK_EQ(m.frags_duplicate.load(), 0u);
        CHECK(s.feed.counters().asked_again >= (k.hold_final_ms != 0 ? 2u : 1u));
        CHECK(k.lose_block_answer ? lost_answer.load() : finals_dropped.load() >= 2u);
        PassTo9(h, {&m});
        CHECK_EQ(Notes(s.feed, &notes), std::string("Start End"));
        std::printf("   installed; %u probes asked again\n", s.feed.counters().asked_again);
    } else {
        CHECK(!m.installed());
        CHECK_EQ(Notes(s.feed, &notes), std::string("Start Stop"));
        CHECK(notes.size() == 2 && notes[1].cause == k.stop && notes[1].mac == m.mac());
        u32 past_block = 0;
        for (const auto& f : w.sent) {
            past_block += f.second >= dlp_real::kBlockFragments ? 1u : 0u;
        }
        if (k.stop == Cause::Lost) {
            CHECK_EQ(past_block, 0u);  // (seen at the block's end: nothing of the next block went)
            CHECK_EQ(m.units(), dlp_real::kBlockFragments - 1);
        }
        if (k.stop == Cause::Read) {
            CHECK(w.sent.size() <= static_cast<std::size_t>(k.fail_read_at) * dlp_real::kFeedHalfFragments);
        }
        if (k.stop == Cause::Lost || k.stop == Cause::Read || k.stop == Cause::Kicked) {
            CHECK(PumpUntil(h, 2000, [&] { return m.e().status() != NetworkStatus::ConnectedAsClient; }));  // (ejected)
        }
        CHECK_EQ(h.net.counters().content, 0u);  // (stopped, not refused: not the content's ejection)
        Mac guest = {};
        CHECK(!h.net.TakeContentGuest(&guest));
        if (k.mid != 2) {
            PassTo9(h, {});  // (the lobby goes on without it)
        }
        std::printf("   stopped (%u fragments sent, the client has %u)\n", static_cast<u32>(w.sent.size()), m.units());
    }
    CHECK_EQ(h.net.Downloading(), 0u);
    CHECK(WaitMs(1000, [&] { return s.feed.phase() == Feed::kIdle; }));
    CHECK(s.file.Balanced());
    m.StopSession();
    CheckModel(m);
    CHECK_RULES();
}

static void T5_Faults() {
    static const T5Case kCases[] = {
        {"a fragment lost on the way (100): seen at the block's end, stopped", 100, false, 0, -1, 0, Cause::Lost},
        {"the answer to the block's probe lost: asked again, nothing sent twice", -1, true, 0, -1, 0, Cause::None},
        {"the plugin's read fails half way: stopped", -1, false, 0, 10, 0, Cause::Read},
        {"the client leaves half way", -1, false, 0, -1, 1, Cause::Gone},
        {"the game disconnects it half way (the lobby's Kick)", -1, false, 0, -1, 3, Cause::Kicked},
        {"the lobby closed half way: the feed given back", -1, false, 0, -1, 2, Cause::Closed},
        {"the last answer 5 s late (an installation): asked again, no stop", -1, false, 5000, -1, 0, Cause::None},
    };
    for (const T5Case& k : kCases) {
        T5_One(k);
    }
}

/// T6 and T8: the conditions of the send fail - today's ejection (its count, its H3 guest), and a note of why if there is a feed.
static void Refused(const char* what, int kind, Cause want) {
    std::printf("T8: %s: today's ejection\n", what);
    const u32 transfer = 50u * 1440u - 3u;
    Sender s(transfer, 80 + kind, kind == 0 || kind == 9);  // (kind 1: nothing published; 2..8 publish their own below)
    if (kind == 2) {
        s.feed.Publish(ChildSource(kKirbyTdGame, kCiaAt, transfer, kLuigiLow));
    } else if (kind == 3) {
        s.feed.Publish(ChildSource(kLuigiGame, kCiaAt, transfer, kLuigiLow ^ 0x100u));
    } else if (kind == 4) {
        s.feed.Publish(ChildSource(kLuigiGame, kCiaAt, transfer + 1u, kLuigiLow));
    } else if (kind >= 5 && kind <= 8) {
        s.feed.Publish(ChildSource(kLuigiGame, kCiaAt, transfer, kLuigiLow));
    }
    s.file.fail_open = kind == 5;
    s.file.fail_alloc = kind == 6;
    s.file.size_cut = kind == 7 ? 0x2021u : 0u;  // (the image one byte shorter than cia_at + transfer_size)
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    if (kind != 9) {
        h.net.SetTitleBlock(s.title.get());  // (T6, kind 9: after the probe)
    }
    if (kind != 0) {
        h.net.SetChildFeed(&s.feed);
    }
    AzaharDlpClient m(room, 2, "Azahar");
    m.want_content = true;
    FeedServer server(s.feed, s.file.file());
    server.Hold(kind == 8);  // (the plugin's thread never serves: the open never comes)
    Ticker ticker({&h.e(), &m.e()});
    OpenLuigi(h);
    if (kind == 9) {
        u32 max_total = 0;
        const AzaharDlpClient::Probe pr = ProbeOf(h, m, &max_total);
        CHECK(pr.all);
        CHECK_EQ(pr.transfer_size, 0u);  // (a group without the title: zeros)
        h.net.SetTitleBlock(s.title.get());  // (the plugin's thread read it after that group went)
        bool joined = false;
        Pumping(h, [&] { joined = m.StartSession(h.mac()); });
        CHECK(joined);
        CHECK(PumpUntil(h, 4000, [&] { return h.net.PeerState(2) == RealDlpNet::kAuthed; }));
        CHECK_EQ(h.lobby.ServerAcceptClient(2), 0u);
    } else {
        JoinOne(h, m, 2, transfer);
    }
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    const u64 t_sd = platform::NowMs();
    CHECK(PumpUntil(h, 9000, [&] { return h.lobby.server_state() == kSrvPassphrase; }));
    const u32 to8 = static_cast<u32>(platform::NowMs() - t_sd);
    CHECK_EQ(h.net.counters().content, 1u);
    Mac guest = {};
    CHECK(h.net.TakeContentGuest(&guest));
    CHECK(guest == m.mac());
    CHECK(!h.net.TakeContentGuest(&guest));
    CHECK(PumpUntil(h, 2000, [&] { return m.e().status() != NetworkStatus::ConnectedAsClient; }));  // (ejected)
    CHECK_EQ(m.received(4, 1), 0u);  // not one fragment
    CHECK(!m.installed());
    CHECK_EQ(h.Total(), 0u);
    std::vector<Feed::Note> notes;
    const std::string said = Notes(s.feed, &notes);
    if (kind == 0) {
        CHECK_EQ(said, std::string(""));
        CHECK_EQ(s.file.open_calls.load(), 0);
    } else {
        CHECK_EQ(said, std::string("Refuse"));
        CHECK(notes.size() == 1 && notes[0].cause == want && notes[0].mac == m.mac());
        CHECK(notes.size() == 1 && notes[0].node == 2);  // (the refused client's node, for the log: JoinOne's)
        CHECK_EQ(s.file.open_calls.load(), kind >= 5 && kind <= 7 ? 1 : 0);
        if (kind == 8) {
            CHECK(to8 >= dlp_real::kFeedOpenMs);
        }
    }
    server.Hold(false);
    CHECK(WaitMs(1000, [&] { return s.feed.phase() == Feed::kIdle; }));
    CHECK(s.file.Balanced());
    CHECK_EQ(h.net.Downloading(), 0u);
    PassTo9(h, {});
    std::printf("   state 8 %u ms after StartDistribution\n", to8);
    m.StopSession();
    CheckModel(m);
    CHECK_RULES();
}

static void T6_Untitled() {
    std::printf("T6: a group of the announcement went out without the title\n");
    Refused("the title given after the client's probe", 9, Cause::Untitled);
}

static void T8_Fallbacks() {
    Refused("no feed", 0, Cause::None);
    Refused("nothing published", 1, Cause::NoSource);
    Refused("a game that does not send (the dialect's)", 2, Cause::Game);
    Refused("another child", 3, Cause::Child);
    Refused("another size", 4, Cause::Size);
    Refused("the plugin cannot open the file", 5, Cause::Open);
    Refused("no memory for the ring", 6, Cause::Memory);
    Refused("a file shorter than the child", 7, Cause::Short);
    Refused("an open that never comes", 8, Cause::Open);
}

/// T10 (the review of 2026-12-08, R1): HOME on an Old 3DS host in the middle of a send. At SWAP_ENTER the gate of the plugin's threads closes
/// (azl/swap_gate.hpp) and the network thread stops in front of its next socket call: a frame the Pump puts in the room client's queue after that
/// waits there the whole HOME, and the queue throws it away as stale at the resume (it keeps an expendable frame 1 s: azl/tx_queue.hpp). The
/// client would miss it, and the send would end Lost at the block's end. So once the gate is closed the adapter puts no new fragment and no new
/// probe on the way. Here the gate closes in the middle of a Pump, as another thread closes it: right as the 104th fragment goes on the wire,
/// one after which a probe is due - neither that probe nor the next fragment goes; then the Pump goes on running for 2.5 s (the PC's room passes
/// no gate) and nothing new goes either. Once the gate opens the send goes on where it was: the child installed whole, nothing sent twice. (On a
/// New 3DS the gate is never on: T2.)
static void T10_HomeOnOld() {
    std::printf("T10: HOME on an Old 3DS host in the middle of a send: nothing new once the gate is closed, then the send goes on\n");
    const u32 transfer = 400u * 1440u - 300u, total = dlp_real::FragmentsFor(transfer);
    constexpr u32 kAt = 13 * dlp_real::kProbeEvery;  // (the gate closes as the 104th fragment goes: a probe is due after it)
    static_assert(kAt < dlp_real::kBlockFragments && kAt % dlp_real::kProbeEvery == 0, "a fragment of the first block after which a probe is due");
    Feed::Counters at_close = {};  // (what the feed and the adapter had counted as the gate closed: before the hook's owner, which outlives it)
    u32 finishes_at_close = 0;
    std::atomic<bool> closed_now{false};
    Sender s(transfer, 66);
    g_rules.Reset();
    MockRoom room;
    RHost h(room, 1, "Host");
    h.net.SetTitleBlock(s.title.get());
    h.net.SetChildFeed(&s.feed);
    AzaharDlpClient m(room, 2, "Azahar");
    m.want_content = true;
    Wire wire(h.con);
    // SWAP_ENTER right as fragment kAt - 1 goes on the wire: on the network thread, inside the Pump (SendDialogue), before the feed counts it and
    // before the probe after it - the moment another thread may close the gate at
    const std::function<void(const WifiPacket&)> to_wire = h.con.sniff;
    h.con.sniff = [&s, &h, &at_close, &finishes_at_close, &closed_now, to_wire](const WifiPacket& w) {
        to_wire(w);
        Wire::Sent f;
        if (!closed_now.load() && Wire::Decode(w, &f) && f.channel == RealDlpNet::kChannelDialogue && f.p.size() >= dlp_real::kDataHeaderBytes &&
            f.p[0] == 4 && LoadBE32(&f.p[0x14]) * dlp_real::kBlockFragments + LoadBE16(&f.p[0x18]) + 1 == kAt) {
            at_close = s.feed.counters();
            finishes_at_close = h.net.counters().finish;
            __atomic_store_n(&g_swap_gate.closed, 1u, __ATOMIC_SEQ_CST);  // SWAP_ENTER
            closed_now = true;
        }
    };
    FeedServer server(s.feed, s.file.file());
    Ticker ticker({&h.e(), &m.e()});
    OpenLuigi(h);
    JoinOne(h, m, 2, transfer);
    // an Old 3DS: the gate is on (ctr/swap_gate.cpp, InitSwapGate). No thread of this test makes a socket call through it: the park is a guard.
    g_swap_gate.park = [] { Sleep(1); };
    g_swap_gate.on = 1;
    CHECK_EQ(h.lobby.ServerStartDistribution(), 0u);
    CHECK(PumpUntil(h, 20000, [&] { return closed_now.load(); }));
    PumpUntil(h, 2500, [] { return false; });  // the HOME menu, longer than a probe waits for its answer (2 s); the Pump runs all along
    const Feed::Counters home = s.feed.counters();
    std::printf("   the gate closed as fragment %u went (%u counted, %u probes); after it, while closed: %u fragments, %u probes\n", kAt, at_close.fragments,
                at_close.probes, home.fragments - at_close.fragments, home.probes - at_close.probes);
    CHECK_EQ(at_close.fragments, kAt - 1);   // (the fragment on the wire as the gate closed, not counted yet)
    CHECK_EQ(home.fragments, kAt);           // (it, and nothing after it ...)
    CHECK_EQ(home.probes, at_close.probes);  // (... not the probe due after it, none asked again)
    CHECK_EQ(static_cast<u32>(h.net.counters().finish), finishes_at_close);
    CHECK_EQ(home.stopped, 0u);
    CHECK(h.net.PeerState(2) == RealDlpNet::kSending);
    __atomic_store_n(&g_swap_gate.closed, 0u, __ATOMIC_SEQ_CST);  // SWAP_EXIT
    const bool installed = PumpUntil(h, 20000, [&] { return m.installed() && h.lobby.server_state() == kSrvPassphrase; });
    g_swap_gate.on = 0;  // (a New 3DS again for what follows)
    g_swap_gate.park = nullptr;
    CHECK(installed);
    PassTo9(h, {&m});
    const std::vector<u8> got = m.cia();
    CHECK(got.size() == transfer && std::equal(got.begin(), got.end(), s.child.begin()));
    const WireFragments w = FragmentsOn(wire, s.child, transfer);
    bool in_order = w.sent.size() == total;
    for (u32 i = 0; i < w.sent.size(); ++i) {
        in_order = in_order && w.sent[i].first == 2 && w.sent[i].second == i;
    }
    CHECK_EQ(static_cast<u32>(w.sent.size()), total);  // (nothing sent again after the resume)
    CHECK(in_order);
    CHECK(w.shaped);
    CHECK_EQ(m.frags_duplicate.load(), 0u);
    std::vector<Feed::Note> notes;
    CHECK_EQ(Notes(s.feed, &notes), std::string("Start End"));
    CHECK(WaitMs(1000, [&] { return s.feed.phase() == Feed::kIdle; }));
    CHECK(s.file.Balanced());
    std::printf("   installed after the resume; %u probes asked again\n", s.feed.counters().asked_again);
    m.StopSession();
    CheckModel(m);
    CHECK_RULES();
}

int main() {
    std::printf("dlp_real_net_test: the host of the real Download Play in front of Azahar's client\n");
    X1_ModelsAgree();
    X2_ModelFaults();
    R1_Sequence(0, true);
    R1b_Announcement();
    for (u32 rtt : {100u, 300u, 500u}) {
        R1_Sequence(rtt, true);
    }
    R1_Sequence(700, false);
    R5_Losses();
    R6b_ThirdConsole();
    R7_Rejoin(100);
    R7_Rejoin(2000);
    R9_Malformed();
    R12_Full();
    R14_Idempotent();
    R14b_FinalsBounded();
    Release_Paths();
    H5_Wait();
    FEED_Alone();
    T2_Sends();
    T4_Queue();
    T4b_LineOfThree();
    T5_Faults();
    T6_Untitled();
    T8_Fallbacks();
    T10_HomeOnOld();
    // (rig helpers this binary has no use for)
    (void)&Join;
    (void)&FindGroup;
    (void)&OpenLobby;
    (void)&CliNode;
    (void)&CliState;
    (void)&LobbyFrame;
    (void)&EngineClean;
    (void)&Engines;
    (void)&MakeBeacon;
    (void)&Settle;
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
