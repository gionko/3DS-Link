// The plugin's side of the child's feed in the tests (1.1.5, analysis/dlp-invio-figlio-2026-12-04/PROGETTO.md, steps 5 and 6): the file the
// plugin's thread opens - here an image in memory, `cia_at` bytes of something else and then a synthetic CIA (no Nintendo data: Tests/
// dlp_real_net_test.cpp's SyntheticCia) - with what it was asked and the faults a scenario wants, and the plugin's thread that serves the feed
// (ChildFeed::Serve every millisecond, as the plugin's Tick will). The test's own thread or network thread is the network's side.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include "azl/dlp_child_feed.hpp"
#include "azl/dlp_title_block.hpp"

class FakeChildFile {
public:
    using Feed = azl::dlp_real::ChildFeed;
    /// `cia` at `cia_at` of an image of cia_at + cia.size() bytes (before it a pattern that is not the CIA's).
    FakeChildFile(const std::vector<azl::u8>& cia, azl::u64 cia_at) {
        image_.assign(static_cast<std::size_t>(cia_at), 0xA5);
        image_.insert(image_.end(), cia.begin(), cia.end());
    }
    Feed::File file() {
        Feed::File f;
        f.ctx = this;
        f.open_file = [](void* c, const Feed::Source& s, azl::u64* size) { return static_cast<FakeChildFile*>(c)->Open(s, size); };
        f.read_file = [](void* c, azl::u64 at, azl::u8* out, azl::u32 n) { return static_cast<FakeChildFile*>(c)->Read(at, out, n); };
        f.close_file = [](void* c) { static_cast<FakeChildFile*>(c)->Close(); };
        f.alloc_ring = [](void* c, azl::u32 n) { return static_cast<FakeChildFile*>(c)->Alloc(n); };
        f.release_ring = [](void* c, azl::u8* p) { static_cast<FakeChildFile*>(c)->Release(p); };
        return f;
    }
    /// Nothing is open and no ring is held, and every open was closed and every ring given back.
    bool Balanced() const {
        return open_now == 0 && rings_now == 0 && opens == closes && allocs == releases;
    }

    // what the feed asked
    std::atomic<int> open_calls{0};  // opens asked, failed ones included (counted as the open starts)
    std::atomic<int> opens{0}, closes{0}, allocs{0}, releases{0}, reads{0};
    std::atomic<int> open_now{0}, rings_now{0};
    std::atomic<azl::u64> furthest{0};      // the end of the furthest read
    std::atomic<azl::u32> ring_bytes{0};    // what the last alloc asked
    std::atomic<azl::u64> source_cia_at{0};  // the source the last open was given
    std::atomic<azl::u32> source_transfer{0};
    // faults
    std::atomic<bool> fail_open{false}, fail_alloc{false};
    std::atomic<int> fail_read_at{-1};      // that read (from 0) fails, and every one after it
    std::atomic<azl::u64> size_cut{0};      // the size the open says is the image's minus this
    std::atomic<azl::u32> open_delay_ms{0};  // the open takes this long (the plugin's thread busy)

private:
    bool Open(const Feed::Source& s, azl::u64* size) {
        source_cia_at = s.cia_at;
        source_transfer = s.transfer;
        ++open_calls;
        if (open_delay_ms.load() != 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(open_delay_ms.load()));
        }
        if (fail_open) {
            return false;
        }
        ++opens;
        ++open_now;
        *size = image_.size() - size_cut.load();
        return true;
    }
    bool Read(azl::u64 at, azl::u8* out, azl::u32 n) {
        const int k = reads++;
        if (open_now == 0 || (fail_read_at >= 0 && k >= fail_read_at) || at + n > image_.size()) {
            return false;
        }
        std::memcpy(out, image_.data() + at, n);
        azl::u64 end = at + n, was = furthest.load();
        while (end > was && !furthest.compare_exchange_weak(was, end)) {
        }
        return true;
    }
    void Close() {
        ++closes;
        --open_now;
    }
    azl::u8* Alloc(azl::u32 n) {
        ring_bytes = n;
        if (fail_alloc) {
            return nullptr;
        }
        ++allocs;
        ++rings_now;
        return static_cast<azl::u8*>(std::malloc(n));
    }
    void Release(azl::u8* p) {
        ++releases;
        --rings_now;
        std::free(p);
    }

    std::vector<azl::u8> image_;
};

/// The plugin's thread: Serve every millisecond (Hold: the thread is busy elsewhere, nothing is served). At the end the feed is dropped
/// (what is held given back): destroy it only when the network's side no longer touches the feed.
class FeedServer {
public:
    FeedServer(azl::dlp_real::ChildFeed& feed, const azl::dlp_real::ChildFeed::File& file) : feed_(feed), file_(file), thread_([this] { Run(); }) {}
    ~FeedServer() {
        stop_ = true;
        thread_.join();
        feed_.Drop(file_);
    }
    void Hold(bool on) {
        held_ = on;
    }
    azl::u64 rounds() const {
        return rounds_;
    }

private:
    void Run() {
        while (!stop_) {
            if (!held_) {
                feed_.Serve(file_);
                ++rounds_;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    azl::dlp_real::ChildFeed& feed_;
    azl::dlp_real::ChildFeed::File file_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> held_{false};
    std::atomic<azl::u64> rounds_{0};
    std::thread thread_;
};

/// A synthetic child (no Nintendo data): `size` bytes of a generator of its own, different for every seed.
inline std::vector<azl::u8> SyntheticChild(azl::u32 size, azl::u32 seed) {
    std::vector<azl::u8> v(size);
    azl::u32 x = seed * 2654435761u + 1u;
    for (azl::u32 i = 0; i < size; ++i) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        v[i] = static_cast<azl::u8>(x >> 8);
    }
    return v;
}

/// The title the plugin reads from the child (azl/dlp_title_block.hpp) for the announcement: the child's id and the two sizes matter here.
inline std::unique_ptr<azl::dlp_real::TitleBlock> ChildTitle(azl::u32 child_low, azl::u32 transfer) {
    std::unique_ptr<azl::dlp_real::TitleBlock> t(new azl::dlp_real::TitleBlock());
    t->child_tid_low = child_low;
    t->transfer_size = transfer;
    t->required_size = transfer + 0x2020u;
    t->title_short[1] = 'C';
    return t;
}

/// The source the plugin publishes for the running game (azl/dlp_child_feed.hpp): its id, where the CIA starts, the transfer, the child.
inline azl::dlp_real::ChildFeed::Source ChildSource(azl::u64 game_tid, azl::u64 cia_at, azl::u32 transfer, azl::u32 child_low) {
    azl::dlp_real::ChildFeed::Source s;
    std::memset(&s, 0, sizeof(s));
    s.game_tid = game_tid;
    s.cia_at = cia_at;
    s.transfer = transfer;
    s.child_tid_low = child_low;
    s.media = 1;
    return s;
}
