// store_r2_test (2026-12-06): R2 of the Old 3DS plan, on the real common/store.c of the title delivery module (the in-memory file stands for the SD).
//
// R2: on an Old 3DS (store_set_slow_sd(s, 1), set only when APT_CheckNew3DS SUCCEEDED and said "not New") a block of ANOTHER title is not queued for parking while a
// title is active and its installer is not dry (AM works on the one SD): it is dropped (ST_OFFER_DROP, counted in dropBusy) and stays "missing", so the sender sends it
// again when it is needed. Everything else is as before: with slow_sd 0 (the New consoles, and an Old not yet recognised) the module must behave EXACTLY as the original.
//
//   store_r2_test            the cases (needs the patched store.c: store_set_slow_sd)
//   store_r2_test --trace    the answers of a long pseudo-random sequence with slow_sd NEVER set, as a checksum line; built also against the ORIGINAL store.c
//                            (-DORIG_STORE, ../TitleShare/common/store.c) the two lines must be the same: slow_sd 0 changes nothing
//   -DRED                    the cases run with slow_sd forced to 0 (what the code did before R2): the R2 cases must FAIL (the test is sensitive)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "store.h"

static int fails;
#define CHECK(c, ...) do { if(!(c)) { printf("FAILED (line %d): ", __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while(0)

static uint32_t gNow;
static uint32_t m_now(void* c) { (void) c; return gNow; }

typedef struct { uint8_t* data[TS_MAX_TITLES]; uint64_t size[TS_MAX_TITLES]; } memio_t;
static int m_open(void* c, int t) { (void) c; (void) t; return 0; }
static int m_append(void* c, int t, const uint8_t* d, size_t len, uint64_t* off) {
    memio_t* m = c;
    m->data[t] = realloc(m->data[t], m->size[t] + len);
    memcpy(m->data[t] + m->size[t], d, len);
    *off = m->size[t];
    m->size[t] += len;
    return 0;
}
static int m_read(void* c, int t, uint64_t off, uint8_t* out, size_t len) {
    memio_t* m = c;
    if(off + len > m->size[t]) return -1;
    memcpy(out, m->data[t] + off, len);
    return 0;
}
static void m_remove(void* c, int t) { memio_t* m = c; free(m->data[t]); m->data[t] = NULL; m->size[t] = 0; }
static void memio_free(memio_t* m) { for(int i = 0; i < TS_MAX_TITLES; i++) { free(m->data[i]); m->data[i] = NULL; } }

static ts_manifest M;
static void manifest(const uint32_t* blocks, int n) {
    memset(&M, 0, sizeof(M));
    M.count = n;
    M.session = 9;
    for(int i = 0; i < n; i++) {
        M.t[i].tid = 0x0004000000200000ULL + (uint64_t) i;
        M.t[i].size = (uint64_t) blocks[i] * TS_BLOCK; // all blocks full
    }

    ts_manifest_finalize(&M);
}

static int offer(ts_store* s, uint32_t g) {
    uint8_t p[TS_BLOCK];
    for(size_t k = 0; k < TS_BLOCK; k++) p[k] = (uint8_t) (g * 31u + k);
    return store_offer(s, g, p, TS_BLOCK);
}

static void slow(ts_store* s, int on) {
#if defined(ORIG_STORE)
    (void) s; (void) on;
#elif defined(RED)
    store_set_slow_sd(s, 0); (void) on; // the code before R2: the flag does nothing
#else
    store_set_slow_sd(s, on);
#endif
}

static uint64_t dropBusy(ts_store* s) {
#if defined(ORIG_STORE)
    (void) s;
    return 0;
#else
    ts_store_stats st;
    store_stats(s, &st);
    return st.dropBusy;
#endif
}

#define NEW_STORE(blocksArr, n, win, slots) \
    memio_t mio; memset(&mio, 0, sizeof(mio)); \
    ts_fileio io = {&mio, m_open, m_append, m_read, m_remove, m_now}; \
    manifest(blocksArr, n); \
    uint8_t want[TS_BITMAP_BYTES] = {0}; for(int i_ = 0; i_ < (n); i_++) want[i_ / 8] |= (uint8_t) (1u << (i_ % 8)); \
    ts_win w; win_init(&w, win); \
    ts_store* s = store_create(&M, want, &io, &w, slots); \
    store_update_space(s, 1ULL << 40)

#define END_STORE() do { store_destroy(s); win_free(&w); memio_free(&mio); } while(0)

// the cases ---------------------------------------------------------------------------------------------------------------------------------------------------------

#ifndef ORIG_STORE
static void case_other_title_while_am_works(void) {
    uint32_t b[] = {400, 400, 400};
    NEW_STORE(b, 3, 64, 256);
    slow(s, 1);
    store_activate(s, 0); // title 0 is being installed, the installer is not dry
    uint32_t g1 = M.t[1].firstBlock + 5;
    CHECK(offer(s, g1) == ST_OFFER_DROP, "slow SD, AM works: a block of another title is dropped");
    CHECK(dropBusy(s) == 1, "dropBusy counts it (%llu)", (unsigned long long) dropBusy(s));
    CHECK(store_park_queued(s) == 0, "nothing queued for parking");
    ts_range r[8];
    int n = store_missing(s, 1, r, 8);
    CHECK(n >= 1 && r[0].start == 0, "the dropped block is still missing for the sender (%d ranges)", n);
    ts_sum sm[8];
    int k = store_summary(s, sm, 8);
    int acc = 0;
    for(int i = 0; i < k; i++) if(sm[i].title == 1 && (sm[i].flags & ST_F_ACCEPT)) acc = 1;
    CHECK(acc, "the other title still says ACCEPT in the summary (the flag does not change: a sender that is not S1 keeps working as before)");
    // the same block again, still dropped, counted again
    CHECK(offer(s, g1) == ST_OFFER_DROP && dropBusy(s) == 2, "again dropped and counted");
    // a block of the ACTIVE title goes to the window as always
    CHECK(offer(s, M.t[0].firstBlock + 3) == ST_OFFER_WIN, "the active title's block goes to the window");
    END_STORE();
}

static void case_dry_installer_parks(void) {
    uint32_t b[] = {400, 400};
    NEW_STORE(b, 2, 64, 256);
    slow(s, 1);
    store_activate(s, 0);
    store_set_starved(s, 1); // the installer waits for a block: AM is not writing, the SD is free
    CHECK(offer(s, M.t[1].firstBlock + 5) == ST_OFFER_PARK, "dry installer: the block of another title is parked as before");
    CHECK(dropBusy(s) == 0, "nothing counted as busy");
    store_set_starved(s, 0);
    CHECK(offer(s, M.t[1].firstBlock + 6) == ST_OFFER_DROP, "installer busy again: dropped");
    END_STORE();
}

static void case_no_active_parks(void) {
    uint32_t b[] = {400, 400};
    NEW_STORE(b, 2, 64, 256);
    slow(s, 1);
    // no title active yet (the receiver has not picked one): nothing is writing on the SD, everything is parked
    CHECK(offer(s, 3) == ST_OFFER_PARK, "no active title: parked");
    CHECK(offer(s, M.t[1].firstBlock + 3) == ST_OFFER_PARK, "no active title: parked (other title)");
    CHECK(dropBusy(s) == 0, "nothing counted as busy");
    store_activate(s, 0);
    store_finish(s, 0, 1); // title 0 installed: nothing active
    CHECK(offer(s, M.t[1].firstBlock + 9) == ST_OFFER_PARK, "after the title is finished and none active: parked");
    END_STORE();
}

static void case_switch_off(void) {
    uint32_t b[] = {400, 400};
    NEW_STORE(b, 2, 64, 256);
    slow(s, 1);
    store_activate(s, 0);
    CHECK(offer(s, M.t[1].firstBlock + 1) == ST_OFFER_DROP, "on: dropped");
    slow(s, 0);
    CHECK(offer(s, M.t[1].firstBlock + 2) == ST_OFFER_PARK, "off: parked (a New console never drops)");
    END_STORE();
}

static void case_beyond_window_as_before(void) {
    uint32_t b[] = {400, 400};
    NEW_STORE(b, 2, 64, 256);
    slow(s, 1);
    store_activate(s, 0);
    // a block of the active title far beyond the window: dropped by the old rule (dropWin), not by R2
    CHECK(offer(s, 300) == ST_OFFER_DROP, "beyond the window: dropped");
    ts_store_stats st;
    store_stats(s, &st);
    CHECK(st.dropWin == 1 && st.dropBusy == 0, "counted as beyond the window (%llu), not as busy (%llu)", (unsigned long long) st.dropWin, (unsigned long long) st.dropBusy);
    END_STORE();
}

static void case_queue_full_never_written_over_am(void) {
    // R2 in the situation of the W6 test: AM installs title 0, title 1 and 2 keep coming. With slow_sd the queue never fills, so the parker (whose valve would write over AM
    // at 75%) never has anything to write; without it the queue fills and dropFull grows.
    uint32_t b[] = {2000, 2000, 2000};
    for(int mode = 0; mode < 2; mode++) {
        NEW_STORE(b, 3, 64, 64);
        slow(s, mode);
        store_activate(s, 0);
        int parked = 0;
        for(uint32_t i = 0; i < 1000; i++) {
            if(offer(s, M.t[1].firstBlock + i) == ST_OFFER_PARK) parked++;
            if(offer(s, M.t[2].firstBlock + i) == ST_OFFER_PARK) parked++;
        }

        ts_store_stats st;
        store_stats(s, &st);
        if(mode == 1) {
            CHECK(parked == 0 && store_park_queued(s) == 0, "slow: nothing parked while AM works (%d)", parked);
            CHECK(st.dropBusy == 2000 && st.dropFull == 0, "slow: all 2000 counted as busy (%llu), none as 'queue full' (%llu)", (unsigned long long) st.dropBusy, (unsigned long long) st.dropFull);
        } else {
#ifndef RED
            CHECK(parked == 64 && st.dropFull == 1936, "not slow: the queue fills (%d parked, %llu dropped full)", parked, (unsigned long long) st.dropFull);
#endif
        }

        END_STORE();
    }
}
#endif

// a long pseudo-random sequence with slow_sd never set: only the answers matter, printed as a checksum ---------------------------------------------------------------------
static uint64_t fnv(uint64_t h, uint64_t v) {
    h ^= v;
    h *= 1099511628211ULL;
    return h;
}

static void trace(void) {
    uint64_t h = 1469598103934665603ULL;
    uint64_t rng = 88172645463325252ULL;
#define RND() (rng ^= rng << 13, rng ^= rng >> 7, rng ^= rng << 17, rng)
    for(int round = 0; round < 40; round++) {
        uint32_t b[] = {300, 500, 200};
        NEW_STORE(b, 3, 64, 96);
        store_activate(s, (int) (RND() % 3));
        for(int step = 0; step < 6000; step++) {
            uint64_t r = RND();
            switch(r % 11) {
            case 0: store_set_starved(s, (int) ((r >> 8) & 1)); break;
            case 1: gNow += (uint32_t) ((r >> 8) % 400); { int t; for(int k = 0; k < 20 && store_park_step(s, &t) > 0; k++) {} } break;
            case 2: { uint8_t out[16 * TS_BLOCK]; size_t by; int src; int n = store_next_run(s, out, 16, &by, &src); h = fnv(h, (uint64_t) (n + 100)); } break;
            case 3: if(store_active(s) >= 0 && store_active_complete(s)) { store_finish(s, store_active(s), 1); } break;
            case 4: if(store_active(s) < 0) { int p = store_pick_active(s, -1); if(p >= 0) store_activate(s, p); } break;
            default: {
                uint32_t g = (uint32_t) ((r >> 8) % (M.t[2].firstBlock + M.t[2].blocks));
                int v = offer(s, g);
                h = fnv(h, (uint64_t) (v + 10));
            } break;
            }
        }

        ts_store_stats st;
        store_stats(s, &st);
        h = fnv(h, st.offered); h = fnv(h, st.win); h = fnv(h, st.parked); h = fnv(h, st.dup); h = fnv(h, st.dropFull); h = fnv(h, st.dropNoAccept); h = fnv(h, st.dropWin);
        h = fnv(h, store_park_queued(s));
        END_STORE();
    }

    printf("trace %016llx\n", (unsigned long long) h);
}

int main(int argc, char** argv) {
    if(argc > 1 && strcmp(argv[1], "--trace") == 0) {
        trace();
        return 0;
    }

#ifdef ORIG_STORE
    printf("built against the original store.c: only --trace\n");
    return 2;
#else
    case_other_title_while_am_works();
    case_dry_installer_parks();
    case_no_active_parks();
    case_switch_off();
    case_beyond_window_as_before();
    case_queue_full_never_written_over_am();
    printf("%s\n", fails ? "RESULT: FAILED" : "RESULT: ok");
    return fails ? 1 : 0;
#endif
}
