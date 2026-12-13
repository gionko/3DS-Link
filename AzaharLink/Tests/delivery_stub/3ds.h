// What ConfigApp/titleshare_host/delivery.c (and the module's headers it includes) asks of libctru, for Tests/delivery_log_test.c on a PC. Nothing
// here talks to a console: the calls the test does not reach answer "failed", or nothing.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
typedef int32_t Result;
typedef uint32_t Handle;
typedef struct delivery_stub_thread* Thread;
typedef int LightLock;

#define R_SUCCEEDED(r) ((r) >= 0)
#define R_FAILED(r) ((r) < 0)
#define U64_MAX UINT64_MAX
#define CUR_THREAD_HANDLE 0xFFFF8000u
#define SYSCLOCK_ARM11 268111856ull

typedef enum { MEDIATYPE_NAND = 0, MEDIATYPE_SD = 1, MEDIATYPE_GAME_CARD = 2 } FS_MediaType;
typedef struct { u64 titleID; u64 size; u16 version; u8 unk[6]; } AM_TitleEntry;
typedef struct { u32 BindNodeID; Handle event; bool spectator; } udsBindContext;
typedef struct { u8 bytes[0x400]; } udsNetworkScanInfo; // (the bridge only copies it and hands it on)
typedef struct { u8 bytes[0x28]; } udsNodeInfo;

static inline void LightLock_Init(LightLock* lock) { *lock = 0; }
static inline void LightLock_Lock(LightLock* lock) { (void) lock; }
static inline void LightLock_Unlock(LightLock* lock) { (void) lock; }

static inline u64 svcGetSystemTick(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64) ts.tv_sec * SYSCLOCK_ARM11 + (u64) ts.tv_nsec * SYSCLOCK_ARM11 / 1000000000ull;
}

static inline void svcSleepThread(s64 ns) { (void) ns; }
static inline Result svcGetThreadPriority(s32* out, Handle thread) { (void) thread; *out = 0x30; return 0; }
static inline Thread threadCreate(void (*entry)(void*), void* arg, size_t stack, int prio, int core, bool detached) {
    (void) entry; (void) arg; (void) stack; (void) prio; (void) core; (void) detached;
    return NULL; // (the search for rooms is not part of the test: its thread is never made)
}
static inline Result threadJoin(Thread thread, u64 timeout_ns) { (void) thread; (void) timeout_ns; return 0; }
static inline void threadFree(Thread thread) { (void) thread; }

static inline Result AM_GetTitleInfo(FS_MediaType media, u32 count, u64* ids, AM_TitleEntry* out) { (void) media; (void) count; (void) ids; (void) out; return -1; }
static inline bool aptMainLoop(void) { return true; }
static inline Result udsGetChannel(u8* channel) { *channel = 0; return -1; }
static inline Result udsGetNodeInformation(u16 node, udsNodeInfo* out) { (void) node; (void) out; return -1; }
static inline Result udsGetNodeInfoUsername(const udsNodeInfo* info, char* out) { (void) info; (void) out; return -1; }
