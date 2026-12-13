// What the app's receiver.c uses in writer_fn / parker_fn beyond the original module's test stubs (share/tests/shim/3ds.h): the destination of a title, AM's deletes,
// the CIA id check, the result-code macros. Nothing here decides anything the test looks at: every title goes to the SD, the CIA ids always match.
#pragma once
typedef int FS_MediaType;
enum { MEDIATYPE_SD = 1 };
static inline FS_MediaType ts_title_dest(uint64_t tid) { (void) tid; return MEDIATYPE_SD; }
static inline Result AM_DeleteTitle(FS_MediaType m, u64 t) { (void) m; (void) t; return 0; }
static inline Result AM_DeleteTicket(u64 t) { (void) t; return 0; }
static inline Result AM_DeletePendingTitle(FS_MediaType m, u64 t) { (void) m; (void) t; return 0; }
enum { CIA_TID_MATCH = 0, CIA_TID_MORE = 1, CIA_TID_OTHER = 2 };
static inline int cia_tid_check(const uint8_t* b, size_t n, size_t cap, uint64_t tid, uint64_t* tik, uint64_t* tmd) { (void) b; (void) n; (void) cap; *tik = *tmd = tid; return CIA_TID_MATCH; }
#ifndef R_MODULE
#define R_MODULE(r) (((r) >> 10) & 0xFF)
#endif
#ifndef RM_AM
#define RM_AM 19
#endif
