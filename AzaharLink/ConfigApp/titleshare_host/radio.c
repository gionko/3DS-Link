#include "radio.h"

#include <stdio.h>
#include <string.h>

#include "log.h"

static volatile int gHeld, gUp, gDown;
static size_t gShared;
static uint64_t gNextAt;     // no step before this time
static uint64_t gDownSince;
static int gStopSeen;        // a call answered "radio off", or too many failed in a row
static int gFails;
static uint32_t gOpens;      // attempts of udsInit since radio_open

static void reset_state(void) {
    gDown = 0;
    gNextAt = 0;
    gDownSince = 0;
    gStopSeen = 0;
    gFails = 0;
    gOpens = 0;
}

Result radio_open(size_t shared_mem) {
    const Result r = udsInit(shared_mem, NULL);
    gShared = shared_mem;
    gUp = R_SUCCEEDED(r);
    gHeld = gUp;
    reset_state();
    return r;
}

void radio_close(void) {
    gHeld = 0;
    if(gUp) {
        gUp = 0;
        udsExit();
    }

    reset_state();
}

int radio_up(void) {
    return gUp;
}

int radio_down(void) {
    return gDown;
}

int radio_stopped(void) {
    if(!gUp) {
        return gHeld;
    }

    udsConnectionStatus cs;
    memset(&cs, 0, sizeof(cs));
    const Result rc = udsGetConnectionStatus(&cs);
    return rl_service_stopped((int32_t) rc, cs.status);
}

void radio_log(const char* who, const char* what) {
    if(!ts_log_active()) {
        return;
    }

    udsConnectionStatus cs;
    memset(&cs, 0, sizeof(cs));
    Result rc = 0;
    if(gUp) {
        rc = udsGetConnectionStatus(&cs);
    }

    ndmExclusiveState exclusive = NDM_EXCLUSIVE_STATE_NONE;
    Result rn = ndmuInit();
    if(R_SUCCEEDED(rn)) {
        rn = NDMU_GetExclusiveState(&exclusive);
        ndmuExit();
    }

    ts_log("radio (%s): %s | servizio %s, stato 0x%x (rc 0x%08lx), nodi %u/%u, bitmask 0x%x | wifi %u/3, rete di sistema %u | NDM stato esclusivo %d (rc 0x%08lx) | memoria condivisa del servizio %u KiB",
           who, what, gUp ? "aperto" : "chiuso", (unsigned int) cs.status, (unsigned long) rc, (unsigned int) cs.total_nodes, (unsigned int) cs.max_nodes, (unsigned int) cs.node_bitmask,
           (unsigned int) osGetWifiStrength(), (unsigned int) OS_SharedConfig->network_state, (int) exclusive, (unsigned long) rn, (unsigned int) (gShared / 1024));
}

int radio_ready(const char* who) {
    if(!gHeld) {
        return 0;
    }

    uint64_t now = osGetTime();
    if(gUp) {
        if(now < gNextAt) {
            return 0; // (just opened: the service says what it is a moment after udsInit returns)
        }

        if(!gStopSeen && !radio_stopped()) {
            if(gDown) {
                gDown = 0;
                ts_log("radio (%s): il wireless e' tornato dopo %llu ms (%u aperture)", who, (unsigned long long) (now - gDownSince), (unsigned int) gOpens);
                radio_log(who, "di nuovo utilizzabile");
            }

            return 1;
        }

        // stopped: only closing and opening it again brings it back (with the exclusive state of NDM given up meanwhile)
        if(!gDown) {
            gDown = 1;
            gDownSince = now;
        }

        radio_log(who, "servizio fermo: lo chiudo (udsExit)");
        gUp = 0;
        udsExit();
        gStopSeen = 0;
        gFails = 0;
        radio_log(who, "chiuso");
        gNextAt = osGetTime() + RL_RETRY_MS;
        return 0;
    }

    if(now < gNextAt) {
        return 0;
    }

    gDown = 1;
    gOpens++;
    const Result r = udsInit(gShared, NULL);
    now = osGetTime();
    if(R_FAILED(r)) {
        ts_log("radio (%s): udsInit n.%u fallito 0x%08lx: riprovo fra %u ms", who, (unsigned int) gOpens, (unsigned long) r, (unsigned int) RL_RETRY_MS);
        radio_log(who, "dopo il tentativo");
        gNextAt = now + RL_RETRY_MS;
        return 0;
    }

    gUp = 1;
    ts_log("radio (%s): udsInit n.%u riuscito", who, (unsigned int) gOpens);
    radio_log(who, "appena aperto");
    gNextAt = osGetTime() + RL_SETTLE_MS;
    return 0;
}

void radio_failed(const char* who, Result rc) {
    gFails++;
    if((uint32_t) rc == RL_RC_RADIO_OFF || gFails >= RL_FAILS_BEFORE_REOPEN) {
        gStopSeen = 1;
    }

    if(gFails <= RL_FAILS_BEFORE_REOPEN) {
        ts_log("radio (%s): chiamata fallita 0x%08lx (%d di fila)%s", who, (unsigned long) rc, gFails, gStopSeen ? ": il servizio va riaperto" : "");
    }
}

void radio_worked(void) {
    gFails = 0;
}

void radio_free_bind(udsBindContext* ctx) {
    if(ctx->BindNodeID != 0) {
        udsUnbind(ctx); // (clears the context: a second call does nothing)
    }
}

// ---------------------------------------------------------------- a link that is being brought back

void radio_link_drop(radio_link* link) {
    radio_log(link->who, "collegamento perso: lascio quello che ne resta");
    if(gUp) {
        if(link->host) {
            udsDestroyNetwork();
        } else {
            udsDisconnectNetwork();
        }
    }

    radio_free_bind(link->bind);
    link->tries = 0;
    link->next_try = 0;
    radio_worked();
}

int radio_link_step(radio_link* link) {
    if(!radio_ready(link->who) || osGetTime() < link->next_try) {
        return 0;
    }

    link->tries++;
    if(link->build(link->arg)) {
        radio_worked();
        ts_log("radio (%s): collegamento rifatto al tentativo %u", link->who, (unsigned int) link->tries);
        radio_log(link->who, "collegamento rifatto");
        return 1;
    }

    radio_free_bind(link->bind);
    link->next_try = osGetTime() + link->retry_ms;
    return 0;
}

static void link_main(void* arg) {
    radio_link* link = (radio_link*) arg;
    while(!link->stop) {
        if(radio_link_step(link)) {
            link->built = 1;
            break;
        }

        svcSleepThread(50ULL * 1000000ULL);
    }
}

void radio_link_start(radio_link* link) {
    link->stop = 0;
    link->built = 0;
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    link->thread = threadCreate(link_main, link, 32 * 1024, prio < 0x3F ? prio + 1 : prio, -2, false);
    if(link->thread == NULL) {
        ts_log("radio (%s): thread del recupero non creato, si recupera dal ciclo", link->who);
    }
}

static void link_join(radio_link* link) {
    threadJoin(link->thread, U64_MAX);
    threadFree(link->thread);
    link->thread = NULL;
}

int radio_link_poll(radio_link* link) {
    if(link->thread == NULL) {
        if(!link->built) {
            link->built = radio_link_step(link);
        }

        return link->built;
    }

    if(!link->built) {
        return 0;
    }

    link_join(link);
    return 1;
}

void radio_link_cancel(radio_link* link) {
    if(link->thread != NULL) {
        link->stop = 1;
        link_join(link);
    }
}
