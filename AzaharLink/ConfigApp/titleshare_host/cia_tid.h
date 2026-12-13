// (3DS Link, 2026-12-04) Whether the CIA a receiver of Titles Delivery is given is the title the offer announced. The ids of an offer come from the
// sender over the air and every guard of the receiver judges them (recv_filter.h: never a title of the NAND, never a Download Play child, never 3DS Link
// itself; the module's ts_title_dest), but AM installs the title the CIA's own ticket and TMD name. The module's installing thread (receiver.c writer_fn)
// asks this before the first byte of a title goes to AM: the two ids must both be the announced one, or nothing of that CIA reaches AM (and the id it
// names instead is never deleted: it may be a title the user has). The sender checks the same on its side (ciastream.c: "title ID del TMD diverso").
// Plain C, no system call: Tests/settings_test/dlp_guest_store_test.cpp tries it on a PC against the sender's own CIA (cia_front_build).
//
// The CIA: a header (its size, le32 at 0; the certificates' size at 8, the ticket's at 0xC, the TMD's at 0x10), then the certificates, the ticket and the
// TMD, each at a 64-byte boundary. A signed block starts with its signature type (be32); the ticket's title id is 0x9C after its signature, the TMD's
// 0x4C after its signature aligned to 64 bytes (the header of the TMD). The sender's CIA: 0x2020 + 0xA00 + 0x350, RSA-2048 signatures: the TMD's id
// ends at byte 0x2F54.
#ifndef AZL_CIA_TID_H
#define AZL_CIA_TID_H

#include <stddef.h>
#include <stdint.h>

#define CIA_TID_MORE 0     // the bytes so far do not reach the TMD's title id: wait for more (nothing to AM yet)
#define CIA_TID_MATCH 1    // the ticket and the TMD both name the announced title
#define CIA_TID_OTHER (-1) // the ticket or the TMD names another title
#define CIA_TID_BAD (-2)   // not a CIA this can read: a signature type it does not know, a ticket or TMD too short, the ids beyond `limit`

static inline uint32_t cia_tid_le32(const uint8_t* p) {
    return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

static inline uint32_t cia_tid_be32(const uint8_t* p) {
    return ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | (uint32_t) p[3];
}

static inline uint64_t cia_tid_be64(const uint8_t* p) {
    return ((uint64_t) cia_tid_be32(p) << 32) | cia_tid_be32(p + 4);
}

static inline uint64_t cia_tid_align64(uint64_t x) {
    return (x + 0x3Full) & ~0x3Full;
}

// The size of a signature with its padding (the same table as cia_front.c's sig_block_size), 0 for a type that is not known.
static inline uint64_t cia_tid_sig_size(uint32_t type) {
    switch(type) {
        case 0x10000:
        case 0x10003:
            return 4 + 0x200 + 0x3C;
        case 0x10001:
        case 0x10004:
            return 4 + 0x100 + 0x3C;
        case 0x10002:
        case 0x10005:
            return 4 + 0x3C + 0x40;
        default:
            return 0;
    }
}

// `d` is the beginning of the CIA (`len` bytes of it), `limit` the most bytes the caller can hold before it must write (the answer is CIA_TID_BAD when the
// ids lie beyond it: the caller could never see them), `tid` the announced title. The ids read are given in *tikTid and *tmdTid (each may be NULL; 0
// until read).
static inline int cia_tid_check(const uint8_t* d, size_t len, size_t limit, uint64_t tid, uint64_t* tikTid, uint64_t* tmdTid) {
    if(tikTid != NULL) {
        *tikTid = 0;
    }
    if(tmdTid != NULL) {
        *tmdTid = 0;
    }
    if(limit < 0x20) {
        return CIA_TID_BAD;
    }
    if(len < 0x20) {
        return CIA_TID_MORE;
    }
    const uint64_t hdrSize = cia_tid_le32(d), certSize = cia_tid_le32(d + 0x08), tikSize = cia_tid_le32(d + 0x0C), tmdSize = cia_tid_le32(d + 0x10);
    if(hdrSize < 0x20) {
        return CIA_TID_BAD;
    }
    const uint64_t offTik = cia_tid_align64(hdrSize) + cia_tid_align64(certSize);
    const uint64_t offTmd = offTik + cia_tid_align64(tikSize);
    // the ticket: its signature type, then its title id
    if(offTik + 4 > limit) {
        return CIA_TID_BAD;
    }
    if(offTik + 4 > len) {
        return CIA_TID_MORE;
    }
    const uint64_t sigTik = cia_tid_sig_size(cia_tid_be32(d + offTik));
    if(sigTik == 0 || sigTik + 0x9C + 8 > tikSize) {
        return CIA_TID_BAD;
    }
    const uint64_t atTik = offTik + sigTik + 0x9C;
    // the TMD: its signature type, then the title id of its header
    if(offTmd + 4 > limit) {
        return CIA_TID_BAD;
    }
    if(offTmd + 4 > len) {
        return CIA_TID_MORE;
    }
    const uint64_t sigTmd = cia_tid_sig_size(cia_tid_be32(d + offTmd));
    if(sigTmd == 0 || cia_tid_align64(sigTmd) + 0x4C + 8 > tmdSize) {
        return CIA_TID_BAD;
    }
    const uint64_t atTmd = offTmd + cia_tid_align64(sigTmd) + 0x4C;
    if(atTmd + 8 > limit) {
        return CIA_TID_BAD;
    }
    if(atTmd + 8 > len) {
        return CIA_TID_MORE;
    }
    const uint64_t a = cia_tid_be64(d + atTik), b = cia_tid_be64(d + atTmd);
    if(tikTid != NULL) {
        *tikTid = a;
    }
    if(tmdTid != NULL) {
        *tmdTid = b;
    }
    return a == tid && b == tid ? CIA_TID_MATCH : CIA_TID_OTHER;
}

#endif
