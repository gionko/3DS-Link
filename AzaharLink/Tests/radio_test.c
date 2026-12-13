// ConfigApp/titleshare_host/radio.c (the one recovery of a wireless the system took away) against a model of the nwm service and of libctru's
// bind slots, on a PC. The model: moving the wireless switch off STOPS an open service (status 11, the old count of the nodes still there,
// 0xC9411002 to what would use the radio) and it stays stopped, switch on again or not, until udsExit + udsInit; a bind the service refuses
// leaves its slot taken (libctru udsBind: fifteen of them and every later network is -1). What udsInit answers while the switch is off is not
// known from a console: both answers are tried.
// Built and run by Tests/run.sh.
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <3ds.h>

#include "log.h"
#include "radio.h"

#define RC_OFF    ((Result) 0xC9411002u)
#define RC_CLOSED ((Result) 0xD8E007F7u)
#define RC_OTHER  ((Result) 0xC8A10001u)

static int failures;
#define CHECK(c, ...) do { if(!(c)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } } while(0)

// ---------------------------------------------------------------- the model
static u64 g_now = 1000000;
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
fake_shared_config g_shared_config = { 5 };

static int sw_on = 1;                // the wireless switch
static int opened, stopped;          // the service: opened by udsInit; stopped by the switch
static int network;                  // 0 none, 1 our room, 2 a room we joined
static int init_fails_when_off = 1;  // the two answers udsInit may give with the switch off
static u32 slots;
static int inits_ok, inits_bad, exits, ndm_users;
static ndmExclusiveState exclusive;
static int fail_builds;              // the next builds fail with RC_OTHER after the bind (libctru unbinds by itself then)

static char g_log[400000];
static size_t g_log_n;
static int log_on = 1;
void ts_log_open(const char* role) { (void) role; }
int ts_log_active(void) { return log_on; }
void ts_log(const char* fmt, ...) {
    if(!log_on) {
        return;
    }

    va_list ap;
    va_start(ap, fmt);
    pthread_mutex_lock(&g_lock);
    if(g_log_n < sizeof(g_log) - 600) {
        g_log_n += (size_t) vsnprintf(g_log + g_log_n, 590, fmt, ap);
        g_log[g_log_n++] = '\n';
    }

    pthread_mutex_unlock(&g_lock);
    va_end(ap);
}

u64 osGetTime(void) { return __atomic_load_n(&g_now, __ATOMIC_SEQ_CST); }
static void pass(u64 ms) { __atomic_add_fetch(&g_now, ms, __ATOMIC_SEQ_CST); }
void svcSleepThread(int64_t ns) { pass((u64) (ns / 1000000)); usleep(20); }

static void switch_off(void) { sw_on = 0; if(opened) { stopped = 1; } }
static void switch_on(void) { sw_on = 1; }

Result udsInit(size_t shared_mem, const char* username) {
    (void) shared_mem; (void) username;
    CHECK(!opened, "udsInit on an open service");
    if(!sw_on && init_fails_when_off) {
        inits_bad++;
        return RC_OFF; // (libctru gives the exclusive state back when udsInit fails)
    }

    inits_ok++;
    opened = 1;
    stopped = !sw_on;
    network = 0;
    slots = 0;
    exclusive = NDM_EXCLUSIVE_STATE_LOCAL_COMMUNICATIONS;
    return 0;
}

void udsExit(void) {
    CHECK(opened, "udsExit on a closed service");
    exits++;
    opened = 0;
    stopped = 0;
    network = 0;
    exclusive = NDM_EXCLUSIVE_STATE_NONE;
}

Result udsGetConnectionStatus(udsConnectionStatus* out) {
    memset(out, 0, sizeof(*out));
    if(!opened) {
        return RC_CLOSED;
    }

    if(stopped) {
        out->status = 11;
        out->total_nodes = 3;       // (the log of the Old 3DS: the old count stays)
        out->max_nodes = 8;
        return 0;
    }

    out->status = network == 1 ? 6 : network == 2 ? 9 : 3;
    out->total_nodes = network ? 2 : 0;
    out->node_bitmask = network ? 3 : 0;
    return 0;
}

Result udsDestroyNetwork(void) { network = 0; return stopped ? RC_OFF : 0; }
Result udsDisconnectNetwork(void) { network = 0; return stopped ? RC_OFF : 0; }

Result udsUnbind(udsBindContext* ctx) {
    CHECK(ctx->BindNodeID != 0, "udsUnbind of a context that holds no slot");
    slots &= ~(1u << (ctx->BindNodeID >> 1));
    memset(ctx, 0, sizeof(*ctx));
    return opened ? 0 : RC_CLOSED;
}

// udsCreateNetwork / udsConnectNetwork as libctru does them: the slot first, then the service
static Result fake_network(udsBindContext* ctx, int kind) {
    u32 pos = 1;
    while(pos < 16 && (slots & (1u << pos))) {
        pos++;
    }

    memset(ctx, 0, sizeof(*ctx));
    if(pos == 16) {
        return (Result) -1;
    }

    slots |= 1u << pos;
    ctx->BindNodeID = pos << 1;
    if(!opened) {
        return RC_CLOSED;
    }

    if(stopped) {
        return RC_OFF; // the bind is refused: the slot stays taken
    }

    if(fail_builds > 0) {
        fail_builds--;
        udsUnbind(ctx);
        return RC_OTHER;
    }

    network = kind;
    return 0;
}

static int slots_taken(void) {
    int n = 0;
    for(u32 m = slots; m; m &= m - 1) {
        n++;
    }

    return n;
}

Result ndmuInit(void) { ndm_users++; return 0; }
void ndmuExit(void) { ndm_users--; }
Result NDMU_GetExclusiveState(ndmExclusiveState* out) { *out = exclusive; return 0; }
u8 osGetWifiStrength(void) { return sw_on ? 3 : 0; }

struct fake_thread { pthread_t t; void (*entry)(void*); void* arg; };
static int no_threads;
static void* thread_main(void* p) { Thread t = (Thread) p; t->entry(t->arg); return NULL; }
Result svcGetThreadPriority(s32* out, Handle thread) { (void) thread; *out = 0x30; return 0; }
Thread threadCreate(void (*entry)(void*), void* arg, size_t stack, int prio, int core, bool detached) {
    (void) stack; (void) prio; (void) core; (void) detached;
    if(no_threads) {
        return NULL;
    }

    Thread t = (Thread) calloc(1, sizeof(*t));
    t->entry = entry;
    t->arg = arg;
    pthread_create(&t->t, NULL, thread_main, t);
    return t;
}
Result threadJoin(Thread t, u64 timeout_ns) { (void) timeout_ns; pthread_join(t->t, NULL); return 0; }
void threadFree(Thread t) { free(t); }

// ---------------------------------------------------------------- the cases
typedef struct { udsBindContext bind; int kind; int builds; } room_t;

static int build_room(void* arg) {
    room_t* r = (room_t*) arg;
    r->builds++;
    const Result rc = fake_network(&r->bind, r->kind);
    if(R_FAILED(rc)) {
        radio_failed("prova", rc);
        return 0;
    }

    return 1;
}

static void reset_model(int init_answer_off) {
    sw_on = 1; opened = 0; stopped = 0; network = 0; slots = 0; fail_builds = 0; init_fails_when_off = init_answer_off;
    inits_ok = inits_bad = exits = 0; exclusive = NDM_EXCLUSIVE_STATE_NONE; g_log_n = 0; g_log[0] = 0;
}

static void rules(void) {
    // the receiver of the Old 3DS, 2026-12-04: status 11 with the three nodes it had; the rule of before ("the call worked and two nodes or
    // more") said the link was there, and no reconnection was ever tried
    CHECK(!rl_client_up(0, 11, 3), "a stopped service with the old count of the nodes is not a link");
    CHECK(rl_client_up(0, 9, 2), "a room we joined");
    CHECK(!rl_client_up(0, 9, 1), "a room with nobody but us");
    CHECK(!rl_client_up(RC_OFF, 9, 2), "a status that cannot be read");
    CHECK(rl_host_up(0, 6, 1), "our room");
    CHECK(!rl_host_up(0, 6, 0), "our bit gone");
    CHECK(!rl_host_up(0, 11, 1), "stopped");
    CHECK(!rl_host_up(0, 3, 0), "no network");
    CHECK(rl_service_stopped(0, 11), "status 11 is a stopped service");
    CHECK(rl_service_stopped(RC_OFF, 0), "0xC9411002 is a stopped service");
    CHECK(!rl_service_stopped(0, 3) && !rl_service_stopped(0, 6) && !rl_service_stopped(0, 9), "a working service");
    CHECK(!rl_service_stopped(RC_OTHER, 0), "another error is not enough by itself");
}

// the switch goes off under a link and comes back `off_ms` later; the recovery runs from the loop (thread = 0) or on its own thread
static void off_and_on(const char* label, int kind, int init_answer_off, u32 off_ms, int thread) {
    reset_model(init_answer_off);
    no_threads = !thread;
    room_t room;
    memset(&room, 0, sizeof(room));
    room.kind = kind;
    CHECK(R_SUCCEEDED(radio_open(0x40000)), "%s: radio_open", label);
    CHECK(radio_up() && !radio_down() && !radio_stopped(), "%s: open and working", label);
    CHECK(radio_ready("prova") == 1, "%s: ready at once", label);
    CHECK(R_SUCCEEDED(fake_network(&room.bind, kind)), "%s: the first room", label);

    switch_off();
    CHECK(radio_stopped(), "%s: the service is seen stopped", label);
    radio_link link;
    memset(&link, 0, sizeof(link));
    link.who = "prova"; link.bind = &room.bind; link.host = kind == 1; link.retry_ms = kind == 1 ? RL_RETRY_MS : 50; link.build = build_room; link.arg = &room;
    radio_link_drop(&link);
    CHECK(slots_taken() == 0, "%s: the slot of the lost link is given back (%d)", label, slots_taken());

    // with the switch off: nothing is built, nothing is leaked, the service is not hammered
    const u64 off_at = osGetTime();
    while(osGetTime() < off_at + off_ms) {
        CHECK(radio_link_step(&link) == 0, "%s: a link cannot be built with the switch off", label);
        pass(20);
    }

    CHECK(radio_down(), "%s: the screens are told the wireless is down", label);
    CHECK(slots_taken() == 0, "%s: no slot left taken while the switch is off (%d)", label, slots_taken());
    const int tries = inits_ok + inits_bad - 1;
    CHECK(tries >= (int) (off_ms / 3000) && tries <= (int) (off_ms / RL_RETRY_MS) + 1, "%s: an opening every 2 s or so, not more (%d in %u ms)", label, tries, off_ms);

    switch_on();
    const u64 on_at = osGetTime();
    int built = 0;
    if(thread) {
        radio_link_start(&link);
        for(int i = 0; i < 400000 && !(built = radio_link_poll(&link)); i++) {
            usleep(50);
        }

        radio_link_cancel(&link);
    } else {
        radio_link_start(&link);
        while(osGetTime() < on_at + 10000 && !(built = radio_link_poll(&link))) {
            pass(20);
        }
    }

    const u64 took = osGetTime() - on_at;
    printf("%-58s %s after %llu ms, udsInit %d ok %d refused, udsExit %d, slots %d\n", label, built ? "link back" : "LINK NOT BACK", (unsigned long long) took, inits_ok, inits_bad,
           exits, slots_taken());
    CHECK(built, "%s: the link must come back once the switch is on", label);
    CHECK(thread || took <= RL_RETRY_MS + RL_SETTLE_MS + 500, "%s: back within one wait (%llu ms)", label, (unsigned long long) took);
    CHECK(network == kind && slots_taken() == 1, "%s: one network, one slot (%d, %d)", label, network, slots_taken());
    CHECK(radio_ready("prova") == 1 && !radio_down(), "%s: no longer down", label);
    CHECK(exclusive == NDM_EXCLUSIVE_STATE_LOCAL_COMMUNICATIONS, "%s: the open service holds the exclusive state", label);
    CHECK(strstr(g_log, "stato 0xb") != NULL, "%s: the log says what the service said", label);
    CHECK(strstr(g_log, "NDM stato esclusivo 0") != NULL, "%s: the log shows the exclusive state given up between two openings", label);
    CHECK(strstr(g_log, "il wireless e' tornato dopo") != NULL && strstr(g_log, "collegamento rifatto al tentativo") != NULL, "%s: the log says it came back", label);
    radio_free_bind(&room.bind);
    radio_free_bind(&room.bind); // (a second time does nothing)
    radio_close();
    CHECK(!opened && inits_ok == exits && ndm_users == 0, "%s: every opening has its close (%d/%d, ndm %d)", label, inits_ok, exits, ndm_users);
}

static void failed_calls(void) {
    reset_model(1);
    no_threads = 1;
    radio_open(0x40000);
    for(int i = 0; i < RL_FAILS_BEFORE_REOPEN - 1; i++) {
        radio_failed("prova", RC_OTHER);
        CHECK(radio_ready("prova") == 1, "a few failed calls do not close the service (%d)", i + 1);
    }

    radio_worked();
    radio_failed("prova", RC_OTHER);
    CHECK(radio_ready("prova") == 1 && exits == 0, "the row starts again after a call that worked");
    for(int i = 0; i < RL_FAILS_BEFORE_REOPEN - 1; i++) {
        radio_failed("prova", RC_OTHER);
    }

    CHECK(radio_ready("prova") == 0 && exits == 1, "five in a row: closed to be opened again");
    CHECK(radio_ready("prova") == 0 && inits_ok == 1, "not opened again at once");
    pass(RL_RETRY_MS);
    CHECK(radio_ready("prova") == 0 && inits_ok == 2, "opened after the wait; the status is read a moment later");
    CHECK(radio_ready("prova") == 0, "settling");
    pass(RL_SETTLE_MS);
    CHECK(radio_ready("prova") == 1, "ready");
    radio_failed("prova", RC_OFF);
    CHECK(radio_ready("prova") == 0 && exits == 2, "0xC9411002 closes the service at once");

    // closed by a recovery when the page goes: nothing is closed twice
    radio_close();
    CHECK(exits == 2 && inits_ok == 2, "radio_close on a service a recovery has closed (%d/%d)", inits_ok, exits);
    CHECK(radio_ready("prova") == 0 && inits_ok == 2, "after radio_close nothing opens it again");
    CHECK(!radio_stopped() && !radio_down(), "a closed page has nothing down");
}

static void many_failed_builds(void) {
    reset_model(1);
    no_threads = 1;
    radio_open(0x40000);
    room_t room;
    memset(&room, 0, sizeof(room));
    room.kind = 1;
    radio_link link;
    memset(&link, 0, sizeof(link));
    link.who = "prova"; link.bind = &room.bind; link.host = 1; link.retry_ms = 100; link.build = build_room; link.arg = &room;
    radio_link_drop(&link);
    fail_builds = 40;
    int built = 0;
    for(int i = 0; i < 20000 && !built; i++) {
        built = radio_link_step(&link);
        pass(20);
    }

    printf("%-58s %s, %d builds, udsExit %d, slots %d\n", "forty rooms refused one after another", built ? "link back" : "LINK NOT BACK", room.builds, exits, slots_taken());
    CHECK(built && room.builds == 41 && slots_taken() == 1, "forty failed builds leave nothing behind");
    CHECK(exits >= 40 / RL_FAILS_BEFORE_REOPEN - 1, "a service that keeps refusing is opened again now and then (%d)", exits);
    radio_close();
}

static void cancel_while_down(void) {
    reset_model(1);
    no_threads = 0;
    radio_open(0x40000);
    room_t room;
    memset(&room, 0, sizeof(room));
    room.kind = 2;
    switch_off();
    radio_link link;
    memset(&link, 0, sizeof(link));
    link.who = "prova"; link.bind = &room.bind; link.retry_ms = 50; link.build = build_room; link.arg = &room;
    radio_link_drop(&link);
    radio_link_start(&link);
    usleep(20000);
    CHECK(radio_link_poll(&link) == 0, "nothing to poll while the switch is off");
    radio_link_cancel(&link); // B on the console: it comes back
    radio_link_cancel(&link);
    const int calls = inits_ok + inits_bad + exits;
    usleep(20000);
    CHECK(inits_ok + inits_bad + exits == calls, "a cancelled recovery touches the wireless no more");
    CHECK(slots_taken() == 0, "no slot left (%d)", slots_taken());
    radio_close();
    CHECK(!opened && inits_ok == exits, "closed");
    printf("%-58s done\n", "cancelled while the wireless is off");
}

static void never_opened(void) {
    reset_model(1);
    sw_on = 0;
    CHECK(R_FAILED(radio_open(0x40000)), "no wireless at the start");
    CHECK(!radio_up() && !radio_stopped() && radio_ready("prova") == 0 && inits_bad == 1, "a page that could not open it does not keep trying");
    radio_close();
    CHECK(exits == 0, "nothing to close");
}

static void log_off(void) {
    reset_model(1);
    log_on = 0;
    radio_open(0x40000);
    switch_off();
    radio_ready("prova");
    CHECK(g_log_n == 0 && ndm_users == 0, "with the log off no line and no call made for a line");
    radio_close();
    log_on = 1;
}

int main(void) {
    rules();
    off_and_on("our room, udsInit refused with the switch off", 1, 1, 10000, 0);
    off_and_on("our room, udsInit accepted with the switch off", 1, 0, 10000, 0);
    off_and_on("joined room, udsInit refused with the switch off", 2, 1, 40000, 0);
    off_and_on("joined room, udsInit accepted with the switch off", 2, 0, 40000, 0);
    off_and_on("joined room, recovery on its own thread", 2, 1, 6000, 1);
    failed_calls();
    many_failed_builds();
    cancel_while_down();
    never_opened();
    log_off();
    printf(failures ? "radio_test: %d FAILURE(S)\n" : "radio_test: all ok\n", failures);
    return failures != 0;
}
