// delivery_log_test (2026-12-08, F2 of the merge for 1.1.5, the user's decision: diagnostics only): the log of a sending, as the bridge between the
// screens of Titles Delivery and the module writes it (ConfigApp/titleshare_host/delivery.c, the very file). The page checks the chosen titles
// (dl_send_check) before the module's sender_run opens the room's log; the bridge writes in that log at the first tick of the room: what certs.db says,
// once per room, and the last refusal of a check that found the log closed ("send check: <tid> refused: <the module's reason>"), once. Nothing else
// changes: the ticks, the answers and the texts of the screens are the ones of before.
// On a PC: libctru is Tests/delivery_stub/3ds.h. The module's log is a stand-in that, as titleshare/source/log.c, drops every line written while it is
// closed and opens nothing with the Debug log off. sender_run is a stand-in that, as titleshare/source/sender.c, calls the tick once with the log closed
// when the room cannot be made, and otherwise opens the room's log after the room is made, writes its lines, calls the tick, closes the log.
// certsdb.c is the real one; its reading of the console's certs.db is replaced (--wrap=certsdb_retail_chain) by what the Old 3DS of the tests read on
// 2026-12-07 (3DSLink-dlp-guests.log of analysis/certs-old-2026-12-06/prova/c2/old), so the line expected here is the line the console writes; any
// other container goes through the real reader.
//   delivery_log_test      (no arguments: prints and exits 0 when every check holds)
// Built and run by Tests/run.sh.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <3ds.h>

#include "amsink.h"
#include "catalog.h"
#include "certsdb.h"
#include "ciastream.h"
#include "ctx.h"
#include "delivery.h"
#include "log.h"
#include "power.h"
#include "radio.h"
#include "receiver.h"
#include "sender.h"

static int gFail;
#define CHECK(c, ...)                                   \
    do {                                                \
        if(!(c)) {                                      \
            gFail++;                                    \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                        \
            printf("\n");                               \
        }                                               \
    } while(0)

// ---------------------------------------------------------------- the module's log, as titleshare/source/log.c behaves

#define MAX_LINES 512
#define MAX_SESSIONS 64
static int gDebug = 1; // the app's Debug log switch (the one switch of every log: hostcfg's hc_log_enabled)
static int gOpen;
static int gSession; // the sessions opened so far: the first is 1
static char gRole[MAX_SESSIONS][32];
static char gLine[MAX_LINES][700];
static int gLineSession[MAX_LINES];
static int gLines;
static int gDropped; // lines written while the log was closed: they reach no file

void ts_log_open(const char* role) {
    if(gOpen) {
        ts_log_close();
    }
    if(!gDebug) {
        return; // (log.c: with the switch off no file is made and the log stays closed)
    }
    gOpen = 1;
    gSession++;
    snprintf(gRole[gSession % MAX_SESSIONS], sizeof(gRole[0]), "%s", role);
}

int ts_log_active(void) {
    return gOpen;
}

void ts_log(const char* fmt, ...) {
    if(!gOpen || gLines >= MAX_LINES) {
        gDropped++;
        return;
    }
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(gLine[gLines], sizeof(gLine[0]), fmt, ap);
    va_end(ap);
    gLineSession[gLines++] = gSession;
}

void ts_log_close(void) {
    gOpen = 0;
}

static int count_line(int session, const char* text) {
    int n = 0;
    for(int i = 0; i < gLines; i++) {
        n += gLineSession[i] == session && strcmp(gLine[i], text) == 0;
    }
    return n;
}

static int count_prefix(int session, const char* prefix) {
    int n = 0;
    for(int i = 0; i < gLines; i++) {
        n += gLineSession[i] == session && strncmp(gLine[i], prefix, strlen(prefix)) == 0;
    }
    return n;
}

// where the first line of `session` that starts with `prefix` is among all the lines, -1 when there is none
static int first_line(int session, const char* prefix) {
    for(int i = 0; i < gLines; i++) {
        if(gLineSession[i] == session && strncmp(gLine[i], prefix, strlen(prefix)) == 0) {
            return i;
        }
    }
    return -1;
}

// ---------------------------------------------------------------- certs.db: the Old 3DS of the tests, or the real reader

// "certs.db: chain ok | 24576 bytes, DIFF table 1 selector 0, CERT used 0xa00, 3 entries | Root/CA00000003 0x400 found, XS0000000c 0x300 found,
// CP0000000b 0x300 found | chain sha c72e1ca5" (the Old 3DS, 2026-12-07 01:44). Its bytes are not part of the test: this buffer stands for them.
static uint8_t gOldDb[16] = "the Old's certs";
static const char* const kOldLine = "certs.db: chain ok | 24576 bytes, DIFF table 1 selector 0, CERT used 0xa00, 3 entries | Root/CA00000003 0x400 found, "
                                    "XS0000000c 0x300 found, CP0000000b 0x300 found | chain sha c72e1ca5";
static int gReads; // readings of certs.db (each one costs a parse of the container and a SHA-256 on the console)

certsdb_err __real_certsdb_retail_chain(const uint8_t* db, size_t size, const char* cp_name, uint8_t out[CERTSDB_CHAIN_SIZE], certsdb_info* info);
certsdb_err __wrap_certsdb_retail_chain(const uint8_t* db, size_t size, const char* cp_name, uint8_t out[CERTSDB_CHAIN_SIZE], certsdb_info* info);
certsdb_err __wrap_certsdb_retail_chain(const uint8_t* db, size_t size, const char* cp_name, uint8_t out[CERTSDB_CHAIN_SIZE], certsdb_info* info) {
    gReads++;
    if(db != gOldDb) {
        return __real_certsdb_retail_chain(db, size, cp_name, out, info);
    }
    memset(out, 0, CERTSDB_CHAIN_SIZE);
    if(info != NULL) {
        static const uint8_t sha[4] = {0xc7, 0x2e, 0x1c, 0xa5}; // (the line says the first four bytes of the chain's SHA-256)
        memset(info, 0, sizeof(*info));
        info->file_size = 24576;
        info->active_table = 1;
        info->selector = 0;
        info->used_size = 0xa00;
        info->entries = 3;
        info->len_ca = 0x400;
        info->len_xs = 0x300;
        info->len_cp = 0x300;
        memcpy(info->chain_sha, sha, sizeof(sha));
    }
    return CERTSDB_OK;
}

// ---------------------------------------------------------------- the module's sender, as titleshare/source/sender.c orders its log and its ticks

static int gRoomFails; // make_room fails: one tick with the log closed (phase 3), no log, -1
static int gRooms;
static int gTicks; // the ticks the room called (the bridge passes each one to the screen)
static int gScreen; // ...and the ones that reached the screen

int sender_run(ts_ctx* c, ts_manifest* m, int (*ui)(void* arg, const ts_sender_stats* st), void* uiArg) {
    (void) c;
    static ts_sender_stats st; // (big: not on the stack)
    memset(&st, 0, sizeof(st));
    gRooms++;
    if(gRoomFails) {
        st.phase = 3;
        snprintf(st.msg, sizeof(st.msg), "rete non creata (0x%08x)", 0xC8A10001u);
        gTicks++;
        ui(uiArg, &st);
        return -1;
    }
    ts_log_open("mittente");
    ts_log("rete creata, %d titoli, %u blocchi", m->count, (unsigned int) m->totalBlocks);
    ts_log("stanza aperta: %d titoli, %u blocchi", m->count, (unsigned int) m->totalBlocks);
    for(int k = 0; k < 3; k++) {
        st.phase = k == 0 ? 0 : 1;
        gTicks++;
        if(ui(uiArg, &st) == TS_UI_CANCEL) {
            break;
        }
        ts_log("after tick %d", k);
    }
    st.phase = 2;
    gTicks++;
    ui(uiArg, &st);
    ts_log("fine invio: risultato 0 (sala chiusa)");
    ts_log_close();
    return 0;
}

static uint64_t gRefuseTid;
static const char* const kRefuseWhy = "certs.db: not the retail chain (CP0000000b)"; // (ciastream.c: what a refused chain says)

int sender_check_title(ts_ctx* c, u64 tid, ts_title* t, char* err, size_t errSize) {
    (void) c;
    err[0] = 0;
    if(tid == gRefuseTid) {
        snprintf(err, errSize, "%s", kRefuseWhy);
        return -2;
    }
    memset(t, 0, sizeof(*t));
    t->tid = tid;
    t->size = 64ull << 20;
    return 0;
}

int sender_make_manifest(const ts_title* t, int n, ts_manifest* m) {
    memset(m, 0, sizeof(*m));
    if(n < 1 || n > TS_MAX_TITLES) {
        return -1;
    }
    memcpy(m->t, t, sizeof(ts_title) * (size_t) n);
    m->count = n;
    m->totalBlocks = (uint32_t) n * 1000u;
    return 0;
}

void sender_set_room_estimate(int pct, double etaSec) {
    (void) pct;
    (void) etaSec;
}

// ---------------------------------------------------------------- what the bridge links and the test does not reach

int receiver_scan(udsNetworkScanInfo** nets, size_t* total) {
    *nets = NULL;
    *total = 0;
    return -1;
}
void receiver_describe(const udsNetworkScanInfo* net, char* host, size_t hostSize, uint8_t* titles, uint64_t* totalBytes, char* firstName, size_t firstNameSize, int* channel, int* nodes,
                       int* maxNodes) {
    (void) net; (void) host; (void) hostSize; (void) titles; (void) totalBytes; (void) firstName; (void) firstNameSize; (void) channel; (void) nodes; (void) maxNodes;
}
int receiver_run(ts_ctx* c, const udsNetworkScanInfo* net, int (*ui)(void* arg, ts_recv_stats* st), void* uiArg) {
    (void) c; (void) net; (void) ui; (void) uiArg;
    return -1;
}
FS_MediaType ts_title_dest(u64 tid) {
    (void) tid;
    return MEDIATYPE_SD;
}
Result radio_open(size_t shared_mem) {
    (void) shared_mem;
    return 0;
}
void radio_close(void) {}
int radio_up(void) { return 1; }
int radio_down(void) { return 0; }
int radio_stopped(void) { return 0; }
int radio_ready(const char* who) {
    (void) who;
    return 1;
}
void radio_failed(const char* who, Result rc) {
    (void) who;
    (void) rc;
}
void radio_worked(void) {}
void ts_power_exit(void) {}
int ts_power_skip_drawing(void) { return 0; }
void ts_power_toggle_screens(void) {}
int ts_power_screens_off(void) { return 0; }
void ts_power_begin_transfer(void) {}
void ts_power_end_transfer(void) {}
uint32_t ts_mem_heap_free(void) { return 0; }
int cia_stream_open(cia_stream* s, uint64_t tid, const char* ctrRoot, const uint32_t rk[44], const uint8_t* certsDb, size_t certsDbSize) {
    (void) s; (void) tid; (void) ctrRoot; (void) rk; (void) certsDb; (void) certsDbSize;
    return -1;
}
int cia_stream_read(cia_stream* s, uint64_t off, uint8_t* buf, size_t len) {
    (void) s; (void) off; (void) buf; (void) len;
    return -1;
}
void cia_stream_close(cia_stream* s) {
    (void) s;
}

// ---------------------------------------------------------------- the console: two titles of the SD card, the scan done

#define TID_REFUSED 0x0004000000169600ull // DRAGON BALL Z: Extreme Butoden
#define TID_SENT 0x00040000000F8200ull    // Mario Party: Island Tour
static const char* const kRefusedLine = "send check: 0004000000169600 refused: certs.db: not the retail chain (CP0000000b)";
static const char* const kRefusedScreen = "the console's certificates cannot be read (certs.db: not the retail chain (CP0000000b))";

static ts_ctx gCtxT;
static ts_item gItems[2];
static ts_catalog gCatT;
static uint8_t gJunkDb[16] = "not a container";

static void console(void) {
    memset(&gCtxT, 0, sizeof(gCtxT));
    gCtxT.haveKeys = true;
    gCtxT.certsDb = gOldDb;
    gCtxT.certsDbSize = sizeof(gOldDb);
    memset(gItems, 0, sizeof(gItems));
    gItems[0].tid = TID_REFUSED;
    snprintf(gItems[0].name, sizeof(gItems[0].name), "DRAGON BALL Z: Extreme Butoden");
    gItems[1].tid = TID_SENT;
    snprintf(gItems[1].name, sizeof(gItems[1].name), "Mario Party: Island Tour");
    memset(&gCatT, 0, sizeof(gCatT));
    gCatT.items = gItems;
    gCatT.nItems = 2;
    dl_attach(&gCtxT, &gCatT);
}

static int screen(void* user, const dl_send_stats* stats) {
    (void) user;
    (void) stats;
    gScreen++;
    return DL_NONE;
}

// The page's start of a room (pages_delivery.cpp StartSending): every chosen title checked, then the manifest, then the room. Returns the room's
// answer; *session is the session the room opened (0: none).
static int room(int* session) {
    int before = gSession, ticks = gTicks, shown = gScreen;
    uint64_t size = 0;
    char why[96];
    CHECK(dl_send_check(1, &size, why, sizeof(why)) == 0 && size == (64ull << 20), "the title to send is checked as before ('%s')", why);
    int items[1] = {1};
    CHECK(dl_send_prepare(items, 1) == 0 && dl_send_title_count() == 1, "the manifest is made as before");
    int rc = dl_send_run(screen, NULL);
    CHECK(gTicks - ticks == gScreen - shown, "every tick of the room reaches the screen (%d ticks, %d shown)", gTicks - ticks, gScreen - shown);
    *session = gSession > before ? gSession : 0;
    CHECK(!gOpen, "the room's log is closed after the room");
    return rc;
}

static void refused(void) {
    uint64_t size = 0;
    char why[96];
    gRefuseTid = TID_REFUSED;
    CHECK(dl_send_check(0, &size, why, sizeof(why)) == -1, "the title whose chain is refused cannot be sent");
    CHECK(strcmp(why, kRefusedScreen) == 0, "the screen's reason is the one of before ('%s')", why);
    gRefuseTid = 0;
}

// ---------------------------------------------------------------- the cases

// A refusal on the page (the log is closed), then a room: the room's log says what certs.db says at its first tick, and the refusal, once each.
static void refusal_then_room(void) {
    console();
    int lines = gLines, sessions = gSession, reads = gReads;
    refused();
    CHECK(gLines == lines && gSession == sessions && !gOpen, "the check opens no log and writes in none");
    CHECK(gReads == reads, "with the log closed certs.db is not read for a line nobody writes (%d readings)", gReads - reads);
    int s = 0;
    CHECK(room(&s) == 0, "the room ends as the module said");
    CHECK(s != 0 && strcmp(gRole[s % MAX_SESSIONS], "mittente") == 0, "the room opened the sender's log");
    CHECK(count_line(s, kOldLine) == 1, "the sender's log says what certs.db says, once (%d)", count_line(s, kOldLine));
    CHECK(count_prefix(s, "PROBLEM: ") == 0, "...with no PROBLEM: the chain of the Old is good");
    CHECK(count_line(s, kRefusedLine) == 1, "the sender's log says the refusal of the check before the room, once (%d)", count_line(s, kRefusedLine));
    CHECK(count_prefix(s, "send check: ") == 1, "...and no other refusal");
    int certs = first_line(s, "certs.db: "), refusal = first_line(s, "send check: "), tick0 = first_line(s, "after tick 0");
    CHECK(certs >= 0 && refusal >= 0 && tick0 >= 0 && certs < tick0 && refusal < tick0, "both at the first tick of the room (lines %d, %d; first tick %d)", certs, refusal, tick0);
    CHECK(certs > first_line(s, "stanza aperta") && certs < refusal, "after the room's own first lines, certs.db first and then the refusal");
    CHECK(gReads - reads == 1, "certs.db read once for the room (%d)", gReads - reads);
}

// A second room: what certs.db says once more (its own log), the refusal not again (it was said).
static void second_room(void) {
    int reads = gReads, s = 0;
    CHECK(room(&s) == 0 && s != 0, "the second room");
    CHECK(count_line(s, kOldLine) == 1, "the second room's log says what certs.db says, once (%d)", count_line(s, kOldLine));
    CHECK(count_prefix(s, "send check: ") == 0, "the refusal was said once, in the room after it");
    CHECK(gReads - reads == 1, "certs.db read once for the room (%d)", gReads - reads);
}

// certs.db that the reader refuses, and no certs.db at all: the room's log says why, as the page of 3DS Link Delivery does ("PROBLEM: ").
static void bad_certs(void) {
    int s = 0;
    gCtxT.certsDb = gJunkDb;
    gCtxT.certsDbSize = sizeof(gJunkDb);
    CHECK(room(&s) == 0 && s != 0, "a room with a certs.db that is not a container");
    const char* failed = "PROBLEM: certs.db: FAILED: not a DIFF container | 0 bytes, DIFF table 0 selector 0, CERT used 0x0, 0 entries | Root/CA00000003 MISSING, "
                         "XS0000000c MISSING, CP0000000b MISSING | chain sha -";
    CHECK(count_line(s, failed) == 1, "the room's log says the reader's refusal, once (%d)", count_line(s, failed));
    CHECK(count_prefix(s, "PROBLEM: certs.db: ") == 1 && count_prefix(s, "certs.db: ") == 0, "one line of certs.db in the room");
    gCtxT.certsDb = NULL;
    gCtxT.certsDbSize = 0;
    CHECK(room(&s) == 0 && s != 0, "a room with no certs.db");
    CHECK(count_line(s, "PROBLEM: certs.db: not read (no database)") == 1, "the room's log says that there is none, once");
    gCtxT.certsDb = gOldDb;
    gCtxT.certsDbSize = sizeof(gOldDb);
}

// A room that cannot be made (sender.c: one tick with the log closed, then -1): nothing written, nothing read, the refusal kept for the next room.
static void room_not_made(void) {
    refused();
    int lines = gLines, reads = gReads, s = 0;
    gRoomFails = 1;
    CHECK(room(&s) == -1 && s == 0, "the room that cannot be made opens no log and says -1 as before");
    gRoomFails = 0;
    CHECK(gLines == lines && gReads == reads, "nothing written, certs.db not read");
    CHECK(room(&s) == 0 && s != 0, "the next room");
    CHECK(count_line(s, kRefusedLine) == 1, "the next room's log says the refusal kept, once (%d)", count_line(s, kRefusedLine));
    CHECK(count_line(s, kOldLine) == 1, "...and what certs.db says, once (%d)", count_line(s, kOldLine));
}

// 3DS Link Delivery (dl_log_open "dlp"): what certs.db says, once, as before. A refusal while a log is open is said at once, in that log, and the
// room after it does not say it again.
static void dlp_session(void) {
    int reads = gReads;
    dl_log_open("dlp");
    int s = gSession;
    CHECK(strcmp(gRole[s % MAX_SESSIONS], "dlp") == 0 && count_line(s, kOldLine) == 1, "3DS Link Delivery's log says what certs.db says, as before");
    CHECK(gReads - reads == 1, "...one reading");
    refused();
    CHECK(count_line(s, kRefusedLine) == 1, "a refusal with the log open is said at once, in that log");
    dl_log_close();
    int r = 0;
    CHECK(room(&r) == 0 && r != 0, "a room after it");
    CHECK(count_prefix(r, "send check: ") == 0, "the room does not say again a refusal that was said");
    CHECK(count_line(r, kOldLine) == 1, "the room says what certs.db says, once (%d)", count_line(r, kOldLine));
}

// The Debug log off (the default): no log is opened, nothing is written, certs.db is not read for a line; the room runs as before. (Last: the refusal
// the check keeps here would be said by the first room with its log open, which this test does not ask.)
static void debug_off(void) {
    gDebug = 0;
    int lines = gLines, sessions = gSession, reads = gReads, s = 0;
    refused();
    CHECK(room(&s) == 0 && s == 0, "the room runs as before, with no log");
    CHECK(gLines == lines && gSession == sessions && gReads == reads, "nothing written, no log opened, certs.db not read (%d readings)", gReads - reads);
    gDebug = 1;
}

int main(void) {
    refusal_then_room();
    second_room();
    bad_certs();
    room_not_made();
    dlp_session();
    debug_off();
    printf("%d rooms, %d sessions of the log, %d lines written, %d dropped (written while the log was closed), %d readings of certs.db\n", gRooms, gSession, gLines,
           gDropped, gReads);
    if(gFail) {
        printf("delivery_log_test: %d FAILURE(S)\n", gFail);
        return 1;
    }
    printf("delivery_log_test: all ok\n");
    return 0;
}
