// A model of an AZAHAR emulator's Download Play CLIENT (dlp:FKCL, the "fake client": it has the game, it downloads nothing), as the
// room sees it: Azahar's src/core/hle/service/dlp/dlp_clt_base.cpp at commit 0ab6399c, transcribed (the copy read for the design is in
// analysis/luigi-azahar-2026-11-09/azahar-src). The tests of the real Download Play's host (Tests/dlp_real_net_test.cpp, phase F3 of
// PROGETTO-DLP-VERO-1.1.3.md) put it in front of our RealDlpNet. Its radio is one of our UdsEngine (the in-memory room of
// Tests/mock_room.hpp), driven the way Azahar drives its own nwm: the model's logic is Azahar's, the frames are our engine's.
//
// What it does, in Azahar's terms (line numbers of dlp_clt_base.cpp / dlp_base.cpp):
//   Probe (CacheBeaconTitleInfo, 492-570)  connect to the host as a SPECTATOR (channel of its own, 11 as in the capture), a busy wait of
//                                          at most 3000 ms (dlp_base.cpp:110-121), then a bind of channel 1 from node 1 and 1000 ms of real
//                                          time FROM THE BIND to collect the 5 frames: a frame whose size field is not its length or
//                                          whose index is >= 5 puts the host on the ignored list and ends it (534-537); with the 5, the
//                                          host's name is node 1's (543-544: Azahar dereferences it, a host whose Logoff did not list
//                                          node 1 crashes it); then Unbind and Disconnect (one Deauthentication); no frame at all = ignored.
//   Session (StartSession 308-366, ClientConnectionManager 655-813)  connect as a CLIENT (3 s), state 5; a bind of channel 2 from
//                                          node 1; then ONE packet per poll: 100 ms until the StartDistribution, 0 ms after it, 100 ms
//                                          again at the first notice; a packet whose size field is not its length ends the session
//                                          (682-686); the answers copy +0x0D..0F of the packet and put index 0: Auth -> AuthAck (rid
//                                          01 02, in any state), StartDistribution -> the ack without content (state 7), Finish (index 1
//                                          only) -> its ack, Notice (6, index 0) -> 9, the final (6, index 1) -> state 9 and the passphrase.
//   StopSession / Finalize                  the session's thread ends: Unbind, Disconnect.
// Its checks, where Azahar would crash or misread (recorded as violations, never asserted here): a frame of the announcement shorter
// than its structure (768 / 1448), a Finish shorter than 0x18 or a final shorter than 0x20 (GetPacketBody returns null, nobody
// checks), node 1 without information while the probe reads its name.
// Options for the scenarios: `rtt_ms` (an answer leaves that long after its packet was taken: the round trip of a far room),
// `answer_*` false (that answer is never sent), `want_content` (the ack of StartDistribution asks for the content: a download),
// `leave_at_final` (2026-11-13: the session ends - Unbind, Disconnect, ONE Deauthentication - as soon as the final is in, from the session's
// own thread: what Mario Kart 7 does on Azahar, whose seven clients left 16 ms after the final in the capture of eight; false, the
// default, is every test written before).
//
// THE CONTENT (2026-12-07, step 1 of analysis/dlp-invio-figlio-2026-12-04/PROGETTO.md): with `want_content` the model is dlp:CLNT without
// the child in its NAND, and it DOWNLOADS it, as dlp_clt_base.cpp:699-797 and 839-860 do (transcribed; the facts in STUDIO.md 1.3):
//   - the probe keeps the title of a host whose 5 frames it got (CacheBeaconTitleInfo 591-610: transfer_size from frame 0, +0x38, big-endian);
//     StartScan forgets them (134). A session that asks for the content of a host it has no title of ends there, sending nothing (727-733).
//   - StartDistribution: the ack of 0x38 bytes (+0x14 BE16 0x20, +0x18 1), state 6; the counts start again - units 0, total
//     ceil(transfer_size / 1440), block 0 - and the set of fragments does NOT (674: it lives as long as the session's thread).
//   - a fragment (type 4), while downloading: frag_size beyond the packet -> dropped, not counted (746-750); its index is frag_index + 182 x
//     the CLIENT'S block (the packet's block field is not read); into the set by index (a second copy does not go in) and counted anyway;
//     at the total: installed (the set's contents in the order of the indexes, one after the other), state 7, no more downloading; else at
//     every 182nd the block goes on. Not downloading: dropped (758).
//   - the Finish's answer: finished_cur_block = units % 182 == 0 || units == total, needs_content = still downloading, seq_ack (BE32 +0x16)
//     = the client's block; +0x0D..0F of the Finish copied (its label).
//   - while downloading the model takes every packet waiting at each turn (Azahar's 0 ms poll is a busy loop), and its radio's queue is
//     big (Azahar's nwm keeps every frame: STUDIO 1.8); a frame pushed out of it is the rig's fault, counted in `radio_overwritten`.
// What the host must never do is recorded as a violation and counted: a fragment taken twice, an extra (past the total or before the
// StartDistribution), a fragment sent to everybody (seen by the console's tap), a fragment whose size field lies or that is shorter than
// its header (Azahar reads a null body), a block field that is not the client's block, a frag_index of 182 or more, a StartDistribution
// after the first fragment (the counts start again, the set does not: the download breaks). `lacks_system_files`: Azahar without otp.bin
// (STUDIO 1.14): everything is downloaded and the installation fails, the answers are the same.
#pragma once

#include <atomic>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "mock_room.hpp"

class AzaharDlpClient {
public:
    // DLP_Clt_State (dlp_base.h:62-72)
    static constexpr u32 kInitialized = 1, kScanning = 2, kJoined = 5, kWaitingForServerReady = 7, kComplete = 9;

    struct Probe {
        bool connected = false;  // the spectator's connection was answered within 3 s
        bool all = false;        // the 5 frames within 1000 ms of the bind
        bool ignored = false;    // the host went on the ignored list (a bad frame, or nothing at all)
        u32 mask = 0;            // the indexes received
        u32 ms_to_all = 0;       // from the bind to the fifth frame
        u64 child_tid = 0;       // frame 0, +0x10 (big-endian)
        u8 max_nodes = 0;        // frame 0, +0x20
        u16 name[kNameUnits] = {};  // node 1's
        u32 transfer_size = 0;      // frame 0, +0x38 (big-endian): what a download counts its fragments from
    };
    /// The last answer to a Finish the model sent (2026-12-07).
    struct LastAck {
        bool taken = false;
        u8 label = 0;
        bool finished = false, needs = false;
        u32 seq_ack = 0;
    };

    /// `mac`: the address the model speaks from (Tests/dlp_real_room_probe.cpp, I2: the MAC the REAL room gave the ENet member that carries
    /// the model's frames; the in-memory room is then only the model's own console, and the probe forwards what it sends). Default: the
    /// in-memory room's address of `last`.
    AzaharDlpClient(MockRoom& room, u8 last, const char* name, u8 channel = 11, const Mac* mac = nullptr) : con(room, last), channel_(channel) {
        if (mac != nullptr) {
            con.mac = *mac;  // (the console's transport reads it at every send and get_mac: set before the engine is initialised)
        }
        for (u32 i = 0; i < kNameUnits; ++i) {
            name_[i] = 0;
        }
        for (u32 i = 0; i < kNameUnits && name[i]; ++i) {
            name_[i] = static_cast<u8>(name[i]);
        }
        // (Azahar's nwm is up while the DLP service is: InitializeCltBase)
        CHECK_EQ(e().InitializeForLobby(0xA0A0u + last, name_), 0u);
        CHECK(e().PrepareLobby());
        e().SetLobbyBeaconKind(UdsEngine::LobbyBeaconKind::RealDlp);
        state_ = kInitialized;
        // (a fragment of the child sent to everybody: the console's tap sees the destination, which the bind does not keep)
        room.Quiet([this] {
            con.tap = [this](const WifiPacket& w) {
                if (IsBroadcastFragment(w)) {
                    ++frags_broadcast;
                    Violation("content: a fragment of the child sent to everybody (never: unicast only)");
                }
            };
        });
    }
    ~AzaharDlpClient() {
        StopSession();
        e().Shutdown();
        // (the tap uses members destroyed before the console, which leaves the room last: no frame may reach it any more)
        con.room_.Quiet([this] { con.tap = nullptr; });
    }
    UdsEngine& e() {
        return *con.engine;
    }
    const Mac& mac() const {
        return con.mac;
    }
    bool Heard(const Mac& host) {
        UdsEngine::HeardLobby h;
        for (u32 i = 0; e().HeardLobbyAt(i, 1000, &h); ++i) {
            if (h.host == host) {
                return true;
            }
        }
        return false;
    }

    /// CacheBeaconTitleInfo for `host` (synchronous: at most 3 s + 1 s; the caller pumps the host meanwhile from another thread).
    Probe ProbeHost(const Mac& host) {
        Probe out;
        state_ = kScanning;
        if (e().ConnectBeginDlp(host, channel_, ConnectionType::Spectator) != 0) {
            Violation("probe: the connect was refused at once");
            return out;
        }
        const u64 t_conn = platform::NowMs();
        while (e().ConnectPoll() != 1 || e().status() != NetworkStatus::ConnectedAsSpectator) {
            if (platform::NowMs() - t_conn > 3000) {
                e().DisconnectNetwork();  // "Timed out when trying to connect to beacon"; NOT ignored (504-508)
                ++timeouts;
                return out;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        out.connected = true;
        u32 ev = 0;
        CHECK_EQ(e().Bind(1, 0x3c00, 1, 1, &ev), 0u);
        const u64 t_bind = platform::NowMs();
        std::vector<u8> buf(0x3c00);
        while (platform::NowMs() - t_bind < 1000) {
            u32 n = 0;
            u16 src = 0;
            if (e().PullPacket(1, 0x3c00, buf.data(), static_cast<u32>(buf.size()), &n, &src) != 0 || n == 0) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                continue;
            }
            ++probe_frames;
            const u32 idx = n >= 16 ? buf[12] : 0xFF;
            if (n < 16 || Be16(&buf[4]) != n || idx >= 5) {
                out.ignored = true;  // corrupted info
                break;
            }
            if ((idx == 0 && n < 768) || (idx >= 1 && idx <= 3 && n < 1448)) {
                Violation("probe: frame " + std::to_string(idx) + " shorter than its structure (" + std::to_string(n) + " bytes)");
            }
            if (idx == 0 && n >= 0x21) {
                out.child_tid = 0;
                for (u32 i = 0; i < 8; ++i) {
                    out.child_tid = (out.child_tid << 8) | buf[0x10 + i];
                }
                out.max_nodes = buf[0x20];
            }
            if (idx == 0 && n >= 0x3C) {
                out.transfer_size = LoadBE32(&buf[0x38]);
            }
            out.mask |= 1u << idx;
            if (out.mask == 0x1F) {
                out.all = true;
                out.ms_to_all = static_cast<u32>(platform::NowMs() - t_bind);
                NodeInfo info;
                if (e().GetNodeInformation(1, &info) != 0) {
                    Violation("probe: node 1 has no information (Azahar dereferences it)");
                } else {
                    std::memcpy(out.name, info.username, sizeof(out.name));
                }
                break;
            }
        }
        e().Unbind(1);
        e().DisconnectNetwork();
        if (!out.all && out.mask == 0) {
            out.ignored = true;
        }
        if (out.all) {
            std::lock_guard<std::mutex> l(m_);
            titles_.push_back({host, out.transfer_size});  // (scanned_title_info.emplace_back: the first of a host is the one read)
        }
        state_ = kInitialized;  // (StopScan)
        return out;
    }
    /// StartScan forgets the titles of every host (dlp_clt_base.cpp:134).
    void StartScan() {
        std::lock_guard<std::mutex> l(m_);
        titles_.clear();
    }

    /// StartSession: the connect as a client (3 s), then the session's thread. False = the connect failed.
    bool StartSession(const Mac& host) {
        state_ = kJoined;
        host_ = host;
        if (e().ConnectBeginDlp(host, channel_, ConnectionType::Client) != 0) {
            return false;
        }
        const u64 t0 = platform::NowMs();
        while (e().ConnectPoll() != 1 || e().status() != NetworkStatus::ConnectedAsClient) {
            if (platform::NowMs() - t0 > 3000) {
                e().DisconnectNetwork();
                return false;  // "Could not connect to dlp server (timed out)"
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        connected_ = true;
        thread_ = std::thread([this] { Manager(); });
        return true;
    }
    /// StopSession / Finalize: the thread ends (Unbind, Disconnect: one Deauthentication).
    void StopSession() {
        connected_ = false;
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    u32 state() const {
        return state_;
    }
    std::vector<u8> passphrase() {
        std::lock_guard<std::mutex> l(m_);
        return pass_;
    }
    std::vector<std::string> violations() {
        std::lock_guard<std::mutex> l(m_);
        return violations_;
    }
    /// When (platform::NowMs) the packets of each type were first taken: [type][0] for index 0, [type][1] for index 1.
    u64 first_ms(u8 type, u8 idx) {
        std::lock_guard<std::mutex> l(m_);
        return type < 8 && idx < 2 ? first_[type][idx] : 0;
    }
    u32 received(u8 type, u8 idx) {
        std::lock_guard<std::mutex> l(m_);
        return type < 8 && idx < 2 ? recv_[type][idx] : 0;
    }
    // The download (2026-12-07): Azahar's dlp_units_downloaded, dlp_units_total, current_content_block, and what was installed.
    u32 units() {
        std::lock_guard<std::mutex> l(m_);
        return units_;
    }
    u32 total() {
        std::lock_guard<std::mutex> l(m_);
        return total_;
    }
    u32 block() {
        std::lock_guard<std::mutex> l(m_);
        return block_;
    }
    bool installed() {
        std::lock_guard<std::mutex> l(m_);
        return installed_;
    }
    /// Installed and not refused (an Azahar without its system files refuses every CIA: "Could not install CIA").
    bool install_ok() {
        std::lock_guard<std::mutex> l(m_);
        return installed_ && !lacks_system_files;
    }
    /// The CIA the installation wrote: the set's contents in the order of the indexes.
    std::vector<u8> cia() {
        std::lock_guard<std::mutex> l(m_);
        return cia_;
    }
    LastAck last_ack() {
        std::lock_guard<std::mutex> l(m_);
        return last_ack_;
    }
    /// A fragment of the child addressed to everybody: a data frame of the session's channel (2) whose packet is a fragment's (type 4, 0x02,
    /// at least the header of 0x1C bytes, 01 8A 4A E3 at +0x10: DLPSrvr_ContentDistributionFragment). Nothing else is looked at: another
    /// channel's broadcasts (the announcement, a lobby, a game) are never one.
    static bool IsBroadcastFragment(const WifiPacket& w) {
        EtherType t;
        SecureDataHeader h;
        if (w.type != WifiPacket::Type::Data || !GetFrameEtherType(w.data, &t) || t != EtherType::SecureData || !ParseSecureDataHeader(w.data, &h) ||
            h.data_channel != 2 || h.ActualDataSize() < 0x1C || h.ActualDataSize() > w.data.size()) {
            return false;
        }
        const u8* p = w.data.data() + (w.data.size() - h.ActualDataSize());
        const bool fragment = p[0] == 4 && p[1] == 0x02 && p[0x10] == 0x01 && p[0x11] == 0x8A && p[0x12] == 0x4A && p[0x13] == 0xE3;
        return fragment && (w.destination_address == kBroadcastMac || h.dest_node_id == 0xFFFF);
    }

    Console con;
    std::atomic<u32> rtt_ms{0};
    std::atomic<bool> answer_auth{true}, answer_dist{true}, answer_finish{true}, answer_notice{true}, want_content{false};
    std::atomic<u32> timeouts{0};
    std::atomic<u32> probe_frames{0};
    std::atomic<bool> session_broken{false};  // a packet whose size field was not its length ended the session
    std::atomic<bool> leave_at_final{false};  // the game stops the session at the final (Mario Kart 7)
    std::atomic<bool> left{false};            // ... and it did: the session's thread has disconnected
    // The download (2026-12-07): what the host must never cause, counted (each is also a violation); the rig's own failure; Azahar's ending.
    std::atomic<u32> frags_duplicate{0};       // a fragment whose index was in the set already (counted anyway: the indexes after it move)
    std::atomic<u32> frags_extra{0};           // a fragment while not downloading (past the total, before the StartDistribution)
    std::atomic<u32> frags_broadcast{0};       // a fragment sent to everybody
    std::atomic<u32> frags_bad_size{0};        // frag_size beyond the packet (dropped) or a packet shorter than the fragment's header
    std::atomic<u32> frags_block_mismatch{0};  // the packet's block field is not the client's block, or frag_index >= 182
    std::atomic<u32> dist_restarts{0};         // a StartDistribution after the first fragment
    std::atomic<u32> radio_overwritten{0};     // frames the model's bind pushed out (the rig was too slow: never the host's fault)
    std::atomic<bool> no_title_info{false};    // asked for the content of a host it had no title of: the session ended
    std::atomic<bool> lacks_system_files{false};  // Azahar without otp.bin: the installation fails (the answers are the same)
    std::atomic<bool> install_mismatch{false};    // installed with fewer distinct indexes than the total (Azahar's warning, 762-767)

private:
    static u16 Be16(const u8* p) {
        return static_cast<u16>((p[0] << 8) | p[1]);
    }
    void Violation(const std::string& s) {
        std::lock_guard<std::mutex> l(m_);
        violations_.push_back(s);
    }
    /// An answer (PGen_SetPK: the header of the type, index 0, the resp_id of the packet answered) of `size` bytes.
    std::vector<u8> Answer(const std::vector<u8>& got, u8 type, u32 size) {
        std::vector<u8> a(size, 0);
        a[0] = type;
        a[1] = 0x02;
        a[4] = static_cast<u8>(size >> 8);
        a[5] = static_cast<u8>(size);
        a[6] = 0x02;
        a[12] = 0;
        a[13] = got[13];
        a[14] = got[14];
        a[15] = got[15];
        a[8] = 0x5A;  // (a checksum of Azahar's seed: nobody checks it)
        return a;
    }
    void Queue(std::vector<u8> a) {
        pending_.push_back({platform::NowMs() + rtt_ms.load(), std::move(a)});
    }
    void Flush() {
        const u64 now = platform::NowMs();
        for (std::size_t i = 0; i < pending_.size();) {
            if (pending_[i].first <= now) {
                e().SendTo(1, 2, static_cast<u32>(pending_[i].second.size()), 0, pending_[i].second.data(), pending_[i].second.size());
                pending_.erase(pending_.begin() + static_cast<long>(i));
            } else {
                ++i;
            }
        }
    }
    static constexpr u32 kContentRingBytes = 4u << 20;  // (about 2,800 fragments: Azahar's own queue has no limit)

    void Manager() {
        u32 ev = 0;
        CHECK_EQ(e().Bind(1, want_content ? kContentRingBytes : 0x3c00, 2, 1, &ev), 0u);
        {
            std::lock_guard<std::mutex> l(m_);
            set_.clear();  // (received_fragments is a local of the session's thread: 674)
            taken_any_ = false;
        }
        u32 poll = 100;
        std::vector<u8> buf(0x3c00);
        const u64 tick_ms = 2;  // (the answers that wait for the round trip are flushed at this rate; Azahar's 0 ms is a busy loop)
        u64 next_pull = platform::NowMs() + poll;
        bool more = false;  // (downloading: the next packet waiting is taken at once, Azahar's 0 ms poll)
        while (connected_) {
            if (!more) {
                std::this_thread::sleep_for(std::chrono::milliseconds(tick_ms));
            }
            more = false;
            Flush();
            if (platform::NowMs() < next_pull) {
                continue;
            }
            u32 n = 0;
            u16 src = 0;
            const bool got = e().PullPacket(1, 0x3c00, buf.data(), static_cast<u32>(buf.size()), &n, &src) == 0 && n != 0;
            next_pull = platform::NowMs() + poll;
            if (!got) {
                continue;
            }
            more = downloading_;
            std::vector<u8> pk(buf.begin(), buf.begin() + n);
            if (n < 16 || Be16(&pk[4]) != n) {
                session_broken = true;  // "Could not validate DLP packet header": out of the loop
                break;
            }
            const u8 type = pk[0], idx = pk[12];
            {
                std::lock_guard<std::mutex> l(m_);
                if (type < 8 && idx < 2) {
                    if (recv_[type][idx]++ == 0) {
                        first_[type][idx] = platform::NowMs();
                    }
                }
            }
            if (type == 2) {
                if (answer_auth) {
                    std::vector<u8> a = Answer(pk, 2, 0x18);
                    a[0x10] = 1;
                    a[0x16] = 0x01;
                    a[0x17] = 0x02;
                    Queue(std::move(a));
                }
            } else if (type == 3) {
                poll = 0;
                if (!answer_dist) {
                    continue;
                }
                if (!want_content) {
                    std::vector<u8> a = Answer(pk, 3, 0x18);
                    a[0x10] = 1;
                    Queue(std::move(a));
                    std::lock_guard<std::mutex> l(m_);
                    downloading_ = false;
                    state_ = kWaitingForServerReady;
                } else {
                    std::vector<u8> a = Answer(pk, 3, 0x38);
                    a[0x10] = 1;
                    a[0x15] = 0x20;  // (u16 BE 0x0020: the content is needed)
                    a[0x18] = 1;
                    std::lock_guard<std::mutex> l(m_);
                    downloading_ = true;
                    state_ = 6;  // Downloading
                    const Title* t = TitleOf(host_);
                    if (t == nullptr) {
                        no_title_info = true;  // "Tried to request content download, but title info was not cached": out of the loop, nothing sent
                        break;
                    }
                    if (taken_any_) {
                        ++dist_restarts;
                        violations_.push_back("content: a StartDistribution after the first fragment (the counts start again, the set does not)");
                    }
                    units_ = 0;
                    total_ = (t->transfer_size + 1439u) / 1440u;  // GetNumFragmentsFromTitleSize
                    block_ = 0;
                    Queue(std::move(a));
                }
            } else if (type == 4) {
                TakeFragment(pk);
            } else if (type == 5) {
                if (idx != 1) {
                    continue;  // "Received finish dist packet, but packet index was ..."
                }
                if (n < 0x18) {
                    Violation("session: a Finish shorter than 0x18 (Azahar reads a null body)");
                }
                if (answer_finish) {
                    std::vector<u8> a = Answer(pk, 5, 0x1C);
                    a[0x10] = 1;
                    std::lock_guard<std::mutex> l(m_);
                    const bool finished = units_ % 182u == 0 || units_ == total_;  // FinishedCurrentContentBlock
                    a[0x14] = finished ? 1 : 0;      // finished_cur_block
                    a[0x15] = downloading_ ? 1 : 0;  // needs_content
                    StoreBE32(&a[0x16], block_);     // seq_ack: current_content_block
                    last_ack_.taken = true;
                    last_ack_.label = pk[13];
                    last_ack_.finished = finished;
                    last_ack_.needs = downloading_;
                    last_ack_.seq_ack = block_;
                    Queue(std::move(a));
                }
            } else if (type == 6) {
                if (idx == 0) {
                    poll = 100;
                    if (answer_notice) {
                        std::vector<u8> a = Answer(pk, 6, 0x18);
                        a[0x10] = 1;
                        a[0x14] = 9;
                        Queue(std::move(a));
                    }
                } else if (idx == 1) {
                    if (n < 0x20) {
                        Violation("session: a final shorter than 0x20 (Azahar reads a null body)");
                        continue;
                    }
                    {
                        std::lock_guard<std::mutex> l(m_);
                        state_ = kComplete;
                        pass_.assign(pk.begin() + 0x14, pk.begin() + 0x14 + 9);
                    }
                    if (leave_at_final) {
                        break;
                    }
                }
            }
        }
        Flush();
        UdsEngine::UnbindInfo info;
        e().Unbind(1, &info);
        radio_overwritten += info.overwritten;
        e().DisconnectNetwork();
        left = true;
    }

    struct Title {
        Mac host;
        u32 transfer_size;
    };
    /// GetCachedTitleInfoIdx: the first title kept for that host (m_ held).
    const Title* TitleOf(const Mac& host) const {
        for (const Title& t : titles_) {
            if (t.host == host) {
                return &t;
            }
        }
        return nullptr;
    }
    /// A fragment of the child (dlp_clt_base.cpp:741-778), on the session's thread.
    void TakeFragment(const std::vector<u8>& pk) {
        std::lock_guard<std::mutex> l(m_);
        if (!downloading_) {
            ++frags_extra;
            violations_.push_back("content: an extra fragment (past the total, or before the StartDistribution): dropped");
            return;
        }
        if (pk.size() < 0x1C) {
            ++frags_bad_size;
            violations_.push_back("content: a fragment shorter than its header (Azahar reads a null body)");
            return;
        }
        const u32 pk_block = LoadBE32(&pk[0x14]);
        const u16 frag_index = LoadBE16(&pk[0x18]), frag_size = LoadBE16(&pk[0x1A]);
        if (frag_size > pk.size() - 0x1C) {
            ++frags_bad_size;
            violations_.push_back("content: a fragment whose size is beyond its packet (Azahar drops it, uncounted)");
            return;
        }
        if (pk_block != block_ || frag_index >= 182) {
            ++frags_block_mismatch;
            violations_.push_back("content: a fragment of block " + std::to_string(pk_block) + " index " + std::to_string(frag_index) + " while the client is in block " +
                                  std::to_string(block_) + " (Azahar places it by its own block)");
        }
        const u32 index = static_cast<u32>(frag_index + 182u * block_);
        if (!set_.emplace(index, std::vector<u8>(pk.begin() + 0x1C, pk.begin() + 0x1C + frag_size)).second) {
            ++frags_duplicate;
            violations_.push_back("content: fragment " + std::to_string(index) + " taken twice (counted twice: the indexes after it move)");
        }
        taken_any_ = true;
        ++units_;
        if (units_ == total_) {
            downloading_ = false;  // "Finished downloading content. Installing..."
            install_mismatch = set_.size() != total_;
            cia_.clear();
            for (const auto& f : set_) {
                cia_.insert(cia_.end(), f.second.begin(), f.second.end());
            }
            installed_ = true;
            state_ = kWaitingForServerReady;
        } else if (units_ % 182u == 0) {
            ++block_;  // (u16 in Azahar: 124 blocks at most in the games we know)
        }
    }

    u8 channel_;
    u16 name_[kNameUnits];
    std::atomic<u32> state_{0};
    std::atomic<bool> connected_{false};
    std::thread thread_;
    Mac host_{};
    std::vector<std::pair<u64, std::vector<u8>>> pending_;  // (the session's thread only)
    std::mutex m_;
    std::vector<u8> pass_;
    std::vector<std::string> violations_;
    u32 recv_[8][2] = {};
    u64 first_[8][2] = {};
    // the download (m_ held): the titles the probes kept, Azahar's counts, the set of fragments by index (a session's: emptied when its
    // thread starts), what was installed, the last Finish answered
    std::vector<Title> titles_;
    bool downloading_ = false;
    bool taken_any_ = false;
    u32 units_ = 0, total_ = 0;
    u16 block_ = 0;
    std::map<u32, std::vector<u8>> set_;
    bool installed_ = false;
    std::vector<u8> cia_;
    LastAck last_ack_;
};
