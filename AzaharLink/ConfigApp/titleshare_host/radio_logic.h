// The numbers the recovery of the local wireless decides on. Pure: Tests/radio_test.c builds it on a PC. Where they come from: the logs of an
// Old 3DS whose wireless switch was moved while the app held the wireless (2026-12-04) and a reading of the code of the nwm module
// (analysis/wifi-recupero-2026-12-06/ESITO.md): when the system stops the wireless, the service answers "status 11" (and 0xC9411002 to
// what would use the radio) from then on, also after the switch is back on, until it is closed (udsExit) and opened again (udsInit).
#pragma once

#include <stdint.h>

#define RL_STATUS_HOST    6u
#define RL_STATUS_CLIENT  9u
#define RL_STATUS_STOPPED 11u
#define RL_RC_RADIO_OFF   0xC9411002u

#define RL_HOST_GRACE_MS   1000u // our room must be wrong this long before it is made again (the firmware shows passing states for ~100 ms)
#define RL_CLIENT_GRACE_MS 1500u // the room we joined, the same
#define RL_RETRY_MS        2000u // from a close to the next open, and between two opens that failed
#define RL_SETTLE_MS       300u  // from an open to the first look at its status
#define RL_FAILS_BEFORE_REOPEN 5 // calls that fail in a row (not "radio off"): the service is closed and opened again anyway

// 1 = the wireless service itself is stopped: no network can be made, joined or looked for until it is closed and opened again.
// `rc` is the result of udsGetConnectionStatus, `status` what it said.
static inline int rl_service_stopped(int32_t rc, uint32_t status) {
    return rc < 0 ? (uint32_t) rc == RL_RC_RADIO_OFF : status == RL_STATUS_STOPPED;
}

// 1 = the room this console made is there (bit 0 of the nodes is this console).
static inline int rl_host_up(int32_t rc, uint32_t status, uint16_t node_bitmask) {
    return rc >= 0 && status == RL_STATUS_HOST && (node_bitmask & 1) != 0;
}

// 1 = this console is in the room it joined. The count of the nodes alone does not say it: a stopped service keeps the old count.
static inline int rl_client_up(int32_t rc, uint32_t status, int total_nodes) {
    return rc >= 0 && status == RL_STATUS_CLIENT && total_nodes >= 2;
}
