// The local wireless of the app in one place: the only udsInit / udsExit, and the one recovery of a wireless the system took away (the wireless
// switch of an Old 3DS / 2DS above all). Every service that uses the local wireless comes here: Titles Delivery (the sender, the receiver, the
// search for rooms) and 3DS Link Delivery.
//
// How a service that lost its link brings it back:
//   1. it drops what is left of the link (radio_link_drop: destroy or disconnect, and the bind slot given back);
//   2. it asks radio_ready() before every new attempt: a stopped service is closed and opened again, a step at a time;
//   3. it makes or joins the room again (its own `build`), and a failed attempt gives the bind slot back (libctru keeps it taken).
// Nothing here sleeps or waits: a call is at most one udsExit or one udsInit.
//
// One thread at a time works on the wireless (the pages that use it are never up together). Every step writes a line in the module's log
// (3DSLink-TitleDelivery.log, only with the app's Debug log on): "radio (who): ...".
#pragma once

#include <3ds.h>
#include <stdint.h>

#include "radio_logic.h"

#ifdef __cplusplus
extern "C" {
#endif

// Opens the local wireless (udsInit) and remembers that the app wants it, until radio_close.
Result radio_open(size_t shared_mem);
void radio_close(void);
// 1 = the service is open at this moment (between the udsExit and the udsInit of a recovery it is not).
int radio_up(void);
// 1 = the service stopped and has not come back yet (for the screens; safe from any thread).
int radio_down(void);
// 1 = the service is stopped now, or closed by a recovery (asks the service).
int radio_stopped(void);

// 1 = the service is open and working: build the link. 0 = not now: it is being closed and opened again (call again later).
int radio_ready(const char* who);
// A call that builds a link failed: "radio off" stops the service at once, anything else only after RL_FAILS_BEFORE_REOPEN in a row.
void radio_failed(const char* who, Result rc);
// ...and one worked: the row of failures starts again.
void radio_worked(void);

// Gives back the bind slot of a context (nothing to do for a context that holds none). A failed udsCreateNetwork / udsConnectNetwork can
// leave one taken (libctru, udsBind), and after fifteen of them no network can be made until the app starts again.
void radio_free_bind(udsBindContext* ctx);

// One line of evidence: what the service says (status, nodes), the wireless level and network state of the system, the exclusive state of NDM.
void radio_log(const char* who, const char* what);

// A link that is being brought back.
typedef struct {
    const char* who;      // in the log
    udsBindContext* bind; // the context of the link
    int host;             // 1 = the room is ours (destroyed), 0 = a room we joined (disconnected)
    uint32_t retry_ms;    // between two failed attempts
    int (*build)(void* arg); // one attempt to make or join the room again: 1 = done. It reports a failed call with radio_failed().
    void* arg;
    // (the recovery's own)
    uint32_t tries;
    uint64_t next_try;
    Thread thread;
    volatile int stop, built;
} radio_link;

// What is left of the link is dropped (the errors of a network that is gone do not matter) and the counts start again.
void radio_link_drop(radio_link* link);
// One step of the recovery: 1 = the link is built again.
int radio_link_step(radio_link* link);
// The same on a thread of its own, for a loop that draws the screen: start it, poll it (1 = built), cancel it (waits for the step in hand).
// Without a thread (none could be made) radio_link_poll takes a step itself.
void radio_link_start(radio_link* link);
int radio_link_poll(radio_link* link);
void radio_link_cancel(radio_link* link);

#ifdef __cplusplus
}
#endif
