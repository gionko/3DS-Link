// sched_s1_test (2026-12-06): S1 of the Old 3DS plan, on the real common/sched.c and common/proto.c: the READY class byte and the precedence of a slow console.
//   - the class byte: a New console's READY is the same bytes as before, an Old one's carries one byte more; an old reader ignores it, a new reader of an old frame
//     gets class 0; cut frames give 0 (never a read outside the buffer)
//   - when the precedence turns on (only a READY that declares TS_CLASS_SLOW, only with an acknowledgement that says the console installs) and when it turns off
//   - the counters of precedence count the blocks that left, not the attempts (sched_unsend takes them back)
//   - sched_test.c --trace: a scripted run with NO slow console, as a checksum line; built also against the ORIGINAL scheduler (-DORIG_SCHED, ../TitleShare/common)
//     the two lines must be the same: with no slow console S1 changes nothing
// Ported from the study of 2026-12-01 (analysis/titledelivery-old3ds-2026-11-30/agenti/relatore-precedenza/spegnimento_test.c), now on the files of the app.
#include <stdio.h>
#include <string.h>

#include "sched.h"
#include "proto.h"

static ts_manifest M;
static int fails, checks;

static uint64_t fnv(uint64_t h, uint64_t v) {
    h ^= v;
    h *= 1099511628211ULL;
    return h;
}

// A scripted run with two New consoles (no class byte): the picks, in order, as a checksum. Same source for the original scheduler and the patched one.
static void trace(void) {
    ts_sched* S = NULL;
    uint64_t h = 1469598103934665603ULL;
    uint64_t rng = 0x9E3779B97F4A7C15ULL;
#define RND() (rng ^= rng << 13, rng ^= rng >> 7, rng ^= rng << 17, rng)
    for(int round = 0; round < 24; round++) {
        S = sched_create(&M);
        uint8_t bits[TS_BITMAP_BYTES];
        uint32_t now = 1000;
        uint32_t rem[2] = {400000, 400000};
        uint32_t first[2] = {100, 100}, inst[2] = {0, 0};
        for(int c = 0; c < 2; c++) {
            memset(bits, 0, sizeof(bits));
            ts_set_bit(bits, c, 1);
            if(round & 1) ts_set_bit(bits, 1 - c, 1);
            sched_ready(S, (uint16_t) (10 + c), 0, bits, 1000, now, NULL);
            sched_set_window(S, (uint16_t) (10 + c), 8960);
        }

        for(int k = 0; k < 30000; k++) {
            now++;
            if(now % 120 == 0) {
                for(int c = 0; c < 2; c++) {
                    ts_ack2 a;
                    memset(&a, 0, sizeof(a));
                    a.focus = TS_NO_TITLE;
                    a.nSum = 1;
                    a.sum[0].title = (uint8_t) c;
                    a.sum[0].flags = TS_SF_ACCEPT | TS_SF_INSTALLING;
                    a.sum[0].remain = rem[c];
                    a.sum[0].first = first[c];
                    a.sum[0].inst = inst[c];
                    a.freeMiB = 1000;
                    sched_ack(S, (uint16_t) (10 + c), now, &a);
                }
            }

            uint32_t g;
            if(sched_next(S, now, &g)) {
                h = fnv(h, g);
                if(RND() % 7 == 0) {
                    sched_unsend(S, g);
                } else {
                    int c = g >= M.t[1].firstBlock ? 1 : 0;
                    if(rem[c] > 0 && RND() % 3 != 0) { rem[c]--; first[c]++; }
                    if(RND() % 2) inst[c] = first[c] > 64 ? first[c] - 64 : 0;
                }
            } else {
                h = fnv(h, 0xFFFFFFFFu);
            }
        }

        h = fnv(h, S->st.picks); h = fnv(h, S->st.turnPicks); h = fnv(h, S->st.urgentPicks); h = fnv(h, S->st.idle); h = fnv(h, S->st.switches);
        sched_destroy(S);
    }

    printf("trace %016llx\n", (unsigned long long) h);
}

#ifndef ORIG_SCHED
#include <stdlib.h>
#define CHECK(c, ...) do { checks++; if(!(c)) { fails++; printf("  FALLITO: "); printf(__VA_ARGS__); printf("\n"); } } while(0)

#define OLD 0x0001
#define NEW 0x0002

typedef struct {
    uint16_t token;
    int title;                // titolo che vuole
    uint32_t first, inst;     // il suo avanzamento
    int flags;                // TS_SF_*
    uint32_t remain;
} fake;

static void ready(ts_sched* S, const fake* f, uint32_t now, int cls) { // cls < 0: nessun byte di classe
    uint8_t frame[64], bits[TS_BITMAP_BYTES];
    memset(bits, 0, sizeof(bits));
    ts_set_bit(bits, f->title, 1);
    size_t n = ts_pack_ready(frame, sizeof(frame), 35, M.session, f->token, M.count, bits, 1000, 0);
    if(cls >= 0) {
        frame[n++] = (uint8_t) cls; // any byte after the free space, as the receiver sends it
    }

    int rc = sched_ready(S, f->token, 0, bits, 1000, now, NULL);
    if(rc >= 0) {
        sched_set_window(S, f->token, 8960);
        sched_set_class(S, f->token, ts_unpack_ready_class(frame, n)); // the line that sender.c runs after sched_set_window
    }
}

static void ack(ts_sched* S, const fake* f, uint32_t now) {
    static ts_ack2 a;
    memset(&a, 0, sizeof(a));
    a.focus = TS_NO_TITLE;
    a.nSum = 1;
    a.sum[0].title = (uint8_t) f->title;
    a.sum[0].flags = (uint8_t) f->flags;
    a.sum[0].remain = f->remain;
    a.sum[0].first = f->first;
    a.sum[0].inst = f->inst;
    a.freeMiB = 1000;
    sched_ack(S, f->token, now, &a);
}

// Fa girare lo schedulatore per ms millisecondi (un blocco al millisecondo) con riscontri ogni 120 ms da chi e' in `live`. Ritorna le scelte di precedenza fatte.
static uint32_t run(ts_sched* S, uint32_t* now, int ms, fake** live, int nLive, uint32_t* picksOld, uint32_t* picksTot) {
    uint32_t before = S->st.slowPicks;
    for(int k = 0; k < ms; k++) {
        (*now)++;
        if(*now % 120 == 0) {
            for(int i = 0; i < nLive; i++) {
                ack(S, live[i], *now);
            }
        }

        if(*now % 1000 == 0) {
            uint16_t gone[TS_S_MAX];
            sched_expire(S, *now, gone, TS_S_MAX);
        }

        uint32_t g;
        if(sched_next(S, *now, &g)) {
            if(picksTot) {
                (*picksTot)++;
            }

            if(picksOld && g < M.t[1].firstBlock) {
                (*picksOld)++;
            }
        }
    }

    return S->st.slowPicks - before;
}

static void setup(ts_sched** S, fake* o, fake* n, uint32_t* now, int clsOld) {
    *S = sched_create(&M);
    *o = (fake) {OLD, 0, 100, 0, TS_SF_ACCEPT | TS_SF_INSTALLING, 400000};
    *n = (fake) {NEW, 1, 100, 0, TS_SF_ACCEPT | TS_SF_INSTALLING, 400000};
    *now = 1000;
    ready(*S, o, *now, clsOld);
    ready(*S, n, *now, -1);
    ack(*S, o, *now + 1);
    ack(*S, n, *now + 1);
}


// the class byte on the wire --------------------------------------------------------------------------------------------------------------------------------------------
static uint32_t rs = 99;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }

static void class_byte(void) {
    long before = checks;
    for(int it = 0; it < 100000; it++) {
        int count = 1 + (int) (rnd() % TS_MAX_TITLES);
        uint8_t bits[TS_BITMAP_BYTES];
        for(int i = 0; i < TS_BITMAP_BYTES; i++) bits[i] = (uint8_t) rnd();
        if(count & 7) bits[(count - 1) / 8] &= (uint8_t) ((1u << (count & 7)) - 1);
        uint8_t flags = (uint8_t) rnd();
        uint32_t ses = rnd(), mib = rnd() % 7 == 0 ? 0xFFFFFFFFu : rnd() % 100000;
        uint16_t tok = (uint16_t) (1 + rnd() % 65535);
        uint8_t a[64], b[64], q[64];
        memset(a, 0xAA, sizeof(a));
        memset(b, 0xAA, sizeof(b));
        size_t nq = ts_pack_bitmap(q, sizeof(q), TS_T_READY, flags, ses, tok, count, bits); // what an old receiver without the free space sends
        size_t na = ts_pack_ready(a, sizeof(a), flags, ses, tok, count, bits, mib, 0);       // New: as before
        size_t nb = ts_pack_ready(b, sizeof(b), flags, ses, tok, count, bits, mib, TS_CLASS_SLOW);
        CHECK(nq > 0 && na == nq + 4 && nb == na + 1, "lengths %zu %zu %zu", nq, na, nb);
        CHECK(memcmp(a, b, na) == 0 && b[na] == TS_CLASS_SLOW, "an Old READY is a New one plus the class byte");
        CHECK(memcmp(a, q, nq) == 0, "the New READY starts with the bitmap frame");
        // an old sender reads a new receiver
        uint8_t ty, fl;
        uint32_t s2;
        uint16_t t2;
        int c1 = -1;
        uint8_t g1[TS_BITMAP_BYTES];
        CHECK(ts_parse_hdr(b, nb, &ty, &fl, &s2, &t2) && ty == TS_T_READY && fl == flags && s2 == ses && t2 == tok, "header read by the old sender");
        CHECK(ts_unpack_bitmap(b, nb, &c1, g1) && c1 == count && memcmp(g1, bits, (size_t) (count + 7) / 8) == 0, "bitmap read by the old sender");
        CHECK(ts_unpack_free_mib(b, nb) == mib, "free space read by the old sender");
        // a new sender reads an old receiver and the cuts
        CHECK(ts_unpack_ready_class(a, na) == 0 && ts_unpack_ready_class(q, nq) == 0, "no class byte: class 0");
        CHECK(ts_unpack_ready_class(b, nb) == TS_CLASS_SLOW, "the Old class is read");
        for(size_t cut = 0; cut < nb; cut++) {
            uint8_t* e = malloc(cut ? cut : 1);
            memcpy(e, b, cut);
            CHECK(ts_unpack_ready_class(e, cut) == 0, "cut frame: class 0");
            free(e);
        }

        CHECK(ts_pack_ready(a, na, flags, ses, tok, count, bits, mib, 0) == na, "exact room, New");
        CHECK(ts_pack_ready(a, nb - 1, flags, ses, tok, count, bits, mib, TS_CLASS_SLOW) == 0, "one byte short for an Old: nothing is written");
        CHECK(ts_pack_ready(a, nb, flags, ses, tok, count, bits, mib, TS_CLASS_SLOW) == nb, "exact room, Old");
    }

    printf("class byte: %ld checks\n", checks - before);
}

// the counters of precedence ---------------------------------------------------------------------------------------------------------------------------------------------
static void unsend_counters(void) {
    ts_sched* S;
    fake o, n;
    uint32_t now;
    fake* both[2] = {&o, &n};
    setup(&S, &o, &n, &now, 1);
    run(S, &now, 2000, both, 2, NULL, NULL);
    CHECK(S->st.slowPicks > 0, "precedence is on");
    int slot = sched_find(S, OLD);
    // take back, one by one, the picks of precedence: the counters go down with them, never below zero
    uint32_t sent = 0, undone = 0;
    for(int k = 0; k < 4000; k++) {
        now++;
        uint32_t g, before = S->st.slowPicks, beforeCl = S->cl[slot].slowPicks;
        if(sched_next(S, now, &g)) {
            int wasSlowPick = S->st.slowPicks == before + 1;
            if(k % 2 == 0) {
                sched_unsend(S, g);
                if(wasSlowPick) {
                    CHECK(S->st.slowPicks == before && S->cl[slot].slowPicks == beforeCl, "taken back: the counters are as before (%u %u / %u %u)", S->st.slowPicks, before, S->cl[slot].slowPicks, beforeCl);
                    undone++;
                }
            } else if(wasSlowPick) {
                sent++;
            }
        }

        if(now % 120 == 0) { ack(S, &o, now); ack(S, &n, now); }
    }

    CHECK(sent > 0 && undone > 0, "both kinds happened (%u sent, %u taken back)", sent, undone);
    printf("counters: %u precedence picks sent, %u taken back, counters %u\n", sent, undone, S->st.slowPicks);
    sched_destroy(S);
}
#endif
int main(int argc, char** argv) {
    memset(&M, 0, sizeof(M));
    M.session = 7;
    M.count = 2;
    M.t[0].tid = 0x0004000000300000ull;
    M.t[1].tid = 0x0004000000300100ull;
    M.t[0].size = M.t[1].size = (uint64_t) 400000 * TS_BLOCK;
    ts_manifest_finalize(&M);
    if(argc > 1 && strcmp(argv[1], "--trace") == 0) {
        trace();
        return 0;
    }

#ifdef ORIG_SCHED
    printf("built against the original scheduler: only --trace\n");
    return 2;
#else
    class_byte();
    unsend_counters();

    ts_sched* S;
    fake o, n;
    uint32_t now, p, po, pt;
    fake* both[2] = {&o, &n};
    fake* onlyNew[1] = {&n};

    // 1) chi accende
    int classi[] = {-1, 0, 1, 2, 3, 0xFE, 0xFF};
    for(unsigned i = 0; i < sizeof(classi) / sizeof(classi[0]); i++) {
        setup(&S, &o, &n, &now, classi[i]);
        p = run(S, &now, 3000, both, 2, NULL, NULL);
        int attesa = classi[i] >= 0 && (classi[i] & 1);
        printf("byte di classe %4d: scelte di precedenza in 3 s: %u\n", classi[i], p);
        CHECK(attesa ? p > 0 : p == 0, "classe %d: precedenze %u", classi[i], p);
        sched_destroy(S);
    }

    // 2) quando si spegne (partendo da accesa)
    struct { const char* nome; int caso; } casi[] = {
        {"la Old finisce tutti i titoli (DONE nel riscontro)", 0}, {"la Old ha scaricato tutto e installa soltanto (remain 0)", 1},
        {"la Old non puo' piu' accettare (senza ACCEPT: es. SD piena)", 2}, {"la Old segnala errore sul titolo", 3}, {"la Old esce (BYE)", 4},
        {"la Old tace: dopo 1000 ms niente precedenza; dopo 30 s espulsa", 5}, {"la Old ha il tampone pieno (lead >= finestra/2)", 6},
        {"la Old non sta installando nessun titolo", 7}, {"il READY successivo arriva senza byte di classe", 8}};
    for(unsigned i = 0; i < sizeof(casi) / sizeof(casi[0]); i++) {
        setup(&S, &o, &n, &now, 1);
        uint32_t acc = run(S, &now, 2000, both, 2, NULL, NULL);
        CHECK(acc > 0, "%s: non era accesa", casi[i].nome);
        int c = casi[i].caso;
        fake** live = both;
        int nl = 2;
        if(c == 0) { o.flags = TS_SF_DONE; o.remain = 0; }
        if(c == 1) { o.remain = 0; }
        if(c == 2) { o.flags = TS_SF_INSTALLING; }
        if(c == 3) { o.flags = TS_SF_ERROR; o.remain = 0; }
        if(c == 4) { sched_bye(S, OLD, now); live = onlyNew; nl = 1; }
        if(c == 5) { live = onlyNew; nl = 1; }
        if(c == 6) { o.first = 4480 + 100; o.inst = 100; }
        if(c == 7) { o.flags = TS_SF_ACCEPT; }
        if(c == 8) { ready(S, &o, now, -1); }
        if(c != 4 && c != 5 && c != 8) {
            ack(S, &o, now); // il riscontro che porta la novita'
        }

        uint32_t subito = 0;
        if(c == 5) {
            subito = run(S, &now, 1000, live, nl, NULL, NULL); // il primo secondo di silenzio: ancora "fresca"
        }

        po = pt = 0;
        p = run(S, &now, 3000, live, nl, &po, &pt);
        printf("%-68s precedenze nei 3 s dopo: %u%s (blocchi scelti %u, del titolo della Old %u)\n", casi[i].nome, p, c == 5 ? " (nel primo secondo di silenzio ancora accesa)" : "", pt, po);
        CHECK(p == 0, "%s: precedenze ancora %u", casi[i].nome, p);
        if(c == 5) {
            CHECK(subito > 0, "nel primo secondo di silenzio");
            p = run(S, &now, 31000, live, nl, NULL, NULL);
            CHECK(sched_find(S, OLD) < 0 && p == 0, "Old silenziosa: non espulsa o ancora precedenze");
            printf("    dopo 31 s: la Old e' %s\n", sched_find(S, OLD) < 0 ? "fuori dalla stanza" : "ANCORA in stanza");
            // rientro: lo slot riparte senza classe finche' non arriva un READY che la porta
            ready(S, &o, now, -1);
            ack(S, &o, now);
            CHECK(S->cl[sched_find(S, OLD)].slow == 0, "rientro senza byte: classe rimasta");
        }

        sched_destroy(S);
    }

    // 3) prima del primo riscontro non c'e' precedenza (non si sa cosa installa)
    S = sched_create(&M);
    o = (fake) {OLD, 0, 100, 0, TS_SF_ACCEPT | TS_SF_INSTALLING, 400000};
    now = 1000;
    ready(S, &o, now, 1);
    p = 0;
    for(int k = 0; k < 900; k++) {
        uint32_t g;
        now++;
        sched_next(S, now, &g);
    }

    CHECK(S->st.slowPicks == 0, "precedenza prima del primo riscontro: %u", S->st.slowPicks);
    printf("prima del primo riscontro: precedenze %u\n", S->st.slowPicks);
    sched_destroy(S);

    // 4) un ricevente che mente: una New (o un programma qualsiasi) si dichiara lenta e dice sempre di avere il tampone vuoto. Quanto resta all'altro?
    setup(&S, &o, &n, &now, 1);
    po = pt = 0;
    o.first = 100;
    o.inst = 100;
    run(S, &now, 10000, both, 2, &po, &pt);
    printf("ricevente che si dichiara lento con tampone sempre vuoto: ha il %.1f%% dei blocchi scelti (all'altro il %.1f%%)\n", 100.0 * po / pt, 100.0 * (pt - po) / pt);
    CHECK((pt - po) * 16 >= pt - 32, "all'altro meno di 1 su 16: %u su %u", pt - po, pt);
    sched_destroy(S);

    printf("RESULT: %s (%d checks, %d failed)\n", fails ? "FAILED" : "ok", checks, fails);
    return fails != 0;
#endif
}
