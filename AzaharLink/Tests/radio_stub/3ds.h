// What ConfigApp/titleshare_host/radio.c asks of libctru, for Tests/radio_test.c on a PC: the test is the service.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int32_t Result;
typedef uint32_t Handle;
typedef struct fake_thread* Thread;

#define R_SUCCEEDED(r) ((r) >= 0)
#define R_FAILED(r) ((r) < 0)
#define U64_MAX UINT64_MAX
#define CUR_THREAD_HANDLE 0xFFFF8000u

typedef struct { u32 BindNodeID; Handle event; bool spectator; } udsBindContext;
typedef struct { u32 status; u16 cur_NetworkNodeID; u8 total_nodes; u8 max_nodes; u16 node_bitmask; } udsConnectionStatus;
typedef enum { NDM_EXCLUSIVE_STATE_NONE = 0, NDM_EXCLUSIVE_STATE_INFRASTRUCTURE = 1, NDM_EXCLUSIVE_STATE_LOCAL_COMMUNICATIONS = 2 } ndmExclusiveState;
typedef struct { u8 network_state; } fake_shared_config;
extern fake_shared_config g_shared_config;
#define OS_SharedConfig (&g_shared_config)

Result udsInit(size_t shared_mem, const char* username);
void udsExit(void);
Result udsGetConnectionStatus(udsConnectionStatus* out);
Result udsDestroyNetwork(void);
Result udsDisconnectNetwork(void);
Result udsUnbind(udsBindContext* ctx);
Result ndmuInit(void);
void ndmuExit(void);
Result NDMU_GetExclusiveState(ndmExclusiveState* out);
u8 osGetWifiStrength(void);
u64 osGetTime(void);
void svcSleepThread(int64_t ns);
Result svcGetThreadPriority(s32* out, Handle thread);
Thread threadCreate(void (*entry)(void*), void* arg, size_t stack, int prio, int core, bool detached);
Result threadJoin(Thread thread, u64 timeout_ns);
void threadFree(Thread thread);
