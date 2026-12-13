// The bound of one round of the receiver's network thread, for an Old 3DS only (Titles Delivery, plan R1 of analysis/titledelivery-old3ds-2026-11-30).
//
// The thread empties the radio's queue of frames, then answers (acknowledgements every 120 ms, the link check every 50 ms, the roster). On the Old
// the queue is longer than the thread can empty before the sender gives up on it: the logs of the Old show rounds of 234 980 frames and
// "WATCHDOG rete ... sezione 1" of seconds, the sender hears nothing for 30 s and drops the console, while on the New 3DS a round is 41 frames at
// most in 32 729 lines. So an Old's round now leaves after 64 frames or 20 ms (the clock is read every 16 frames: a read is a system call), says
// "more", and the next round starts at once without waiting for the radio's event. Everything else of the loop is as it was; nothing of the protocol changes.
//
// A console that is not an Old (or that the system could not say) runs the loop as it always did: `enabled` is 0 and nothing here is ever asked.
// "Old" is only a console that APT_CheckNew3DS said is NOT a New one: a call that failed is not an Old (ctx.c sets isOld with rx_is_old).
// Pure functions, tested on the PC by Tests/rx_batch_test.c; the loop that uses them is source/receiver.c (net_fn).
#pragma once
#include <stdint.h>

#define TS_RX_BATCH 64u // frames one round takes at most
#define TS_RX_MS 20u    // milliseconds one round lasts at most (looked at every TS_RX_CLOCK_EVERY frames)
#define TS_RX_CLOCK_EVERY 16u

// ok: the call to the system worked; isNew: what it said. 1 = a console the system says is not a New one.
static inline int rx_is_old(int ok, int isNew) {
    return ok && !isNew;
}

// Is it time to read the clock (after `frames` frames of this round)?
static inline int rx_batch_clock_due(uint32_t frames) {
    return frames > 0 && frames % TS_RX_CLOCK_EVERY == 0;
}

// Must the round leave now? frames: taken so far; elapsedMs: the round's age, only meaningful when rx_batch_clock_due(frames) (else pass 0).
static inline int rx_batch_leave(int enabled, uint32_t frames, uint32_t elapsedMs) {
    return enabled && (frames >= TS_RX_BATCH || elapsedMs >= TS_RX_MS);
}
