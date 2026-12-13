// The adapter of the REAL Download Play (1.1.3, DlpGameMode::RealDlp): LobbyNet (azl/dlp_lobby.hpp) realised on a UdsEngine that speaks
// on the wire the Download Play Azahar emulates - the "fake client" case, every player has the game, nothing is downloaded; 1.1.5: a host
// also sends its child to an Azahar that asks for it (below), a console never receives one - instead of the dialect of EngineLobbyNet. The
// lobby above it (DlpLobby, its states, its graces) is the same object; only the wire changes.
// Design: analysis/luigi-azahar-2026-11-09/PROGETTO-DLP-VERO-1.1.3.md, sections 4 (the host), 5 (the searcher), 6.3/6.4 (threads,
// memory); the bytes are azl/dlp_real_wire.hpp's.
//
// THE HOST (phase F3). HostOpen takes the engine (InitializeForLobby), hosts the real Download Play's network (BeginHostingDlp: the
// Download Play's ids, NO application data) and binds channel 2 for every node. Then the network thread's Pump:
//   - the announcement, a group of 5 frames on channel 1 to 0xFFFF, ONLY while the host accepts and a spectator is connected (a
//     searcher reads it as a spectator: Azahar's client, and ours in F4): a group at once when a spectator comes, then one every
//     kAnnounceMs, ONE frame per Pump (the network thread holds the hub's mutex that the game threads wait for);
//   - per client node (2..the title's ceiling) the dialogue: Auth (A1) as soon as the node is in, StartDistribution (A3) when the lobby says START,
//     FinishContentUpload (A5) at its answer, then a START_ACK for the lobby; the final with the passphrase (A7) when the lobby says GO,
//     the notice (A8) every kNoticeMs, and at its answer (A9) a GO_ACK for the lobby. Each packet is resent on its own timer.
// The lobby's Send(START / GO) only records what it wants (no frame leaves on the caller's thread: a game thread runs StartDistribution
// and SendWirelessRebootPassphrase); it is idempotent: a START or a GO repeated every 200 ms changes nothing, and the FIRST passphrase is
// the one sent (the game calls BeginGame again and again with new ones; nobody checks it). The answers come back to the lobby as the
// dialect's START_ACK / GO_ACK through Receive(), from the node that earned them.
// A client that asks for the content (a download: Azahar's Download Play application, which has no child) is SENT the child (1.1.5) when the
// plugin gave a feed that offers it (SetChildFeed, azl/dlp_child_feed.hpp: a game that sends, the child and the size the announcement carried,
// no group of it without the title): one such client at a time, the others wait in line (kSendWait), the lobby holds its state 6 meanwhile
// (Downloading); otherwise it is ejected, as before. A packet that is not what its kind needs is counted, never acted on; nothing here reads
// past what the engine gave.
//
// THE SEARCHER (phase F4, design 5). A searcher learns what a host offers only as a SPECTATOR of its network (the announcement is not in
// the beacon). ScanOpen takes nothing (the engine files the beacons of the real Download Play's kind, SetLobbyBeaconKind in the
// constructor); the network thread's Pump then probes, one host at a time, every host whose beacon is fresh and that it does not know yet:
//   - it takes the engine (InitializeForLobby) for the probe ONLY, connects as a spectator (ConnectBeginDlp, the beacon's channel), turns
//     the client's foreign-lobby filter on (two hosts of the Download Play in one room are both node 1 and both send on channel 1), binds
//     channel 1 from node 1 and collects the 5 frames of a group (at most kPullsPerProbe per Pump); with the 5, the host's name is node 1's;
//   - the host goes into a cache of kProbeCache entries: verified (its child title id, max_nodes, name), ignored (a malformed frame, or no
//     frame at all in kProbeCollectMs, until the next ScanOpen, as Azahar), or to be tried again after kProbeRetryMs (no answer to the
//     connection within kProbeConnectMs: Azahar does not ignore those either);
//   - then Unbind (on the network thread), DisconnectNetwork, Release (the engine given back, the filter off).
// ScanRead lists the verified hosts whose beacon is fresh, of any game (the lobby filters by game; a host of another game stays in the cache
// and is not probed again, until a new host needs its entry: a full cache keeps only the hosts the lobby wants, ScanWanted). ScanClose ends
// a probe and empties the cache. ConnectBegin takes the engine, connects as a client on the channel
// of the host's beacon (the engine's table of beacons, never the probe's cache: a join after StopScan needs nothing of the scan), binds
// channel 2 from node 1 and turns the filter on for the session. The Pump answers the host at once, whatever the lobby's state (A2 to the
// Auth, A4 without content to StartDistribution, A6 to the Finish, A9 to the notice); StartDistribution becomes the lobby's START and the
// final its GO with the passphrase (the FIRST final's), each handed once through Receive(); the lobby's START_ACK / GO_ACK send nothing.
// Disconnect = Release.
//
// IN THE PLUGIN (phase F5). Only a game whose Download Play column (azl/title_rules.hpp) says DlpGameMode::RealDlp gets one: the plugin makes it
// once, at start, and gives it to its DlpHub as the lobby's network (the backend; every other game keeps the hub's own EngineLobbyNet and never
// has one of these). The hub pumps it on the network thread (its Tick: this Pump, then the lobby's) and asks it whether the engine is held
// (Holds); on a game thread with no network thread (the hub's RunHere at the game's nwm::UDS Initialize) only Holds, ScanClose, Disconnect and
// HostClose = Release run.
//
// THREADS. As EngineLobbyNet: nothing here is thread-safe, the caller serialises every call (Pump included) with ONE mutex; the engine
// takes its own lock inside each call. On a game thread the lobby calls only the clock, HostOpen / HostUpdate / HostClose / Kick, Send /
// Receive (no frame), Members / ReadNode / MyNode, ScanOpen / ScanClose / ScanRead / ConnectBegin / ConnectPoll / Disconnect (no frame
// of the dialogue: the connection's handshake is the engine's) and, with the hub's RunHere, HostClose / Disconnect = Release. Nothing blocks.
// EIGHT PLAYERS (2026-11-13, Mario Kart 7). The table of dialogues holds host + 7 clients (kRealPlayers = the lobby's kMaxPlayers); how many
// of them a game may have is the ceiling of ITS title (SetPlayers, from the Download Play column of its row of azl/title_rules.hpp through the plugin's MakeRealDlpHub: the same
// number the lobby above has in LobbyConfig::max_players): four for an adapter nobody told - Luigi's Mansion, whose host still refuses a
// network of more than four and walks three dialogues, as before - and eight for Mario Kart 7, whose creator asks for seven clients. The
// capture of eight Azahar that is the contract of that game: analysis/mk7-azahar-2026-11-13 (Tests/dlp_real_mk7_golden.inc, Tests/dlp_real_mk7_test.cpp).
// MEMORY. One object (heap, once, only for a game of that mode), about 1.8 KB: the one frame buffer (kBufferBytes), the probes' cache
// (kProbeCache x 36), the dialogues (kRealClients x 12) and some words. No allocation of its own; the engine allocates as it does for the games (the ring of a bind: 2 KB for
// the dialogue, 8 KB for a probe only while it lasts; a WifiPacket per SendTo).
// THE TITLE (2026-11-14, Mario Party: Island Tour). A host of the real Download Play announces the child's names, icon and sizes; ours
// carries zeros there unless the plugin gives the adapter a block for it (SetTitleBlock: azl/dlp_title_block.hpp, 5 KB that the PLUGIN
// reads and keeps, once, only for the games listed there). The adapter keeps the pointer and a flag: nothing of it for Luigi's Mansion
// and Mario Kart 7, whose frames stay what their captures' tests hold.
#pragma once

#include <atomic>

#include "azl/dlp_child_feed.hpp"
#include "azl/dlp_child_wait.hpp"
#include "azl/dlp_lobby.hpp"
#include "azl/dlp_real_wire.hpp"
#include "azl/uds_engine.hpp"

namespace azl {

namespace dlp_children {
struct Table;  // azl/dlp_children.hpp: the children the app prepared (1.1.4, G1/G2: the Download Play application only)
}

// >>> game-thread code (Tests/policy_check.sh: no printf family, no Log()/DebugEvent() with a format, no big buffer)

class RealDlpNet final : public LobbyNet {
public:
    // Times (ms), design 4.5.
    static constexpr u32 kAnnounceMs = 500;       // a group of the announcement (Azahar's interval; here only with a spectator)
    static constexpr u32 kAuthResendMs = 300;     // A1 until the AuthAck (Azahar's client takes one packet per 100 ms then)
    static constexpr u32 kDistResendMs = 400;     // A3 until its answer (Azahar sends it once; we resend it)
    static constexpr u32 kFinishResendMs = 200;   // A5 until its answer
    static constexpr u32 kNoticeMs = 100;         // A8 while the final waits for its answer
    static constexpr u32 kFinalResendMs = 500;    // A7 again ...
    static constexpr u32 kFinalTries = 4;         // ... at most 4 times in all (the last at +1500 ms, inside the lobby's 2000)
    static constexpr u32 kPumpMs = 10;            // the fastest rate of the network work
    static constexpr u32 kPullsPerPump = 4;       // packets of channel 2 taken per Pump
    static_assert((kFinalTries - 1) * kFinalResendMs < DlpLobby::kGoGraceMs, "every final leaves before the lobby's GO grace ends");
    static_assert(kAuthResendMs < DlpLobby::kStartGraceMs && kDistResendMs * 2 < DlpLobby::kStartGraceMs,
                  "at least two A3 before the lobby's START grace ends");
    // The wire.
    static constexpr u8 kChannelAnnounce = 1;     // host -> 0xFFFF, the spectators
    static constexpr u8 kChannelDialogue = 2;     // host <-> client, unicast
    static constexpr u32 kHostBind = 0x44;        // the id of the host's bind (a bind id of the plugin's own: the game has none here)
    static constexpr u32 kDialogueRing = 2048;    // its ring
    static constexpr u32 kPullMax = 0xFFFF;       // what PullPacket may take out: any length a frame can say, so none stays stuck
    static constexpr u16 kBlockClients = 0x2;     // UDSNETATTR_DISABLE_CONNECT
    static constexpr u8 kPassphraseOffset = 2;    // the passphrase in the dialect's GO message {3, 9, nine bytes}
    static_assert(dlp_real::kPassphraseBytes == kPassphraseSize, "the GO message carries the final's nine bytes");
    // The searcher (design 5.2, 5.4).
    static constexpr u32 kProbeEveryMs = 20;      // a new probe is looked for at most this often
    static constexpr u32 kProbeFreshMs = 400;     // a host is probed only while its beacon is this fresh (the lobby's own freshness)
    static constexpr u32 kProbeConnectMs = 3000;  // the spectator's connection (Azahar waits as long)
    static constexpr u32 kProbeCollectMs = 1500;  // the 5 frames from the bind (Azahar 1000; a group every 500 ms: at least two groups)
    static constexpr u32 kProbeRetryMs = 5000;    // a host that did not answer the connection is tried again after this
    static constexpr u32 kPullsPerProbe = 2;      // frames of the announcement taken per Pump (1.5 KB each, under the hub's mutex)
    static constexpr u32 kProbeCache = UdsEngine::kHeardLobbies;  // hosts known (as many as the engine remembers)
    // The adapter's table of dialogues holds what the lobby's tables hold, host + 7 clients (Mario Kart 7, whose capture of eight Azahar
    // is the contract: Tests/dlp_real_mk7_golden.inc). What ONE game may use of it is players_, the ceiling of its title (SetPlayers):
    // four unless the plugin says more, so Luigi's Mansion (which asks for ONE client) keeps a host that refuses a network of more than
    // four and loops over three dialogues, as when the table itself held three.
    static constexpr u32 kRealPlayers = kMaxPlayers;
    static constexpr u32 kRealClients = kRealPlayers - 1;
    static_assert(kRealPlayers == 8 && kRealClients == kMaxClients, "the real Download Play: host + 7 clients, the lobby's own tables");
    static constexpr u32 kProbeBind = 0x45;       // the probe's bind (channel 1 from node 1)
    static constexpr u32 kProbeRing = 8192;       // its ring: more than a group (6576 B), only for the probe
    static constexpr u32 kSessionBind = 0x46;     // the session's bind (channel 2 from node 1)
    static constexpr u16 kHostNode = 1;
    static_assert(kProbeRing >= dlp_real::kAnnounceGroupBytes, "the probe's ring holds a whole group of the announcement");
    static_assert(kProbeCollectMs >= 2 * kAnnounceMs + kPumpMs, "a probe sees two groups of an Azahar host before it gives up");

    /// What the host has done, for the tests and the log (saturating u16).
    struct Counters {
        u16 announce;   // frames of the announcement sent
        u16 auth;       // A1
        u16 dist;       // A3
        u16 finish;     // A5
        u16 final;      // A7
        u16 notice;     // A8
        u16 bad;        // packets of channel 2 refused (format, sender)
        u16 ignored;    // well-formed packets that came in a state that does not take them (a late copy)
        u16 content;    // clients ejected because they asked for the content
        // the searcher
        u16 probes;     // probes begun (a spectator's connection asked)
        u16 verified;   // probes that read the 5 frames
        u16 ignored_hosts;  // hosts put on the ignored list (a malformed frame, or nothing)
        u16 answers;    // answers sent to a host (A2, A4, A6, A9)
        u16 host_bad;   // packets of the session refused (format, sender)
    };

    /// `engine` outlives the adapter; it is the game's, and the game is of this mode for the whole session: its beacons are filed as the
    /// real Download Play's from now on (design 5.1). Out of line (Sources/azl/dlp_real_net.cpp): the plugin makes the adapter once, and the
    /// chain test of the plugin's ELF (Tests/chain_sim) builds one with it.
    explicit RealDlpNet(UdsEngine* engine);
    RealDlpNet(const RealDlpNet&) = delete;
    RealDlpNet& operator=(const RealDlpNet&) = delete;

    u64 NowMs() override;
    u64 NowTicks() override;
    // creator
    bool HostOpen(const HostAnnounce& a, u8 channel, const Identity& me) override;
    void HostUpdate(const HostAnnounce& a) override;
    void HostClose() override;
    void Kick(u8 node) override;
    // searcher (phase F4)
    bool ScanOpen() override;
    void ScanClose() override;
    bool ScanRead(u32 index, HeardGroup* out) override;
    void ScanWanted(const Mac& host) override;  // (1.1.5: the lobby keeps it - a verified host stays in the cache while its game wants it)
    bool ConnectBegin(const Mac& host, const Identity& me) override;
    int ConnectPoll() override;
    void Disconnect() override;
    // both
    u8 MyNode() override;
    u32 Members(u8 (&nodes)[kMaxPlayers]) override;
    bool ReadNode(u8 node, NodeEntry* out) override;
    bool Send(u8 to_node, const u8* data, u32 size) override;
    bool Receive(u8* from_node, u8* data, u32 capacity, u32* size) override;

    /// The network work (the network thread, under the caller's mutex): at most once per kPumpMs. Bounded: one frame of the
    /// announcement, kPullsPerPump packets taken, one packet per client (the client the child is sent to: dlp_real::kSendPerPump fragments and
    /// their probes). The hub calls it in its Tick, before the lobby's pump (LobbyNet::Pump).
    void Pump() override;
    /// True while the adapter holds the engine (it initialised it and has not given it back): the hub's EngineHeld (LobbyNet::Holds).
    bool Holds() const override {
        return held_;
    }
    /// Who the probes are (a spectator's NodeInfo: nobody shows it; the plugin gives the lobby's identity). HostOpen and ConnectBegin take
    /// the lobby's own.
    void SetIdentity(const Identity& me) {
        me_ = me;
    }
    /// The ceiling of players of this game's title, host included, as its configuration says it (LobbyConfig::max_players: 0 = four,
    /// TitlePlayers): the plugin gives the row's, once, before the first command (MakeRealDlpHub). An adapter nobody told is a title of four.
    void SetPlayers(u8 said) {
        players_ = static_cast<u8>(TitlePlayers(said));
    }
    u32 players() const {
        return players_;
    }
    /// The title of this game's child for the announcement: given ONCE, by the plugin's own thread when it has read it, never changed
    /// and never taken back (the block lives as long as the adapter). Until then - and for ever for a game nobody gives one - the
    /// announcement carries zeros there. From any thread: the Pump looks at the pointer when a group starts.
    void SetTitleBlock(const dlp_real::TitleBlock* title) {
        title_.store(title, std::memory_order_release);
    }
    bool titled() const {
        return title_.load(std::memory_order_acquire) != nullptr;
    }
    /// 1.1.4 (G1, the system's Download Play application only): the book of dlp:CLNT this adapter's searcher feeds - Collect notes the title and
    /// the sizes of every frame 0 it reads - and that DlpService finds through the lobby's network (ClntBook). Given once, before the first command,
    /// by the plugin's MakeClntHub; every other adapter has none. The book is told where the table of the children is published (SetChildren).
    void SetClntBook(DlpClntBook* book);
    DlpClntBook* ClntBook() override {
        return clnt_book_;
    }
    /// The table of the children the app prepared (azl/dlp_children.hpp, contract K3): made by the plugin's thread from the index, published once
    /// and never taken back; until then (and for ever with no memory for it) null, and every host is Unknown. From any thread.
    void SetChildren(const dlp_children::Table* table) {
        children_.store(table, std::memory_order_release);
    }
    const dlp_children::Table* children() const {
        return children_.load(std::memory_order_acquire);
    }
    /// 1.1.4 (H5): the host waits, in its state 9, for the guests that came through the system's Download Play application and left the room to
    /// start their child (azl/dlp_child_wait.hpp). Given once by the plugin, before the first command (MakeRealDlpHub: a game that hosts the real
    /// Download Play); off for every adapter nobody told. Only a guest the room lists in the Download Play application at its final is waited for
    /// (UdsEngine::InDownloadPlay): a guest that plays the game itself never is.
    void SetChildWait(bool on) {
        wait_.SetOn(on);
    }
    bool child_wait_on() const {
        return wait_.on();
    }
    /// LobbyNet (the lobby in its state 9, under the hub's mutex; the hub, to stay active): the clients still awaited, bit s = node s + 2.
    u8 ChildrenAwaited() const override {
        return wait_.Awaited();
    }
    /// 1.1.5: the feed of the child (azl/dlp_child_feed.hpp), the plugin's: given once, before the first command (Plugin::EarlyInit, with the hub,
    /// for a game that sends its child); none = every client that asks for the content is ejected, as before. The adapter speaks its network's
    /// side only.
    void SetChildFeed(dlp_real::ChildFeed* feed) {
        feed_ = feed;
    }
    /// LobbyNet (the lobby in its state 6, under the hub's mutex): the clients the child is being sent to or that wait for it, bit s = node s + 2.
    u8 Downloading() const override {
        return Line(nullptr);
    }
    /// How the last wait ended, once per wait (the plugin's thread, for its log line; no MAC): false if none ended since the last call.
    bool TakeChildWaitEnd(dlp_real::ChildWait::End* out);
    /// 1.1.4 (H3): the MAC of a guest the host ejected because it asked for the content and the host could not send it (no feed, or a condition
    /// of azl/dlp_child_feed.hpp false: 1.1.5), one per call, oldest first, for the plugin's thread to name it on the screen (never in the log).
    /// False if none.
    /// Up to kContentQueue guests between two calls; more are dropped (the count of count_.content still has them).
    bool TakeContentGuest(Mac* out);
    static constexpr u32 kContentQueue = 4;
    /// What the cache knows of `host` (tests): kHeardNone, kHeardVerified, kHeardIgnored, kHeardRetry.
    u8 HeardState(const Mac& host) const;
    static constexpr u8 kHeardNone = 0;
    static constexpr u8 kHeardVerified = 1;
    static constexpr u8 kHeardIgnored = 2;
    static constexpr u8 kHeardRetry = 3;
    /// True while a probe holds the engine (tests).
    bool Probing() const {
        return probe_.st != kProbeIdle;
    }
    const Counters& counters() const {
        return count_;
    }
    /// The state of a client's dialogue (tests): see the k* constants below; node 2..the title's ceiling.
    u8 PeerState(u8 node) const {
        return node >= 2 && node <= players_ ? peers_[node - 2].st : 0;
    }

    // The dialogue of one client (design 4.4).
    static constexpr u8 kFree = 0;      // no node, or a node the Pump has not seen yet: A1 at once
    static constexpr u8 kAuthWait = 1;  // A1 sent, waiting for A2
    static constexpr u8 kAuthed = 2;    // A2 in: A3 when the lobby says START
    static constexpr u8 kDistWait = 3;  // A3 sent, waiting for A4
    static constexpr u8 kFinWait = 4;   // A5 sent, waiting for A6
    static constexpr u8 kReady = 5;     // A6 in (START_ACK owed to the lobby): A7 when the lobby says GO
    static constexpr u8 kGoWait = 6;    // A7 sent, A8 every kNoticeMs, waiting for A9
    static constexpr u8 kGoAcked = 7;   // A9 in (GO_ACK owed to the lobby): nothing more is sent
    static constexpr u8 kEjected = 8;   // ejected: nothing is sent until the node is gone
    static constexpr u8 kSendWait = 9;  // 1.1.5: A4 asked for the content and the feed offers it: in line for the child (nothing is sent)
    static constexpr u8 kSending = 10;  // the child goes to it (fragments and probes); its last answer is the A6 of kFinWait

private:
    struct Peer {
        u32 t_ms;   // last packet of the state's own timer (A1, A3, A5, A8)
        u32 t7_ms;  // last final (A7)
        u8 st;
        u8 rid[2];  // the client's id (+0x16 of its AuthAck): in every packet the host sends it
        u8 flags;   // kWantStart | kWantGo | kOweStartAck | kOweGoAck, and the finals sent in the high nibble
    };
    static constexpr u8 kWantStart = 1;
    static constexpr u8 kWantGo = 2;
    static constexpr u8 kOweStartAck = 4;
    static constexpr u8 kOweGoAck = 8;
    static constexpr u8 kTriesShift = 4;

    /// Takes the engine if nobody has it; false = a game's session is up. Held already: true.
    bool Acquire(const Identity& me);
    /// Gives it back whole: the service shut down (the network ends with its Deauthentications, the binds go), the client's
    /// foreign-lobby filter off whatever happened (design 5.2, Q8), every state of the adapter cleared.
    void Release();
    void ClearHost();
    void ForgetGone(u16 mask);
    u32 Now() const;
    void PumpHost(u32 now);
    void TakePackets(u32 now);
    void OnPacket(u8 node, const dlp_real::Packet& p, u32 now);
    void StepPeer(u8 node, u32 now);
    void Announce(u32 now);
    /// Seals nothing: the codec's builders did. Sends buf_[0..len) to `node` on the dialogue's channel.
    void SendDialogue(u8 node, std::size_t len);
    // 1.1.5: the child sent (azl/dlp_child_feed.hpp), on the network thread.
    /// A4 asked for the content: true = `node` waits in line for the child; false = the feed does not offer it (the reason noted): today's ejection.
    bool QueueChild(u8 node, u32 now);
    void StepQueue(u8 node, u32 now);
    void StepSend(u8 node, u32 now);
    void SendProbe(u8 node, u32 now);
    /// The answer to a probe, in kSending: true = the last one (the peer goes on as kFinWait to its A6).
    bool SendAnswer(u8 node, const dlp_real::Packet& p, u32 now);
    void StopSending(u8 node, dlp_real::ChildFeed::Cause why);
    /// Today's ejection of a guest that asked for the content (H3: its MAC for the plugin's thread, the count).
    void EjectContentGuest(u8 node);
    /// The clients in line or being sent the child (bit s = node s + 2); `first` (if given): the one that waits longest, 0 if none waits.
    u8 Line(u8* first) const;
    /// `node` is no longer in the dialogue: the send to it stops (`why`), if it is the one under way.
    void LeaveLine(u8 node, dlp_real::ChildFeed::Cause why);

    // The searcher.
    struct Heard {           // a host the probes know (36 bytes)
        Mac host;
        u8 st;               // kHeardNone (free), kHeardVerified, kHeardIgnored, kHeardRetry
        u8 max_nodes;        // frame 0, +0x20
        u32 child_tid_low;   // frame 0, +0x10 (the low word)
        u32 t_ms;            // verified: last wanted by the lobby (ScanWanted), else when verified; ignored / retry: when it happened
        u16 name[kNameUnits];  // node 1's
    };
    struct Probe {
        Mac host;
        u8 st;               // kProbeIdle, kProbeConnecting, kProbeCollect
        u8 mask;             // the frames read (bit = index)
        u32 t_ms;            // the connection asked / the bind
        u32 child_tid_low;
        u8 max_nodes;
    };
    static constexpr u8 kProbeIdle = 0;
    static constexpr u8 kProbeConnecting = 1;
    static constexpr u8 kProbeCollect = 2;
    // What the session owes the lobby, and what it has seen (session_flags_).
    static constexpr u8 kOweStart = 1;
    static constexpr u8 kOweGo = 2;
    static constexpr u8 kSawStart = 4;
    static constexpr u8 kSawFinal = 8;
    // 1.1.5, the HOST (a host and a searcher's session never coexist): a group of the announcement went out without the title in this hosting -
    // a client may count its fragments from zero, so nobody is sent the child (today's ejection); cleared with the host's table.
    static constexpr u8 kUntitledSeen = 0x10;

    void ClearClient();
    Heard* FindHeard(const Mac& host);
    /// A fresh beacon of `host` in the engine's table (false = not heard within `max_age_ms`).
    bool BeaconOf(const Mac& host, u32 max_age_ms, UdsEngine::HeardLobby* out) const;
    void PumpProbe(u32 now);
    void StartProbe(u32 now);
    void Collect(u32 now);
    /// The probe ends: the host's entry becomes `verdict` (kHeardNone = try again at once), the engine is given back.
    void EndProbe(u8 verdict, u32 now);
    void PumpSession();
    // H5 and H3 on the network thread.
    void NoteChild(u8 node);
    void PumpChildWait(u32 now);
    void NoteContentGuest(u8 node);
    static void Bump(u16* c) {
        if (*c != 0xFFFF) {
            ++*c;
        }
    }

    UdsEngine* engine_;
    Counters count_ = {};
    Peer peers_[kRealClients] = {};
    u64 child_tid_ = 0;     // the announcement's child title id
    u32 pump_ms_ = 0;       // last Pump (valid if pumped_)
    u32 group_ms_ = 0;      // start of the last group of the announcement (valid if grouped_)
    u32 spectators_ = 0;    // spectators at the last Pump
    u8 pass_[kPassphraseSize] = {};  // the FIRST passphrase the lobby gave (valid if pass_set_)
    u8 max_nodes_ = 0;      // the announcement's max_nodes
    u8 frame_ = dlp_real::kAnnounceFrames;  // next frame of the group (kAnnounceFrames = no group under way)
    u8 players_ = kTitlePlayers;  // the ceiling of the title, host included: 2..kRealPlayers (SetPlayers; four if nobody said)
    bool held_ = false;
    bool hosting_ = false;  // HostOpen succeeded and no HostClose yet
    bool accepting_ = false;
    bool pass_set_ = false;
    bool pumped_ = false;
    bool grouped_ = false;
    bool group_now_ = false;  // a spectator came: the next group starts without waiting kAnnounceMs
    bool group_titled_ = false;  // the group under way carries the title (decided at its frame 0: no group is half with it)
    std::atomic<const dlp_real::TitleBlock*> title_{nullptr};  // the child's title for the announcement, or none (SetTitleBlock)
    DlpClntBook* clnt_book_ = nullptr;  // 1.1.4 (G1): the book of dlp:CLNT, the Download Play application's adapter only (SetClntBook)
    dlp_real::ChildFeed* feed_ = nullptr;  // 1.1.5: the feed of the child, the plugin's (SetChildFeed), or none
    std::atomic<const dlp_children::Table*> children_{nullptr};  // 1.1.4 (G1/G2): the children the app prepared (SetChildren)
    dlp_real::ChildWait wait_;            // 1.1.4 (H5): the guests that went to start their child (SetChildWait; not touched by Release/ClearHost)
    std::atomic<u32> wait_end_{0};        // the last wait's end: bit 31 valid, 0-15 ms, 16-19 back, 20-23 stayed, 24-27 missing (TakeChildWaitEnd)
    Mac content_mac_[kContentQueue] = {}; // 1.1.4 (H3): the guests ejected for the content, a ring the network thread fills ...
    std::atomic<u8> content_in_{0};      // ... (its writes) ...
    std::atomic<u8> content_out_{0};     // ... and the plugin's thread empties (TakeContentGuest)
    // the searcher
    Identity me_ = {};        // the probes' identity
    Heard heard_[kProbeCache] = {};
    Probe probe_ = {};
    u32 probe_ms_ = 0;        // last time a probe was looked for (valid if probe_looked_)
    bool scanning_ = false;   // ScanOpen and no ScanClose yet
    bool probe_looked_ = false;
    bool session_ = false;    // ConnectBegin succeeded and no Disconnect yet
    u8 session_flags_ = 0;    // kOweStart | kOweGo | kSawStart | kSawFinal (the final's passphrase is pass_); the host's kUntitledSeen
    u8 buf_[dlp_real::kBufferBytes];  // the ONE frame buffer: every packet is built and read here, under the caller's mutex
};

static_assert(sizeof(RealDlpNet) <= 2048, "the adapter of the real Download Play stays under 2 KB");
static_assert(dlp_real::ChildWait::kSlots == RealDlpNet::kRealClients, "H5: one slot of the wait per client of the host's table");
static_assert(RealDlpNet::kContentQueue != 0 && (256 % RealDlpNet::kContentQueue) == 0, "H3: the ring's u8 counters wrap on a whole ring");

// <<< game-thread code

}  // namespace azl
