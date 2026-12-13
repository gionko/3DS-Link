// rx_batch_test: the rule that bounds one round of the receiver's network thread on an Old 3DS (ConfigApp/titleshare_host/rx_batch.h), against the loop
// the thread runs (a model of it: a queue of frames from the radio, a clock that moves as frames are handled):
//   * on an Old console a round leaves after 64 frames or 20 ms (the clock is read every 16 frames), says "more", and the next round starts at once,
//     so the acknowledgements (every 120 ms) and the link check (every 50 ms) are never kept waiting by a long queue;
//   * on any other console (and when the system could not say what the console is) the round drains the queue exactly as the thread always did;
//   * "Old" is only a console the system said is not a New one: a failed call is not an Old.
//   rx_batch_test           (no arguments: prints and exits 0 when every check holds)
#include <stdio.h>
#include <stdlib.h>

#include "rx_batch.h"

static int gFail;
#define CHECK(c, ...)                         \
    do {                                      \
        if(!(c)) {                            \
            gFail++;                          \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);              \
            printf("\n");                     \
        }                                     \
    } while(0)

typedef struct {
    uint32_t rounds;       // rounds needed to empty the queue
    uint32_t maxFrames;    // the most frames one round took
    uint32_t maxRoundMs;   // the longest round, in ms of the model's clock
    uint32_t limited;      // rounds that left because of the limit
    uint32_t drained;      // frames taken in all
} outcome;

// The loop of net_fn, reduced to what the rule touches: `queue` frames wait; every frame costs `usPerFrame` microseconds; a round that leaves with
// `more` is followed by another at once, a round that drained the queue ends the model.
static outcome run(int enabled, uint32_t queue, uint32_t usPerFrame) {
    outcome o = {0, 0, 0, 0, 0};
    uint64_t clockUs = 0;
    while(queue > 0) {
        uint32_t batch = 0;
        uint64_t startUs = clockUs;
        int more = 0;
        for(;;) {
            if(enabled && batch > 0) {
                uint32_t el = rx_batch_clock_due(batch) ? (uint32_t) ((clockUs - startUs) / 1000) : 0;
                if(rx_batch_leave(1, batch, el)) {
                    more = 1;
                    o.limited++;
                    break;
                }
            }
            if(queue == 0) {
                break; // udsPullPacket answered "nothing"
            }
            queue--;
            batch++;
            clockUs += usPerFrame;
        }
        o.rounds++;
        o.drained += batch;
        if(batch > o.maxFrames) {
            o.maxFrames = batch;
        }
        uint32_t ms = (uint32_t) ((clockUs - startUs) / 1000);
        if(ms > o.maxRoundMs) {
            o.maxRoundMs = ms;
        }
        if(!more) {
            break;
        }
    }
    return o;
}

int main(void) {
    // the signal: Old only when the call worked AND said "not New"
    CHECK(rx_is_old(1, 0) == 1, "a console the system says is not a New one is an Old");
    CHECK(rx_is_old(1, 1) == 0, "a New console is not");
    CHECK(rx_is_old(0, 0) == 0, "a call that failed (isNew left at 0) is not an Old: the thread works as it always did");
    CHECK(rx_is_old(0, 1) == 0, "a failed call is not an Old");

    // the rule on its own
    CHECK(!rx_batch_leave(0, 1000, 1000), "disabled: never leaves");
    CHECK(!rx_batch_leave(1, 63, 0), "63 frames, no time passed: stays");
    CHECK(rx_batch_leave(1, 64, 0), "64 frames: leaves");
    CHECK(rx_batch_leave(1, 200, 0), "more than 64 frames: leaves");
    CHECK(!rx_batch_leave(1, 16, 19), "19 ms: stays");
    CHECK(rx_batch_leave(1, 16, 20), "20 ms: leaves");
    CHECK(rx_batch_clock_due(16) && rx_batch_clock_due(32) && rx_batch_clock_due(48) && rx_batch_clock_due(64), "the clock is read every 16 frames");
    CHECK(!rx_batch_clock_due(0) && !rx_batch_clock_due(1) && !rx_batch_clock_due(15) && !rx_batch_clock_due(17), "and not between");

    // a long queue on an Old console (234 980 frames in one round were seen in the logs of the Old; the queue holds ~130)
    outcome o = run(1, 130, 200);
    CHECK(o.drained == 130, "every frame is taken: %u", o.drained);
    CHECK(o.maxFrames <= 64, "a round takes at most 64 frames: %u", o.maxFrames);
    CHECK(o.rounds == 3 && o.limited == 2, "130 frames at 200 us: 3 rounds, 2 left at the limit: %u / %u", o.rounds, o.limited);
    // slow frames (a busy console: 2 ms each): the 20 ms bound wins before 64 frames
    o = run(1, 130, 2000);
    CHECK(o.drained == 130, "slow frames, every frame is taken: %u", o.drained);
    CHECK(o.maxRoundMs <= 20 + 16 * 2, "no round lasts much more than 20 ms (a clock read every 16 frames): %u ms", o.maxRoundMs);
    CHECK(o.maxFrames <= 16 * 2, "slow frames: the clock stops the round long before 64: %u", o.maxFrames);
    CHECK(o.limited >= 3, "and rounds left at the limit: %u", o.limited);
    // a queue that is short: nothing changes
    o = run(1, 10, 200);
    CHECK(o.rounds == 1 && o.limited == 0 && o.drained == 10, "a short queue is one round, no limit hit");
    o = run(1, 0, 200);
    CHECK(o.rounds == 0 || (o.rounds == 1 && o.drained == 0), "an empty queue");
    // not an Old: the same queue is drained in one round, as the thread always did
    o = run(0, 130, 200);
    CHECK(o.rounds == 1 && o.maxFrames == 130 && o.limited == 0, "not an Old: one round of 130 frames: %u rounds, %u frames", o.rounds, o.maxFrames);
    o = run(0, 5000, 2000);
    CHECK(o.rounds == 1 && o.drained == 5000 && o.limited == 0, "not an Old: unbounded as before");
    // exactly 64 frames waiting: one round takes them all and the limit is not "hit" for nothing (the next pull answers "nothing" in the next round)
    o = run(1, 64, 100);
    CHECK(o.drained == 64 && o.maxFrames == 64, "exactly 64 frames");

    printf(gFail ? "rx_batch_test: %d FAILURES\n" : "rx_batch_test: ok\n", gFail);
    return gFail ? 1 : 0;
}
