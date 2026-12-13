// 1.1.5: the HOST of a game of the real Download Play SENDS its child to an Azahar that asks for it (analysis/dlp-invio-figlio-2026-12-04/
// PROGETTO.md, steps 4 and 5; the user's decisions D0-D13 there). An Azahar has no child of its own: its Download Play application asks the host for
// the content (A4 with 0x20) and installs the CIA it is given. The host's adapter (azl/dlp_real_net.hpp) speaks the dialogue; this object is what
// lies between it and the file: the plugin's thread opens the child's CIA in the game's RomFS and reads it ahead into a ring, the network thread
// takes the fragments out of the ring and keeps the count of what the client confirmed. ONE client at a time (D5): the others wait in line in the
// adapter. A console NEVER receives a child this way (D10): nothing here runs on a searcher, and the searcher's parser refuses a fragment.
//
// WHICH GAMES (D2/D3, D7): every game whose Download Play column says RealDlp (azl/title_rules.hpp, read only), while kSendChild is on - a constant,
// no menu. The ids of today are asserted below.
// THE WIRE (Azahar's dlp_clt_base.cpp, transcribed in Tests/azahar_dlp_peer.hpp): the client counts ceil(transfer_size / 1440) fragments from the
// title the announcement carried and installs at that count; a fragment is placed by the client's OWN block (182 fragments) and its index in it.
// So never a fragment past that count, the last one exactly what is left of transfer_size, each once, in order, to that client only. A Finish with a
// label of ours (0x10..0xFF, round) after every 8th fragment of a block, after its 182nd and after the last is a probe: the client answers it with
// its counts (finished = a whole block or all, needs = still downloading, seq_ack = its block), and the answer that does not fit what was sent
// before the probe means a fragment was lost (AnswerFits) - the client cannot be repaired (its count went on without it): the send stops (D6).
// The first fragment of a block waits for the right answer to the probe that closed the one before (the barrier: a loss is always seen at the
// latest at its block's end, before anything of the next block went); at most kSendWindow fragments not confirmed (the room's queue, the
// TxQueue's 32 KB: azl/dlp_real_net.cpp asserts it). A probe not answered in kProbeResendMs is asked again with a new label (Azahar answers every
// one, in order: an answer to a probe whose place went to a later one is a late copy, Stale). The send stops after kSendSilenceMs without an
// answer while fragments are in flight (kLastProbeMs on the last probe: Azahar installs before it answers), and after kFeedStallMs with nothing
// to send (the plugin's thread gave nothing). No cap on the size (D8).
// THREADS. The plugin's side (P: Publish once, then Serve at every Tick, TakeNote, taken, Drop: Plugin::ServeChildFeed in Sources/ctr/plugin.cpp)
// and the network's side (N: everything else - the adapter on the network thread, and on a game thread under the hub's mutex: ForgetGone,
// Kick, Release) share only atomics: the phase, the count of fragments produced and of fragments consumed, the failure, the notes' counters.
// The ring is the plugin's: allocated when it opens
// the file, given back only by Serve (Done) or Drop, never by the network's side (D4: it exists only while a child is sent; no memory, no send).
// No allocation, no log, no lock here: what happened goes to the notes (a ring of kFeedNotes) for the plugin's thread to show and log.
#pragma once

#include <atomic>

#include "azl/common.hpp"
#include "azl/dlp_real_wire.hpp"
#include "azl/title_rules.hpp"

namespace azl {
namespace dlp_real {

// >>> game-thread code (Tests/policy_check.sh: no printf family, no Log()/DebugEvent() with a format, no big buffer)

/// D7: the host sends its child to an Azahar that asks for it. Off = today's ejection for everybody. A constant, no menu; the static_asserts below hold for
/// either value (12/12: with `false` the plugin builds and nobody sends). The tests of the shipped value say `true` on purpose and are the ones to change with
/// it: Tests/dlp_real_net_test.cpp (FEED_Alone), Tests/plugin_dlp_test.cpp, the send scenarios of Tests/dlp_real_island_test.cpp (part D) and of
/// Tests/dlp_real_room_probe.cpp, and the pin and the mutant of the switch in Tests/policy_check.sh and Tests/policy_mutants.py.
inline constexpr bool kSendChild = true;
/// Whether the game `game_tid` (the application's id) sends its child: every RealDlp row (D2/D3), while `on`.
constexpr bool SendsChildIf(bool on, u64 game_tid) {
    return on && title_rules::DlpOf(game_tid).mode == DlpGameMode::RealDlp;
}
constexpr bool SendsChild(u64 game_tid) {
    return SendsChildIf(kSendChild, game_tid);
}

/// The games of the real Download Play today (their rows of azl/title_rules.hpp): every id of every region sends (the user's rule: all the regions). On
/// consoles it was seen with four of these ids, the European ones (2026-12-10 and 11: Luigi's Mansion, Mario Kart 7, Island Tour, Kirby: Planet Robobot);
/// the other twelve send by the table.
inline constexpr u64 kSendingToday[] = {
    0x00040000000DD400ULL, 0x00040000000F8100ULL, 0x00040000000F8200ULL, 0x0004000000119300ULL, 0x0004000000119B00ULL,  // Mario Party: Island Tour
    0x0004000000183600ULL, 0x000400000017C600ULL,                                                                       // Kirby Planet Robobot
    0x0004000000030700ULL, 0x0004000000030800ULL, 0x0004000000030600ULL, 0x0004000000030A00ULL, 0x000400000008B400ULL,  // Mario Kart 7
    0x00040000001D1A00ULL, 0x00040000001D1900ULL, 0x00040000001D1800ULL, 0x00040000001D4F00ULL,                         // Luigi's Mansion
};
constexpr bool EverySends() {
    for (u64 game : kSendingToday) {
        if (!SendsChildIf(true, game)) {  // (what the table says, whatever kSendChild is: the switch off must not stop the build)
            return false;
        }
    }
    return true;
}
static_assert(EverySends(), "every game of the real Download Play sends its child (D2/D3), in every region");
static_assert(!SendsChild(0x000400000010C000ULL), "Kirby Triple Deluxe speaks the dialect (Lobby): it never sends");
static_assert(!SendsChild(0x00040000001C2100ULL), "Kirby Battle Royale only answers the wireless check (ProbeOnly): it never sends");
static_assert(!SendsChild(0x00040001001D1A00ULL), "a child's id is no game's: only the application's id says it");
static_assert(!SendsChildIf(false, 0x00040000001D1A00ULL), "kSendChild off: nobody sends");

// The ring the plugin's thread reads into: two halves of kFeedHalfFragments fragments, one read per half (the last one short).
constexpr u32 kFeedHalfFragments = 8;
constexpr u32 kFeedRingFragments = 2 * kFeedHalfFragments;
constexpr u32 kFeedRingBytes = kFeedRingFragments * kFragmentBytes;
// The send: the window, the probes, the times.
constexpr u32 kSendWindow = 16;         // fragments sent and not confirmed, at most
constexpr u32 kProbeEvery = 8;          // a probe after every 8th fragment of a block (and after its 182nd, and after the last)
constexpr u32 kSendPerPump = 4;         // fragments per Pump of the network thread
constexpr u32 kProbeSlots = 3;          // the probes remembered: the two a full window holds and one asked again
constexpr u32 kProbeResendMs = 2000;    // a probe without its answer is asked again (a new label) after this
constexpr u32 kSendSilenceMs = 30000;   // fragments in flight and no answer for this long: stopped
constexpr u32 kLastProbeMs = 90000;     // ... on the last probe (Azahar installs the CIA before it answers)
constexpr u32 kFeedOpenMs = 5000;       // the plugin's thread has not opened the file in this long: today's ejection
constexpr u32 kFeedStallMs = 30000;     // nothing in flight and nothing to send for this long (the plugin's thread gave nothing): stopped
constexpr u8 kFirstLabel = 0x10;        // the probes' labels go 0x10..0xFF and round (the dialogue's own Finish is 2)
constexpr u32 kFeedNotes = 8;           // the notes' ring
static_assert(kFeedRingBytes == 2u * 11520u, "the ring: two halves of 8 fragments (PROGETTO 2)");
static_assert(kSendWindow == 2 * kProbeEvery && kProbeSlots == kSendWindow / kProbeEvery + 1, "a full window holds two probes; one more place for a probe asked again");
static_assert(kProbeResendMs < kSendSilenceMs && kSendSilenceMs < kLastProbeMs && kFeedOpenMs < kSendSilenceMs, "the times, shortest first");
static_assert(kBlockFragments % kProbeEvery != 0, "a block's end is a probe of its own (its 182nd fragment is no 8th)");
static_assert(256 % kFeedNotes == 0, "the notes' u8 counters wrap on a whole ring");

/// The length of fragment `f` of a child of `transfer` bytes: 1440, the last one what is left, 0 past the count the client keeps.
constexpr u32 FragmentLength(u32 f, u32 transfer) {
    return f < FragmentsFor(transfer) ? (transfer - f * kFragmentBytes < kFragmentBytes ? transfer - f * kFragmentBytes : kFragmentBytes) : 0u;
}
/// A probe goes after the `sent`-th fragment: every 8th of a block, a block's end, the last.
constexpr bool ProbeAfter(u32 sent, u32 total) {
    return sent == total || (sent % kBlockFragments) % kProbeEvery == 0;
}
/// Fragment `f` may go now: one of the count, inside the window, and the first of a block only when the block before is confirmed whole.
constexpr bool MaySend(u32 f, u32 confirmed, u32 total) {
    return f < total && f - confirmed < kSendWindow && (f % kBlockFragments != 0 || f == confirmed);
}
/// The client's answer to the probe sent after `u` fragments is the one of a client that has all `u`: at the end it needs nothing more; before,
/// it still downloads, says a block finished exactly at a block's end, and its block is u / 182.
constexpr bool AnswerFits(u32 u, u32 total, bool finished, bool needs, u32 seq_ack) {
    return u == total ? !needs : (needs && finished == (u % kBlockFragments == 0) && seq_ack == u / kBlockFragments);
}

class ChildFeed {
public:
    /// Why a client was not sent the child, or why the send stopped.
    enum class Cause : u8 {
        None = 0,
        NoSource,   // the plugin published nothing (no title read, or not a game that sends)
        Game,       // the running game does not send (its row, or kSendChild off)
        Child,      // the client asked for another child than the one published
        Size,       // the announcement's transfer_size is not the published one (or none)
        Untitled,   // a group of the announcement went out without the title: a client may count its fragments from zero
        Open,       // the plugin's thread did not open the file (failed, or not within kFeedOpenMs)
        Short,      // the file is shorter than cia_at + transfer_size
        Memory,     // no memory for the ring
        Read,       // a read failed
        Lost,       // an answer that does not fit: a fragment was lost
        Silence,    // no answer for kSendSilenceMs (kLastProbeMs on the last probe)
        Stall,      // nothing to send for kFeedStallMs
        Gone,       // the client left the network
        Kicked,     // the lobby threw it out
        Closed,     // the host's network ended
    };
    enum class Event : u8 { None = 0, Start, End, Stop, Refuse };
    /// What an answer to a probe was.
    enum class Answered : u8 { Stale = 0, Goes, Done, Lost };
    /// What Check says the network's side must do.
    enum class Due : u8 { Nothing = 0, Ask, Stop };
    // The phase (the plugin's thread and the network's side hand it over: Idle -N-> WantOpen -P-> Open / Failed -N-> Done -P-> Idle).
    static constexpr u8 kIdle = 0;
    static constexpr u8 kWantOpen = 1;
    static constexpr u8 kOpen = 2;
    static constexpr u8 kFailed = 3;
    static constexpr u8 kDone = 4;

    /// What the plugin publishes for the running game, once (LateInit, when it read the title): the game, where the child's CIA starts in the file
    /// it reads it from, the transfer_size the announcement carries, the child, the medium of the file.
    struct Source {
        u64 game_tid;
        u64 cia_at;
        u32 transfer;
        u32 child_tid_low;
        u8 media;
    };
    /// The plugin's file and memory (its thread only): open the child's file (read only: the game's RomFS) and say its size, read `n` bytes at
    /// `at`, close it, a ring, the ring back.
    struct File {
        void* ctx;
        bool (*open_file)(void* ctx, const Source& src, u64* size);
        bool (*read_file)(void* ctx, u64 at, u8* out, u32 n);
        void (*close_file)(void* ctx);
        u8* (*alloc_ring)(void* ctx, u32 bytes);
        void (*release_ring)(void* ctx, u8* ring);
    };
    /// One thing that happened, for the plugin's thread (D9: the notices of the start, the end, the stop and the refusal). The MAC names the
    /// player on the screen (the room's name for it); the log says the node, never the MAC.
    struct Note {
        Mac mac;
        Event event;
        Cause cause;
        u8 node;        // the client's node
        u32 fragments;  // sent (End, Stop)
        u32 total;      // the client's count
    };
    struct Counters {
        u32 begun, started, ended, stopped, refused;
        u32 fragments, probes, asked_again, stale, in_flight_max, notes_lost;
    };

    // ---- the plugin's thread ----

    /// Once; a second call changes nothing.
    void Publish(const Source& src) {
        if (published_.load(std::memory_order_acquire)) {
            return;
        }
        src_ = src;
        published_.store(true, std::memory_order_release);
    }
    /// At every Tick: the open the network's side asked for, the reads ahead, and what a finished send held given back.
    void Serve(const File& f) {
        u8 ph = phase_.load(std::memory_order_acquire);
        if (ph == kWantOpen) {
            OpenChild(f);
            ph = phase_.load(std::memory_order_acquire);
        }
        if (ph == kOpen) {
            Fill(f);
            ph = phase_.load(std::memory_order_acquire);
        }
        if (ph == kDone) {
            Free(f);
            phase_.store(kIdle, std::memory_order_release);
        }
    }
    /// The plugin ends (the network's side no longer touches the feed): whatever is held given back.
    void Drop(const File& f) {
        Free(f);
        phase_.store(kIdle, std::memory_order_release);
    }
    /// The oldest note, false if none.
    bool TakeNote(Note* out) {
        const u8 got = notes_out_.load(std::memory_order_relaxed);
        if (got == notes_in_.load(std::memory_order_acquire)) {
            return false;
        }
        *out = notes_[got % kFeedNotes];
        notes_out_.store(static_cast<u8>(got + 1), std::memory_order_release);
        return true;
    }
    /// The fragments the network's side took out of the ring in the send under way, or in the last one (the line of progress of the log).
    u32 taken() const {
        return consumed_.load(std::memory_order_acquire);
    }

    // ---- the network's side ----

    /// Whether a client that asks for `child_low`, whose announcement said `announced` bytes, can be sent the child: None, or why not.
    Cause Offers(u32 child_low, u32 announced) const {
        if (!published_.load(std::memory_order_acquire)) {
            return Cause::NoSource;
        }
        if (!SendsChild(src_.game_tid)) {
            return Cause::Game;
        }
        if (src_.child_tid_low != child_low) {
            return Cause::Child;
        }
        if (src_.transfer == 0 || src_.transfer != announced) {
            return Cause::Size;
        }
        return Cause::None;
    }
    /// The send to `node` begins: the plugin's thread is asked to open the file. Only with nothing under way and nothing held (Idle).
    bool Begin(u8 node, const Mac& mac, u32 now) {
        if (node == 0 || node_ != 0 || phase_.load(std::memory_order_acquire) != kIdle || !published_.load(std::memory_order_acquire)) {
            return false;
        }
        node_ = node;
        mac_ = mac;
        total_ = FragmentsFor(src_.transfer);
        sent_ = 0;
        confirmed_ = 0;
        label_ = 0;
        probe_next_ = 0;
        for (u32 i = 0; i < kProbeSlots; ++i) {
            probes_[i] = Probe();
        }
        begun_ms_ = now;
        heard_ms_ = now;
        asked_ms_ = now;
        consumed_.store(0, std::memory_order_relaxed);
        fail_.store(Cause::None, std::memory_order_relaxed);
        phase_.store(kWantOpen, std::memory_order_release);
        ++counters_.begun;
        return true;
    }
    /// Before the start: the open failed, or did not come within kFeedOpenMs (`why`).
    bool OpenFailed(u32 now, Cause* why) const {
        const u8 ph = phase_.load(std::memory_order_acquire);
        if (ph == kFailed) {
            *why = failure();
            return true;
        }
        if (ph == kWantOpen && Elapsed(now, begun_ms_) >= kFeedOpenMs) {
            *why = Cause::Open;
            return true;
        }
        return false;
    }
    /// The file is open: the fragments go from now (the silence counts from here).
    void Started(u32 now) {
        heard_ms_ = now;
        asked_ms_ = now;
        Push(node_, mac_, Event::Start, Cause::None, 0);
        ++counters_.started;
    }
    /// The next fragment that may go now (its number, its length), in the ring; null if none.
    const u8* Next(u32* frag, u16* bytes) const {
        if (node_ == 0 || phase_.load(std::memory_order_acquire) != kOpen || sent_ >= produced_.load(std::memory_order_acquire) ||
            !MaySend(sent_, confirmed_, total_)) {
            return nullptr;
        }
        *frag = sent_;
        *bytes = static_cast<u16>(FragmentLength(sent_, src_.transfer));
        return ring_ + (sent_ % kFeedRingFragments) * kFragmentBytes;
    }
    /// The fragment Next gave went: true = a probe goes after it.
    bool Went(u32 now) {
        if (sent_ == confirmed_) {
            heard_ms_ = now;  // (the silence counts from the first fragment in flight)
        }
        ++sent_;
        consumed_.store(sent_, std::memory_order_release);
        ++counters_.fragments;
        if (sent_ - confirmed_ > counters_.in_flight_max) {
            counters_.in_flight_max = sent_ - confirmed_;
        }
        return ProbeAfter(sent_, total_);
    }
    /// A probe after the fragments sent so far: its label (a new one).
    u8 Ask(u32 now) {
        label_ = label_ >= kFirstLabel && label_ < 0xFF ? static_cast<u8>(label_ + 1) : kFirstLabel;
        Probe& p = probes_[probe_next_];
        probe_next_ = static_cast<u8>((probe_next_ + 1) % kProbeSlots);
        p.u = sent_;
        p.label = label_;
        p.live = true;
        asked_ms_ = now;
        ++counters_.probes;
        return label_;
    }
    /// The client's answer to the probe `label`: confirms it and every probe before it (the channel keeps the order), or says a fragment was lost;
    /// an answer to no probe remembered is a late copy.
    Answered Answer(u8 label, bool finished, bool needs, u32 seq_ack, u32 now) {
        for (u32 i = 0; i < kProbeSlots; ++i) {
            const Probe& p = probes_[i];
            if (!p.live || p.label != label) {
                continue;
            }
            if (!AnswerFits(p.u, total_, finished, needs, seq_ack)) {
                return Answered::Lost;
            }
            if (p.u > confirmed_) {
                confirmed_ = p.u;
            }
            for (u32 k = 0; k < kProbeSlots; ++k) {
                if (probes_[k].live && probes_[k].u <= confirmed_) {
                    probes_[k].live = false;
                }
            }
            heard_ms_ = now;
            return confirmed_ == total_ ? Answered::Done : Answered::Goes;
        }
        ++counters_.stale;
        return Answered::Stale;
    }
    /// The times and the plugin's side, at every step of the send: a probe to ask again, or the reason to stop.
    Due Check(u32 now, Cause* why) {
        if (node_ == 0) {
            return Due::Nothing;
        }
        if (phase_.load(std::memory_order_acquire) == kFailed) {
            *why = failure();
            return Due::Stop;
        }
        if (sent_ != confirmed_) {
            if (Elapsed(now, heard_ms_) >= (sent_ == total_ ? kLastProbeMs : kSendSilenceMs)) {
                *why = Cause::Silence;
                return Due::Stop;
            }
            if (Elapsed(now, asked_ms_) >= kProbeResendMs) {
                ++counters_.asked_again;
                return Due::Ask;
            }
        } else if (Elapsed(now, heard_ms_) >= kFeedStallMs) {
            *why = Cause::Stall;
            return Due::Stop;
        }
        return Due::Nothing;
    }
    /// The last answer came: the client has the child.
    void Complete() {
        if (node_ == 0) {
            return;
        }
        Push(node_, mac_, Event::End, Cause::None, sent_);
        ++counters_.ended;
        Let();
    }
    /// The send under way stops (`why`); nothing if none.
    void Stop(Cause why) {
        if (node_ == 0) {
            return;
        }
        Push(node_, mac_, Event::Stop, why, sent_);
        ++counters_.stopped;
        Let();
    }
    /// The send that began never started (`why`: the open): the client gets today's ejection.
    void Abort(Cause why) {
        if (node_ == 0) {
            return;
        }
        Push(node_, mac_, Event::Refuse, why, 0);
        ++counters_.refused;
        Let();
    }
    /// A client (`node`, `mac`) that is not sent the child (`why`), told to the plugin's thread.
    void Refuse(u8 node, const Mac& mac, Cause why) {
        Push(node, mac, Event::Refuse, why, 0);
        ++counters_.refused;
    }

    u8 node() const {
        return node_;
    }
    u8 phase() const {
        return phase_.load(std::memory_order_acquire);
    }
    Cause failure() const {
        return fail_.load(std::memory_order_acquire);
    }
    u32 sent() const {
        return sent_;
    }
    u32 confirmed() const {
        return confirmed_;
    }
    u32 total() const {
        return total_;
    }
    bool published() const {
        return published_.load(std::memory_order_acquire);
    }
    const Counters& counters() const {
        return counters_;
    }

private:
    struct Probe {
        u32 u = 0;        // the fragments sent before it
        u8 label = 0;
        bool live = false;
    };
    static u32 Elapsed(u32 now, u32 stamp) {
        const s32 d = static_cast<s32>(now - stamp);
        return d < 0 ? 0u : static_cast<u32>(d);
    }
    /// The network's side lets the send go: the plugin's thread gives back what it holds at its next Serve.
    void Let() {
        node_ = 0;
        phase_.store(kDone, std::memory_order_release);
    }
    void Push(u8 node, const Mac& mac, Event e, Cause c, u32 fragments) {
        const u8 in = notes_in_.load(std::memory_order_relaxed);
        if (static_cast<u8>(in - notes_out_.load(std::memory_order_acquire)) >= kFeedNotes) {
            ++counters_.notes_lost;
            return;
        }
        notes_[in % kFeedNotes] = Note{mac, e, c, node, fragments, total_};
        notes_in_.store(static_cast<u8>(in + 1), std::memory_order_release);
    }
    // the plugin's thread
    void OpenChild(const File& f) {
        u64 size = 0;
        Cause why = Cause::None;
        if (!f.open_file(f.ctx, src_, &size)) {
            why = Cause::Open;
        } else {
            open_ = true;
            if (size < src_.cia_at + src_.transfer) {
                why = Cause::Short;
            } else {
                ring_ = f.alloc_ring(f.ctx, kFeedRingBytes);
                why = ring_ == nullptr ? Cause::Memory : Cause::None;
            }
            if (why != Cause::None) {
                f.close_file(f.ctx);
                open_ = false;
            }
        }
        u8 want = kWantOpen;
        if (why != Cause::None) {
            fail_.store(why, std::memory_order_relaxed);
            phase_.compare_exchange_strong(want, kFailed, std::memory_order_acq_rel);
            return;
        }
        produced_.store(0, std::memory_order_relaxed);
        phase_.compare_exchange_strong(want, kOpen, std::memory_order_acq_rel);  // (refused: the network's side let it go meanwhile - Done, freed below)
    }
    /// Up to two reads ahead, each into a free half of the ring.
    void Fill(const File& f) {
        const u32 count = FragmentsFor(src_.transfer);
        for (u32 k = 0; k < 2; ++k) {
            const u32 p = produced_.load(std::memory_order_relaxed);
            if (p >= count || p - consumed_.load(std::memory_order_acquire) > kFeedHalfFragments) {
                return;
            }
            const u32 left = src_.transfer - p * kFragmentBytes;
            const u32 n = left < kFeedHalfFragments * kFragmentBytes ? left : kFeedHalfFragments * kFragmentBytes;
            if (!f.read_file(f.ctx, src_.cia_at + static_cast<u64>(p) * kFragmentBytes, ring_ + (p % kFeedRingFragments) * kFragmentBytes, n)) {
                fail_.store(Cause::Read, std::memory_order_relaxed);
                u8 want = kOpen;
                phase_.compare_exchange_strong(want, kFailed, std::memory_order_acq_rel);
                return;
            }
            produced_.store(p + FragmentsFor(n), std::memory_order_release);
        }
    }
    /// The ring back and the file closed (the plugin's thread only: Serve at Done, Drop).
    void Free(const File& f) {
        if (ring_ != nullptr) {
            f.release_ring(f.ctx, ring_);
            ring_ = nullptr;
        }
        if (open_) {
            f.close_file(f.ctx);
            open_ = false;
        }
    }

    // shared (written once before published_, or atomics)
    Source src_ = {};
    std::atomic<bool> published_{false};
    std::atomic<u8> phase_{kIdle};
    std::atomic<Cause> fail_{Cause::None};
    std::atomic<u32> produced_{0};  // fragments in the ring from the start (the plugin's thread)
    std::atomic<u32> consumed_{0};  // fragments taken out of it (the network's side)
    u8* ring_ = nullptr;            // the plugin's thread writes it before the phase says Open, and frees it only at Done
    // the plugin's thread only
    bool open_ = false;
    // the network's side only
    u8 node_ = 0;
    u8 label_ = 0;
    u8 probe_next_ = 0;
    Mac mac_ = {};
    u32 total_ = 0;
    u32 sent_ = 0;
    u32 confirmed_ = 0;
    u32 begun_ms_ = 0;
    u32 heard_ms_ = 0;  // the last answer that fitted, or the first fragment after a time with none in flight
    u32 asked_ms_ = 0;  // the last probe
    Probe probes_[kProbeSlots];
    Counters counters_ = {};
    // the notes: the network's side writes, the plugin's thread reads
    Note notes_[kFeedNotes] = {};
    std::atomic<u8> notes_in_{0};
    std::atomic<u8> notes_out_{0};
};

// <<< game-thread code

}  // namespace dlp_real
}  // namespace azl
