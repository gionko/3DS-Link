// The real Download Play on the UDS engine (azl/dlp_real_net.hpp).
#include "azl/dlp_real_net.hpp"

#include <cstring>

#include "azl/dlp_clnt_book.hpp"
#include "azl/dlp_title_block.hpp"
#include "azl/platform.hpp"
#include "azl/swap_gate.hpp"
#include "azl/tx_queue.hpp"    // (read only: the static_assert of the child's window below)
#include "azl/uds_frames.hpp"

namespace azl {

// 1.1.5: the child's fragments in flight fit the room's queue of expendable frames with room to spare for the rest of the game's traffic. A
// fragment in the room: the room's header of a Wi-Fi packet (19 bytes), LLC, SecureData, the fragment's header and 1440 bytes (STUDIO.md, 1.x).
static_assert(dlp_real::kSendWindow * (19 + kLlcHeaderSize + kSecureDataHeaderSize + dlp_real::kDataHeaderBytes + dlp_real::kFragmentBytes) + 4096 <=
                  TxQueue::Limits{}.max_bytes,
              "the window of the child's fragments (16 x 1509 bytes) and 4 KB more fit the TxQueue's 32 KB: the room never drops a fragment for room");

// >>> game-thread code (Tests/policy_check.sh: no printf family, no Log()/DebugEvent() with a format, no big buffer)

namespace {

u32 Elapsed(u32 now, u32 stamp) {
    const s32 d = static_cast<s32>(now - stamp);
    return d < 0 ? 0u : static_cast<u32>(d);
}

}  // namespace

RealDlpNet::RealDlpNet(UdsEngine* engine) : engine_(engine) {
    engine_->SetLobbyBeaconKind(UdsEngine::LobbyBeaconKind::RealDlp);
}

void RealDlpNet::SetClntBook(DlpClntBook* book) {
    clnt_book_ = book;
    if (book != nullptr) {
        book->SetChildrenSource(&children_);
    }
}

u64 RealDlpNet::NowMs() {
    return platform::NowMs();
}

u64 RealDlpNet::NowTicks() {
    return platform::NowTicks();
}

u32 RealDlpNet::Now() const {
    return static_cast<u32>(platform::NowMs());
}

bool RealDlpNet::Acquire(const Identity& me) {
    if (held_) {
        return true;
    }
    if (engine_->InitializeForLobby(me.seed, me.name) != res::kSuccess) {
        return false;  // a game has the service
    }
    held_ = true;
    return true;
}

void RealDlpNet::Release() {
    if (held_) {
        held_ = false;
        engine_->Shutdown();  // (the network ends with its Deauthentications; the bind and its ring go with the service)
    }
    engine_->SetClientForeignFilterEnforced(false);  // (persistent in the engine, Shutdown keeps it: off on every path, held or not)
    ClearHost();
    ClearClient();
}

/// The probe and the session end (the scan and its cache stay: they are ScanClose's).
void RealDlpNet::ClearClient() {
    probe_ = Probe();
    session_ = false;
    session_flags_ = 0;
}

void RealDlpNet::ClearHost() {
    for (u32 s = 0; s < kRealClients; ++s) {  // (the whole table, whatever the title uses of it)
        peers_[s] = Peer();
    }
    hosting_ = false;
    accepting_ = false;
    pass_set_ = false;
    grouped_ = false;
    group_now_ = false;
    spectators_ = 0;
    session_flags_ = static_cast<u8>(session_flags_ & ~kUntitledSeen);  // (1.1.5: a new hosting starts with no group without the title)
    if (feed_ != nullptr) {
        feed_->Stop(dlp_real::ChildFeed::Cause::Closed);  // (1.1.5: the send under way, if any, ends with the network; the plugin's thread frees)
    }
    frame_ = dlp_real::kAnnounceFrames;
}

bool RealDlpNet::HostOpen(const HostAnnounce& a, u8 channel, const Identity& me) {
    if (a.max_nodes < 2 || a.max_nodes > players_) {
        return false;  // (never more nodes than the ceiling of the title: four for Luigi's Mansion, whatever the tables hold)
    }
    const bool took = !held_;
    if (!Acquire(me)) {
        return false;
    }
    if (engine_->BeginHostingDlp(a.max_nodes, channel) != res::kSuccess) {
        if (took) {
            Release();  // (only an engine this call took: a network already up is not ours to end because a second ask failed)
        }
        return false;
    }
    // (no handle is handed out: the bind is the adapter's, read by the Pump; Shutdown frees it)
    if (engine_->Bind(kHostBind, kDialogueRing, kChannelDialogue, kBroadcastNetworkNodeId, nullptr) != res::kSuccess) {
        Release();  // (the network this call began)
        return false;
    }
    wait_.Reset();  // (H5: a new lobby - the wait of the last one is void)
    ClearHost();
    hosting_ = true;
    child_tid_ = dlp_real::kChildTidHigh | a.child_tid_low;
    max_nodes_ = a.max_nodes;
    accepting_ = a.accepting != 0;
    if (!accepting_) {
        engine_->UpdateNetworkAttribute(kBlockClients, 1);  // (BeginHostingDlp leaves the admission open)
    }
    return true;
}

void RealDlpNet::HostUpdate(const HostAnnounce& a) {
    if (!hosting_) {
        return;
    }
    accepting_ = a.accepting != 0;  // (no more announcement once the host stops accepting: Azahar stops at StartDistribution)
    engine_->UpdateNetworkAttribute(kBlockClients, accepting_ ? 0 : 1);
}

void RealDlpNet::HostClose() {
    wait_.Arm(Now());  // (H5: the Download Play's network ends here - the lobby's state 9: the guests noted at their final are counted from now)
    Release();
}

void RealDlpNet::Kick(u8 node) {
    if (!held_) {
        return;
    }
    engine_->EjectClient(node);  // (an id that is not there is no error; the host's own refuses)
    if (hosting_ && node >= kFirstClientNode && node <= players_) {
        LeaveLine(node, dlp_real::ChildFeed::Cause::Kicked);
        Peer& p = peers_[node - kFirstClientNode];
        p = Peer();
        p.st = kEjected;  // (nothing more to it until the engine no longer lists the node)
    }
}

// ---- the searcher (design 5) ------------------------------------------------------------------------------------------

/// Takes nothing but the engine's table of beacons (the probes take the engine one at a time, in the Pump). Idempotent; a new scan forgets
/// what the last one learnt (Azahar empties its ignored list at StartScan).
bool RealDlpNet::ScanOpen() {
    if (hosting_ || session_ || (!held_ && engine_->initialized()) || !engine_->PrepareLobby()) {
        return false;  // (a game's session, or the adapter busy with something else)
    }
    if (!scanning_) {
        for (u32 i = 0; i < kProbeCache; ++i) {
            heard_[i] = Heard();
        }
        scanning_ = true;
        probe_looked_ = false;
    }
    return true;
}

/// A probe under way ends (the engine given back), the cache goes.
void RealDlpNet::ScanClose() {
    if (probe_.st != kProbeIdle) {
        Release();
    }
    scanning_ = false;
    for (u32 i = 0; i < kProbeCache; ++i) {
        heard_[i] = Heard();
    }
}

RealDlpNet::Heard* RealDlpNet::FindHeard(const Mac& host) {
    for (u32 i = 0; i < kProbeCache; ++i) {
        if (heard_[i].st != kHeardNone && heard_[i].host == host) {
            return &heard_[i];
        }
    }
    return nullptr;
}

u8 RealDlpNet::HeardState(const Mac& host) const {
    for (u32 i = 0; i < kProbeCache; ++i) {
        if (heard_[i].st != kHeardNone && heard_[i].host == host) {
            return heard_[i].st;
        }
    }
    return kHeardNone;
}

bool RealDlpNet::BeaconOf(const Mac& host, u32 max_age_ms, UdsEngine::HeardLobby* out) const {
    for (u32 i = 0; i < UdsEngine::kHeardLobbies; ++i) {
        if (!engine_->HeardLobbyAt(i, max_age_ms, out)) {
            return false;
        }
        if (out->host == host) {
            return true;
        }
    }
    return false;
}

/// The i-th verified host whose beacon is fresh (any game: the lobby filters). Not accepting when its network is full.
bool RealDlpNet::ScanRead(u32 index, HeardGroup* out) {
    UdsEngine::HeardLobby beacon;
    u32 listed = 0;
    for (u32 i = 0; i < UdsEngine::kHeardLobbies; ++i) {
        if (!engine_->HeardLobbyAt(i, kProbeFreshMs, &beacon)) {
            return false;
        }
        Heard* h = FindHeard(beacon.host);
        if (h == nullptr || h->st != kHeardVerified || listed++ != index) {
            continue;
        }
        out->host = beacon.host;  // (no stamp here: a host of another game, or a full one, is reported too - only ScanWanted keeps an entry)
        out->total_nodes = beacon.total_nodes;
        out->signal = 3;
        out->announce.child_tid_low = h->child_tid_low;
        out->announce.max_nodes = h->max_nodes;
        out->announce.accepting = beacon.total_nodes < beacon.max_nodes ? 1 : 0;
        for (u32 k = 0; k < kNameUnits; ++k) {
            out->announce.name[k] = h->name[k];
        }
        return true;
    }
    return false;
}

/// The lobby took `host` for its game (its title, accepting): a verified entry stays in the cache while that lasts (StartProbe evicts it for
/// no new host until kGroupTtlMs + kPollMs after the last call, when the lobby has dropped it). Anything else is left as it is.
void RealDlpNet::ScanWanted(const Mac& host) {
    Heard* h = FindHeard(host);
    if (h != nullptr && h->st == kHeardVerified) {
        h->t_ms = Now();
    }
}

/// The join: the engine, the client's connection on the channel of the host's beacon (heard within the engine's 3 s: nothing of the scan
/// is needed), the session's bind, the filter on.
bool RealDlpNet::ConnectBegin(const Mac& host, const Identity& me) {
    if (hosting_ || session_) {
        return false;
    }
    if (probe_.st != kProbeIdle) {
        Release();  // (the lobby closed its scan first: a probe still under way is given up)
    }
    UdsEngine::HeardLobby beacon;
    if (!BeaconOf(host, kProbeConnectMs, &beacon)) {
        return false;  // (no such host now: the lobby answers "not found")
    }
    const bool took = !held_;
    if (!Acquire(me)) {
        return false;
    }
    if (engine_->ConnectBeginDlp(host, beacon.channel, ConnectionType::Client) != res::kSuccess) {
        if (took) {
            Release();
        }
        return false;
    }
    if (engine_->Bind(kSessionBind, kDialogueRing, kChannelDialogue, kHostNode, nullptr) != res::kSuccess) {
        Release();
        return false;
    }
    engine_->SetClientForeignFilterEnforced(true);  // (a second host of the Download Play in the room is node 1 too: design 5.2, Q8)
    session_ = true;
    session_flags_ = 0;
    return true;
}

int RealDlpNet::ConnectPoll() {
    return session_ ? engine_->ConnectPoll() : -1;
}

void RealDlpNet::Disconnect() {
    Release();
}

// ---- both -----------------------------------------------------------------------------------------------------------

u8 RealDlpNet::MyNode() {
    u16 node, mask;
    if (!engine_->NodeSnapshot(&node, &mask) || node > 0xFF) {
        return 0;
    }
    return static_cast<u8>(node);
}

/// A client that is no longer in the mask loses its dialogue: the next node with its id starts from the Auth. Done wherever the mask is read
/// (the Pump, and the lobby's own Members), so that the adapter forgets a client no later than the lobby does. Over the dialogues of the
/// title (2..its ceiling: the places past it are never used). The four loops over the dialogues (here, Receive, Line, PumpHost) say the size
/// of the table too: whatever the ceiling says, no index past peers_ (the bytes after it are the object's own: no sanitizer would see it).
/// 1.1.5: a client the child was being sent to stops it (the plugin's thread frees what it held).
void RealDlpNet::ForgetGone(u16 mask) {
    for (u32 s = 0; s < kRealClients && s + 1 < players_; ++s) {
        if ((mask & (1u << (s + kFirstClientNode - 1))) == 0) {
            LeaveLine(static_cast<u8>(s + kFirstClientNode), dlp_real::ChildFeed::Cause::Gone);
            peers_[s] = Peer();
        }
    }
}

u32 RealDlpNet::Members(u8 (&nodes)[kMaxPlayers]) {
    u16 node = 0, mask = 0;
    const bool in = engine_->NodeSnapshot(&node, &mask);
    if (hosting_) {
        ForgetGone(mask);
    }
    if (!in) {
        return 0;
    }
    u32 count = 0;  // (the spectators are not in the mask: a searcher reading the announcement is never a client)
    for (u32 id = 1; id <= 16 && count < players_; ++id) {
        if ((mask & (1u << (id - 1))) != 0) {
            nodes[count++] = static_cast<u8>(id);
        }
    }
    return count;
}

bool RealDlpNet::ReadNode(u8 node, NodeEntry* out) {
    NodeInfo info;
    if (node == 0 || engine_->GetNodeInformation(node, &info) != res::kSuccess) {
        return false;  // (id 0 is "found, as zeros" in every state: it is no node)
    }
    out->seed = info.friend_code_seed;
    for (u32 i = 0; i < kNameUnits; ++i) {
        out->name[i] = info.username[i];
    }
    out->node = node;
    return true;
}

/// The lobby's START and GO to a client become wishes the Pump fulfils on the wire (no frame here: a game thread may be the caller).
/// Idempotent in every state: a START to a client already past the Auth changes nothing, the FIRST passphrase stays.
bool RealDlpNet::Send(u8 to_node, const u8* data, u32 size) {
    if (session_) {
        return to_node == kHostNode;  // (the searcher's START_ACK / GO_ACK: the Pump answered the host already)
    }
    if (!hosting_ || to_node < kFirstClientNode || to_node > players_ || size < 2) {
        return false;
    }
    Peer& p = peers_[to_node - kFirstClientNode];
    if (data[0] == static_cast<u8>(MsgType::Start) && size == 2) {
        p.flags |= kWantStart;
        return true;
    }
    if (data[0] == static_cast<u8>(MsgType::Go) && size == kPassphraseOffset + kPassphraseSize) {
        if (!pass_set_) {
            for (u32 i = 0; i < kPassphraseSize; ++i) {
                pass_[i] = data[kPassphraseOffset + i];
            }
            pass_set_ = true;
        }
        p.flags |= kWantGo;
        return true;
    }
    return false;
}

/// The START_ACK / GO_ACK the dialogue earned, one per call, as the dialect's messages (the lowest node first).
bool RealDlpNet::Receive(u8* from_node, u8* data, u32 capacity, u32* size) {
    if (session_) {
        // the searcher: the host's StartDistribution as a START, then its final as a GO with the passphrase, once each
        const u8 owed = (session_flags_ & kOweStart) != 0 ? kOweStart : (session_flags_ & kOweGo);
        if (owed == 0 || capacity < kMaxMessage) {
            return false;
        }
        session_flags_ = static_cast<u8>(session_flags_ & ~owed);
        *size = owed == kOweStart ? EncodeMessage(MsgType::Start, nullptr, 0, data)
                                  : EncodeMessage(MsgType::Go, pass_, kPassphraseSize, data);
        *from_node = static_cast<u8>(kHostNode);
        return *size != 0;
    }
    if (!hosting_ || capacity < 2) {
        return false;
    }
    for (u32 s = 0; s < kRealClients && s + 1 < players_; ++s) {
        Peer& p = peers_[s];
        const u8 owed = (p.flags & kOweStartAck) != 0 ? kOweStartAck : ((p.flags & kOweGoAck) != 0 ? kOweGoAck : 0);
        if (owed == 0) {
            continue;
        }
        p.flags = static_cast<u8>(p.flags & ~owed);
        data[0] = static_cast<u8>(owed == kOweStartAck ? MsgType::StartAck : MsgType::GoAck);
        data[1] = 0;
        *from_node = static_cast<u8>(s + kFirstClientNode);
        *size = 2;
        return true;
    }
    return false;
}

/// 1.1.5: the line for the child, oldest first (the stamp of the A4 that put it there; the lowest node of two with the same stamp).
u8 RealDlpNet::Line(u8* first) const {
    u8 mask = 0;
    u8 pick = 0;
    u32 since = 0;
    for (u32 s = 0; s < kRealClients && s + 1 < players_; ++s) {
        const Peer& p = peers_[s];
        if (p.st != kSendWait && p.st != kSending) {
            continue;
        }
        mask = static_cast<u8>(mask | (1u << s));
        if (p.st == kSendWait && (pick == 0 || static_cast<s32>(p.t_ms - since) < 0)) {
            pick = static_cast<u8>(s + kFirstClientNode);
            since = p.t_ms;
        }
    }
    if (first != nullptr) {
        *first = pick;
    }
    return mask;
}

void RealDlpNet::LeaveLine(u8 node, dlp_real::ChildFeed::Cause why) {
    if (feed_ != nullptr && feed_->node() == node) {
        feed_->Stop(why);
    }
}

// <<< game-thread code

// ---- the network thread ---------------------------------------------------------------------------------------------

void RealDlpNet::Pump() {
    if (!hosting_ && !session_ && !scanning_ && wait_.Awaited() == 0) {
        return;
    }
    const u32 now = Now();
    if (pumped_ && Elapsed(now, pump_ms_) < kPumpMs) {
        return;
    }
    pump_ms_ = now;
    pumped_ = true;
    if (hosting_) {
        PumpHost(now);
    } else if (session_) {
        PumpSession();
    } else if (scanning_) {
        PumpProbe(now);
    }
    if (wait_.Awaited() != 0) {
        PumpChildWait(now);
    }
}

// ---- H5 and H3 on the network thread ------------------------------------------------------------------------------

/// At the final to `node`: the guest is noted if the room lists it now in the system's Download Play application (wait on only).
void RealDlpNet::NoteChild(u8 node) {
    Mac mac;
    if (wait_.on() && engine_->NodeMac(node, &mac)) {
        wait_.Note(node - kFirstClientNode, mac, engine_->InRoom(mac) && engine_->InDownloadPlay(mac));
    }
}

/// One round of the wait: the presence in the room, nothing sent. At its end the plugin's thread is told how it went (TakeChildWaitEnd).
void RealDlpNet::PumpChildWait(u32 now) {
    dlp_real::ChildWait::End end;
    if (wait_.Step(now, [this](const Mac& m) { return engine_->InRoom(m); }, &end)) {
        wait_end_.store(0x80000000u | end.waited_ms | (static_cast<u32>(end.back & 0xF) << 16) | (static_cast<u32>(end.stayed & 0xF) << 20) |
                            (static_cast<u32>(end.missing & 0xF) << 24),
                        std::memory_order_release);
    }
}

bool RealDlpNet::TakeChildWaitEnd(dlp_real::ChildWait::End* out) {
    const u32 v = wait_end_.exchange(0, std::memory_order_acq_rel);
    if ((v & 0x80000000u) == 0) {
        return false;
    }
    out->waited_ms = static_cast<u16>(v & 0xFFFFu);
    out->back = static_cast<u8>((v >> 16) & 0xF);
    out->stayed = static_cast<u8>((v >> 20) & 0xF);
    out->missing = static_cast<u8>((v >> 24) & 0xF);
    return true;
}

/// H3: the guest at `node` asked for the content and is being ejected: its MAC (the node table's, before the ejection) goes to the ring for the
/// plugin's thread, which names it on the screen. A full ring drops it.
void RealDlpNet::NoteContentGuest(u8 node) {
    Mac mac;
    if (!engine_->NodeMac(node, &mac)) {
        return;
    }
    const u8 in = content_in_.load(std::memory_order_relaxed);
    if (static_cast<u8>(in - content_out_.load(std::memory_order_acquire)) >= kContentQueue) {
        return;
    }
    content_mac_[in % kContentQueue] = mac;
    content_in_.store(static_cast<u8>(in + 1), std::memory_order_release);
}

bool RealDlpNet::TakeContentGuest(Mac* out) {
    const u8 got = content_out_.load(std::memory_order_relaxed);
    if (got == content_in_.load(std::memory_order_acquire)) {
        return false;
    }
    *out = content_mac_[got % kContentQueue];
    content_out_.store(static_cast<u8>(got + 1), std::memory_order_release);
    return true;
}

// ---- the searcher on the network thread ------------------------------------------------------------------------------

void RealDlpNet::PumpProbe(u32 now) {
    if (probe_.st == kProbeIdle) {
        if (!probe_looked_ || Elapsed(now, probe_ms_) >= kProbeEveryMs) {
            probe_looked_ = true;
            probe_ms_ = now;
            StartProbe(now);
        }
    } else if (probe_.st == kProbeConnecting) {
        const int r = engine_->ConnectPoll();
        if (r > 0) {
            if (engine_->Bind(kProbeBind, kProbeRing, kChannelAnnounce, kHostNode, nullptr) != res::kSuccess) {
                EndProbe(kHeardRetry, now);
                return;
            }
            probe_.st = kProbeCollect;
            probe_.t_ms = now;  // (Azahar's second clock starts at its bind too)
        } else if (r < 0 || Elapsed(now, probe_.t_ms) >= kProbeConnectMs) {
            EndProbe(kHeardRetry, now);  // (a host that does not answer is not ignored: tried again later)
        }
    } else {
        Collect(now);
    }
}

/// The first host with a fresh beacon that the cache does not know (or whose retry is due): the engine, a spectator's connection, the filter.
void RealDlpNet::StartProbe(u32 now) {
    UdsEngine::HeardLobby beacon;
    Heard* slot = nullptr;
    for (u32 i = 0; slot == nullptr; ++i) {
        if (i >= UdsEngine::kHeardLobbies || !engine_->HeardLobbyAt(i, kProbeFreshMs, &beacon)) {
            return;  // (nobody new)
        }
        if (beacon.total_nodes >= beacon.max_nodes) {
            continue;  // (a full host answers no spectator - Azahar's even asserts on a late one: not probed, not cached, looked at again)
        }
        slot = FindHeard(beacon.host);
        if (slot == nullptr) {  // a free entry, else the one used longest ago - never a verified host the lobby still wants
            for (u32 k = 0; k < kProbeCache; ++k) {
                if (heard_[k].st == kHeardNone) {
                    slot = &heard_[k];
                    break;
                }
                if (heard_[k].st == kHeardVerified && Elapsed(now, heard_[k].t_ms) < DlpLobby::kGroupTtlMs + DlpLobby::kPollMs) {
                    continue;  // (wanted, until the lobby's next poll drops it: evicted, it would be probed again at its next beacon and
                               //  evict another, for ever - 6+ hosts)
                }
                if (slot == nullptr || Elapsed(now, heard_[k].t_ms) > Elapsed(now, slot->t_ms)) {
                    slot = &heard_[k];
                }
            }
            if (slot == nullptr) {
                continue;  // (the cache holds wanted hosts only: design R19, four are seen; the next beacon may be a retry that is due)
            }
        } else if (slot->st != kHeardRetry || Elapsed(now, slot->t_ms) < kProbeRetryMs) {
            slot = nullptr;  // (known: verified, ignored, or not due)
        }
    }
    if (!Acquire(me_)) {
        return;  // (a game has the service: no probe now)
    }
    if (engine_->ConnectBeginDlp(beacon.host, beacon.channel, ConnectionType::Spectator) != res::kSuccess) {
        Release();
        return;
    }
    engine_->SetClientForeignFilterEnforced(true);  // (two hosts in the room both send on channel 1 as node 1: only ours is read)
    *slot = Heard();
    slot->host = beacon.host;
    slot->st = kHeardRetry;  // (until the probe says otherwise: an engine taken away mid-probe leaves a host to try again)
    slot->t_ms = now;
    probe_ = Probe();
    probe_.host = beacon.host;
    probe_.st = kProbeConnecting;
    probe_.t_ms = now;
    Bump(&count_.probes);
}

/// At most kPullsPerProbe frames of the announcement. Every check of design 5.2: the length at +4, type 1, the index, the length of the index.
void RealDlpNet::Collect(u32 now) {
    for (u32 k = 0; k < kPullsPerProbe; ++k) {
        u32 n = 0;
        u16 src = 0;
        if (engine_->PullPacket(kProbeBind, kPullMax, buf_, sizeof(buf_), &n, &src) != res::kSuccess || n == 0) {
            break;
        }
        const dlp_real::Packet p = dlp_real::ParseAnnounce(buf_, n < sizeof(buf_) ? n : sizeof(buf_));
        if (p.kind != dlp_real::Kind::Announce) {
            EndProbe(kHeardIgnored, now);  // (as Azahar: a malformed frame ignores the host for the rest of the scan)
            return;
        }
        if (p.index == 0) {
            probe_.child_tid_low = static_cast<u32>(dlp_real::AnnounceChildTid(buf_));
            probe_.max_nodes = dlp_real::AnnounceMaxNodes(buf_);
            if (clnt_book_ != nullptr) {  // (1.1.4, G1: the Download Play application's book keeps the title and the sizes the host announces)
                clnt_book_->NoteTitle(probe_.host, probe_.child_tid_low, buf_, n < sizeof(buf_) ? n : sizeof(buf_));
            }
        }
        probe_.mask = static_cast<u8>(probe_.mask | (1u << p.index));
        if (probe_.mask == (1u << dlp_real::kAnnounceFrames) - 1) {
            EndProbe(kHeardVerified, now);
            return;
        }
    }
    if (Elapsed(now, probe_.t_ms) >= kProbeCollectMs) {
        EndProbe(probe_.mask == 0 ? kHeardIgnored : kHeardNone, now);  // (nothing at all: ignored; a part: again at once)
    }
}

void RealDlpNet::EndProbe(u8 verdict, u32 now) {
    Heard* h = FindHeard(probe_.host);
    if (h != nullptr) {
        h->st = verdict;
        h->t_ms = now;
        if (verdict == kHeardVerified) {
            NodeInfo info;  // (the host's name: node 1's, which its Logoff gave)
            const bool named = engine_->GetNodeInformation(kHostNode, &info) == res::kSuccess;
            for (u32 k = 0; k < kNameUnits; ++k) {
                h->name[k] = named ? info.username[k] : 0;
            }
            h->child_tid_low = probe_.child_tid_low;
            h->max_nodes = probe_.max_nodes;
            Bump(&count_.verified);
        } else if (verdict == kHeardIgnored) {
            Bump(&count_.ignored_hosts);
        }
    }
    engine_->Unbind(kProbeBind);  // (here, on the network thread: no Release on a game thread frees its 8 KB ring later)
    engine_->DisconnectNetwork();
    Release();
}

// ---- the session on the network thread ------------------------------------------------------------------------------

/// At most kPullsPerPump packets from the host, each answered at once (design 5.4); the lobby hears StartDistribution and the final.
void RealDlpNet::PumpSession() {
    for (u32 k = 0; k < kPullsPerPump; ++k) {
        u32 n = 0;
        u16 src = 0;
        if (engine_->PullPacket(kSessionBind, kPullMax, buf_, sizeof(buf_), &n, &src) != res::kSuccess || n == 0) {
            return;
        }
        const dlp_real::Packet p = dlp_real::ParseFromHost(buf_, n < sizeof(buf_) ? n : sizeof(buf_));
        if (p.kind == dlp_real::Kind::None || src != kHostNode) {
            Bump(&count_.host_bad);
            continue;
        }
        if (p.kind == dlp_real::Kind::Final) {  // (not answered; the FIRST one's passphrase: an Azahar host sends one, ours up to 4)
            if ((session_flags_ & kSawFinal) == 0) {
                std::memcpy(pass_, buf_ + dlp_real::kPassphraseAt, kPassphraseSize);
                session_flags_ = static_cast<u8>(session_flags_ | kSawFinal | kOweGo);
            }
            continue;
        }
        if (p.kind == dlp_real::Kind::StartDist && (session_flags_ & kSawStart) == 0) {
            session_flags_ = static_cast<u8>(session_flags_ | kSawStart | kOweStart);
        }
        const std::size_t len = dlp_real::Reply(buf_, dlp_real::kTxSeed, p);
        engine_->SendTo(kHostNode, kChannelDialogue, static_cast<u32>(len), 0, buf_, len);
        Bump(&count_.answers);
    }
}

void RealDlpNet::PumpHost(u32 now) {
    u16 me = 0, mask = 0;
    engine_->NodeSnapshot(&me, &mask);  // (false = our network is gone: mask 0, every dialogue ends)
    ForgetGone(mask);
    TakePackets(now);
    for (u32 s = 0; s < kRealClients && s + 1 < players_; ++s) {
        const u32 node = s + kFirstClientNode;
        if ((mask & (1u << (node - 1))) != 0) {
            StepPeer(static_cast<u8>(node), now);
        }
    }
    Announce(now);
}

void RealDlpNet::TakePackets(u32 now) {
    for (u32 i = 0; i < kPullsPerPump; ++i) {
        u32 n = 0;
        u16 src = 0;
        if (engine_->PullPacket(kHostBind, kPullMax, buf_, sizeof(buf_), &n, &src) != res::kSuccess || n == 0) {
            return;
        }
        // (a frame longer than the buffer was taken out cut: its length field cannot match, the parser refuses it)
        const dlp_real::Packet p = dlp_real::ParseFromClient(buf_, n < sizeof(buf_) ? n : sizeof(buf_));
        if (p.kind == dlp_real::Kind::None || src < kFirstClientNode || src > players_) {
            Bump(&count_.bad);
            continue;
        }
        OnPacket(static_cast<u8>(src), p, now);
    }
}

void RealDlpNet::OnPacket(u8 node, const dlp_real::Packet& p, u32 now) {
    Peer& peer = peers_[node - kFirstClientNode];
    if (p.kind == dlp_real::Kind::FinishAck && peer.st == kSending && !SendAnswer(node, p, now)) {
        return;  // (1.1.5: an answer to a probe of the child; the last one goes on below as the A6 of kFinWait)
    }
    if (p.kind == dlp_real::Kind::AuthAck && peer.st == kAuthWait) {
        peer.rid[0] = p.rid[0];
        peer.rid[1] = p.rid[1];
        peer.st = kAuthed;
    } else if (p.kind == dlp_real::Kind::DistAck && peer.st == kDistWait) {
        if (p.needs_content && QueueChild(node, now)) {  // (1.1.5: a download the feed offers - the child is sent: azl/dlp_child_feed.hpp)
            return;
        }
        if (p.needs_content) {  // (a download the host cannot send: today's ejection; the lobby sees the node go and expels it)
            NoteContentGuest(node);  // (H3: named on the host's screen by the plugin's thread - its MAC is read before the node goes)
            engine_->EjectClient(node);
            peer = Peer();
            peer.st = kEjected;
            Bump(&count_.content);
            return;
        }
        peer.st = kFinWait;
        peer.t_ms = now;
        SendDialogue(node, dlp_real::Finish(buf_, dlp_real::kTxSeed, 2, peer.rid));
        Bump(&count_.finish);
    } else if (p.kind == dlp_real::Kind::FinishAck && peer.st == kFinWait && !p.needs_content) {
        peer.st = kReady;
        peer.flags |= kOweStartAck;
    } else if (p.kind == dlp_real::Kind::NoticeAck && peer.st == kGoWait) {
        peer.st = kGoAcked;
        peer.flags |= kOweGoAck;
    } else if (p.kind == dlp_real::Kind::AuthAck || p.kind == dlp_real::Kind::DistAck || p.kind == dlp_real::Kind::FinishAck ||
               p.kind == dlp_real::Kind::NoticeAck) {
        Bump(&count_.ignored);  // (the answer to a packet resent, or one that came late: nothing to do)
    } else {
        Bump(&count_.bad);  // (a host's packet from a client)
    }
}

/// One step of a client's dialogue: at most one packet.
void RealDlpNet::StepPeer(u8 node, u32 now) {
    Peer& p = peers_[node - kFirstClientNode];
    switch (p.st) {
    case kFree:
        p.st = kAuthWait;
        p.t_ms = now;
        SendDialogue(node, dlp_real::Auth(buf_, dlp_real::kTxSeed));
        Bump(&count_.auth);
        break;
    case kAuthWait:
        if (Elapsed(now, p.t_ms) >= kAuthResendMs) {
            p.t_ms = now;
            SendDialogue(node, dlp_real::Auth(buf_, dlp_real::kTxSeed));
            Bump(&count_.auth);
        }
        break;
    case kAuthed:
        if ((p.flags & kWantStart) != 0) {
            p.st = kDistWait;
            p.t_ms = now;
            SendDialogue(node, dlp_real::StartDist(buf_, dlp_real::kTxSeed, 1, p.rid));
            Bump(&count_.dist);
        }
        break;
    case kDistWait:
        if (Elapsed(now, p.t_ms) >= kDistResendMs) {
            p.t_ms = now;
            SendDialogue(node, dlp_real::StartDist(buf_, dlp_real::kTxSeed, 1, p.rid));
            Bump(&count_.dist);
        }
        break;
    case kFinWait:
        if (Elapsed(now, p.t_ms) >= kFinishResendMs) {
            p.t_ms = now;
            SendDialogue(node, dlp_real::Finish(buf_, dlp_real::kTxSeed, 2, p.rid));
            Bump(&count_.finish);
        }
        break;
    case kReady:
        if ((p.flags & kWantGo) != 0 && pass_set_) {
            p.st = kGoWait;
            p.t_ms = now;
            p.t7_ms = now;
            p.flags = static_cast<u8>((p.flags & 0x0F) | (1u << kTriesShift));
            SendDialogue(node, dlp_real::Final(buf_, dlp_real::kTxSeed, 3, p.rid, pass_));
            Bump(&count_.final);
            NoteChild(node);  // (H5: the first final - a guest of the Download Play application is awaited in state 9)
        }
        break;
    case kGoWait: {
        const u32 tries = static_cast<u32>(p.flags >> kTriesShift);
        if (tries < kFinalTries && Elapsed(now, p.t7_ms) >= kFinalResendMs) {
            p.t7_ms = now;
            p.t_ms = now;  // (the notice waits for the next round)
            p.flags = static_cast<u8>((p.flags & 0x0F) | ((tries + 1) << kTriesShift));
            SendDialogue(node, dlp_real::Final(buf_, dlp_real::kTxSeed, 3, p.rid, pass_));
            Bump(&count_.final);
        } else if (Elapsed(now, p.t_ms) >= kNoticeMs) {
            p.t_ms = now;
            SendDialogue(node, dlp_real::Notice(buf_, dlp_real::kTxSeed, 3, p.rid));
            Bump(&count_.notice);
        }
        break;
    }
    case kSendWait:  // (1.1.5: no A3 again in the child's states - the client's counts would start again)
        StepQueue(node, now);
        break;
    case kSending:
        StepSend(node, now);
        break;
    default:  // kGoAcked, kEjected: nothing more
        break;
    }
}

// ---- 1.1.5: the child sent to the client that asks for it (azl/dlp_child_feed.hpp) -----------------------------------------

namespace {

/// The review of 2026-12-08 (R1): HOME on an Old 3DS host. At SWAP_ENTER the gate of the plugin's threads closes (azl/swap_gate.hpp) and this
/// thread stops in front of its next socket call until SWAP_EXIT: a fragment or a probe put on the way after that waits in the room client's
/// queue the whole HOME, the queue throws it away as stale at the resume (it keeps an expendable frame 1 s), and the client's answer at the
/// block's end stops the send (Lost). So nothing new goes once the gate is closed. What went on the way before it closed can still be lost
/// (a HOME of more than 1 s in the middle of a block: D12 of the design). On a New 3DS the gate is never on: one test of a flag.
bool SwapComing() {
    return g_swap_gate.on != 0 && __atomic_load_n(&g_swap_gate.closed, __ATOMIC_SEQ_CST) != 0;
}

}  // namespace

bool RealDlpNet::QueueChild(u8 node, u32 now) {
    if (feed_ == nullptr) {
        return false;  // (no feed: today's ejection, nothing to note)
    }
    const dlp_real::TitleBlock* const title = title_.load(std::memory_order_acquire);
    const u32 announced = title != nullptr && title->child_tid_low == static_cast<u32>(child_tid_) ? title->transfer_size : 0u;
    const dlp_real::ChildFeed::Cause why = (session_flags_ & kUntitledSeen) != 0 ? dlp_real::ChildFeed::Cause::Untitled
                                                                                 : feed_->Offers(static_cast<u32>(child_tid_), announced);
    if (why != dlp_real::ChildFeed::Cause::None) {
        Mac mac;
        if (engine_->NodeMac(node, &mac)) {
            feed_->Refuse(node, mac, why);
        }
        return false;
    }
    Peer& peer = peers_[node - kFirstClientNode];
    peer.st = kSendWait;
    peer.t_ms = now;
    return true;
}

/// In line: the first one begins when the feed is free; the one that began starts when the plugin's thread opened the file, or gets today's
/// ejection when it did not.
void RealDlpNet::StepQueue(u8 node, u32 now) {
    if (feed_->node() != node) {
        u8 first = 0;
        Line(&first);
        Mac mac;
        if (first == node && feed_->phase() == dlp_real::ChildFeed::kIdle && engine_->NodeMac(node, &mac)) {
            feed_->Begin(node, mac, now);
        }
        return;
    }
    dlp_real::ChildFeed::Cause why = dlp_real::ChildFeed::Cause::None;
    if (feed_->phase() == dlp_real::ChildFeed::kOpen) {
        Peer& p = peers_[node - kFirstClientNode];
        p.st = kSending;
        p.t_ms = now;
        feed_->Started(now);
    } else if (feed_->OpenFailed(now, &why)) {
        feed_->Abort(why);
        EjectContentGuest(node);
    }
}

/// Up to kSendPerPump fragments, each followed by its probe when one is due; then the feed's times.
void RealDlpNet::StepSend(u8 node, u32 now) {
    if (feed_->node() != node) {
        StopSending(node, dlp_real::ChildFeed::Cause::Closed);  // (the feed let it go without this client: it is not left waiting)
        return;
    }
    for (u32 k = 0; k < dlp_real::kSendPerPump; ++k) {
        if (SwapComing()) {
            return;  // (R1: nothing new on the way while the gate is closed; the feed's times are looked at again at the resume)
        }
        u32 frag = 0;
        u16 bytes = 0;
        const u8* const src = feed_->Next(&frag, &bytes);
        if (src == nullptr) {
            break;
        }
        const std::size_t len =
            dlp_real::Data(buf_, dlp_real::kTxSeed, frag / dlp_real::kBlockFragments, static_cast<u16>(frag % dlp_real::kBlockFragments), src, bytes);
        if (len == 0) {
            StopSending(node, dlp_real::ChildFeed::Cause::Read);  // (never a packet without its fragment: azahar-room drops a member that sends one)
            return;
        }
        SendDialogue(node, len);
        if (feed_->Went(now)) {
            SendProbe(node, now);
        }
    }
    dlp_real::ChildFeed::Cause why = dlp_real::ChildFeed::Cause::None;
    const dlp_real::ChildFeed::Due due = feed_->Check(now, &why);
    if (due == dlp_real::ChildFeed::Due::Ask) {
        SendProbe(node, now);
    } else if (due == dlp_real::ChildFeed::Due::Stop) {
        StopSending(node, why);
    }
}

/// A Finish with a label of the feed's: the client answers it with its counts.
void RealDlpNet::SendProbe(u8 node, u32 now) {
    if (SwapComing()) {
        return;  // (R1: the gate closed in the middle of the Pump; the feed asks again after the resume - Check, kProbeResendMs)
    }
    const Peer& p = peers_[node - kFirstClientNode];
    const u8 label = feed_->Ask(now);
    SendDialogue(node, dlp_real::Finish(buf_, dlp_real::kTxSeed, label, p.rid, feed_->sent() / dlp_real::kBlockFragments));
    Bump(&count_.finish);
}

bool RealDlpNet::SendAnswer(u8 node, const dlp_real::Packet& p, u32 now) {
    if (feed_ == nullptr || feed_->node() != node) {
        Bump(&count_.ignored);
        return false;
    }
    const dlp_real::ChildFeed::Answered a = feed_->Answer(p.seq, p.finished, p.needs_content, p.seq_ack, now);
    if (a == dlp_real::ChildFeed::Answered::Done) {
        feed_->Complete();
        Peer& peer = peers_[node - kFirstClientNode];
        peer.st = kFinWait;  // (its A6: kReady and the START_ACK the lobby waits for, as for a client that has the child)
        peer.t_ms = now;
        return true;
    }
    if (a == dlp_real::ChildFeed::Answered::Stale) {
        Bump(&count_.ignored);  // (the answer to a probe asked again: a late copy)
    } else if (a == dlp_real::ChildFeed::Answered::Lost) {
        StopSending(node, dlp_real::ChildFeed::Cause::Lost);  // (a fragment lost: Azahar's count went on without it - D6)
    }
    return false;
}

/// The send stops: the feed noted why (the plugin's thread says it), the client is ejected (it stays in Azahar's download until its player
/// leaves it); not the content's ejection of H3.
void RealDlpNet::StopSending(u8 node, dlp_real::ChildFeed::Cause why) {
    LeaveLine(node, why);
    engine_->EjectClient(node);
    Peer& p = peers_[node - kFirstClientNode];
    p = Peer();
    p.st = kEjected;
}

void RealDlpNet::EjectContentGuest(u8 node) {
    NoteContentGuest(node);  // (its MAC before the node goes)
    engine_->EjectClient(node);
    Peer& p = peers_[node - kFirstClientNode];
    p = Peer();
    p.st = kEjected;
    Bump(&count_.content);
}

/// One frame of the announcement, while the host accepts and a spectator is connected: a group at once when a spectator comes,
/// then one every kAnnounceMs.
void RealDlpNet::Announce(u32 now) {
    const u32 specs = accepting_ ? engine_->SpectatorCount() : 0;
    if (specs == 0) {
        spectators_ = 0;
        frame_ = dlp_real::kAnnounceFrames;  // (a group under way stops: nobody reads it)
        group_now_ = false;
        return;
    }
    if (specs > spectators_) {
        group_now_ = true;  // (a new spectator binds after it is in: the group that starts now, or right after this one, is its)
    }
    spectators_ = specs;
    if (frame_ >= dlp_real::kAnnounceFrames) {
        if (!group_now_ && grouped_ && Elapsed(now, group_ms_) < kAnnounceMs) {
            return;
        }
        frame_ = 0;
        group_ms_ = now;
        grouped_ = true;
        group_now_ = false;
        // (the title, if the plugin gave one and it is THIS child's: decided here for the whole group)
        const dlp_real::TitleBlock* const given = title_.load(std::memory_order_acquire);
        group_titled_ = given != nullptr && given->child_tid_low == static_cast<u32>(child_tid_);
    }
    if (!group_titled_) {
        session_flags_ = static_cast<u8>(session_flags_ | kUntitledSeen);  // (1.1.5: a client may count from this group: nobody is sent the child)
    }
    const dlp_real::TitleBlock* const title = group_titled_ ? title_.load(std::memory_order_acquire) : nullptr;
    const std::size_t len = dlp_real::AnnounceFrame(buf_, frame_, child_tid_, max_nodes_, dlp_real::kTxSeed, title);
    ++frame_;
    engine_->SendTo(kBroadcastNetworkNodeId, kChannelAnnounce, static_cast<u32>(len), 0, buf_, len);
    Bump(&count_.announce);
}

void RealDlpNet::SendDialogue(u8 node, std::size_t len) {
    engine_->SendTo(node, kChannelDialogue, static_cast<u32>(len), 0, buf_, len);
}

}  // namespace azl
