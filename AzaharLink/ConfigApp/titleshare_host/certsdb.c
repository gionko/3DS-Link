#include "certsdb.h"

#include <stdio.h>
#include <string.h>

#include "sha256.h"

static uint32_t le32(const uint8_t* p) {
    return (uint32_t) p[0] | ((uint32_t) p[1] << 8) | ((uint32_t) p[2] << 16) | ((uint32_t) p[3] << 24);
}

static uint64_t le64(const uint8_t* p) {
    return (uint64_t) le32(p) | ((uint64_t) le32(p + 4) << 32);
}

static uint32_t be32(const uint8_t* p) {
    return ((uint32_t) p[0] << 24) | ((uint32_t) p[1] << 16) | ((uint32_t) p[2] << 8) | (uint32_t) p[3];
}

// Is [off, off+len) inside [0, total)? Without a sum that can overflow.
static int fits(uint64_t off, uint64_t len, uint64_t total) {
    return off <= total && len <= total - off;
}

const char* certsdb_strerror(certsdb_err e) {
    switch(e) {
        case CERTSDB_OK: return "ok";
        case CERTSDB_E_ARG: return "bad argument";
        case CERTSDB_E_NOT_DIFF: return "not a DIFF container";
        case CERTSDB_E_HEADER: return "bad DIFF header";
        case CERTSDB_E_DIFI: return "bad DIFI/IVFC/DPFS descriptor";
        case CERTSDB_E_DPFS: return "bad DPFS levels";
        case CERTSDB_E_IVFC4: return "bad IVFC level 4";
        case CERTSDB_E_CERT_HDR: return "bad CERT header";
        case CERTSDB_E_CERT_ENTRY: return "bad certificate entry";
        case CERTSDB_E_MISSING_CA: return "Root-CA00000003 not found";
        case CERTSDB_E_MISSING_XS: return "XS0000000c not found";
        case CERTSDB_E_MISSING_CP: return "CP certificate not found";
        case CERTSDB_E_CERT_SIZE: return "unexpected certificate size";
        case CERTSDB_E_AMBIGUOUS: return "ambiguous duplicate certificate";
        case CERTSDB_E_CHAIN_HASH: return "not the retail chain";
    }
    return "unknown error";
}

typedef struct {
    uint64_t off, size;
    uint32_t log2;
} level;

typedef struct {
    const uint8_t* db;
    size_t size;
    uint32_t active_table;
    uint64_t part_off, part_size;
    uint8_t ext_l4, selector;
    uint64_t ext_l4_off;
    level ivfc[4];
    level dpfs[3];
} view;

static void read_level(level* l, const uint8_t* p) {
    l->off = le64(p);
    l->size = le64(p + 8);
    l->log2 = le32(p + 16);
}

static certsdb_err view_open(view* v, const uint8_t* db, size_t size) {
    static const uint8_t diffMagic[8] = {'D', 'I', 'F', 'F', 0, 0, 3, 0};
    static const uint8_t difiMagic[8] = {'D', 'I', 'F', 'I', 0, 0, 1, 0};
    static const uint8_t ivfcMagic[8] = {'I', 'V', 'F', 'C', 0, 0, 2, 0};
    static const uint8_t dpfsMagic[8] = {'D', 'P', 'F', 'S', 0, 0, 1, 0};

    memset(v, 0, sizeof(*v));
    v->db = db;
    v->size = size;

    if(size < 0x200 || memcmp(db + 0x100, diffMagic, 8) != 0) {
        return CERTSDB_E_NOT_DIFF;
    }

    uint64_t table1 = le64(db + 0x108);
    uint64_t table0 = le64(db + 0x110);
    v->part_off = le64(db + 0x120);
    v->part_size = le64(db + 0x128);
    v->active_table = le32(db + 0x130);
    uint64_t tableOff = v->active_table != 0 ? table1 : table0;

    if(!fits(tableOff, 0x44, size) || !fits(v->part_off, v->part_size, size)) {
        return CERTSDB_E_HEADER;
    }

    const uint8_t* difi = db + tableOff;
    uint64_t avail = (uint64_t) size - tableOff;
    if(memcmp(difi, difiMagic, 8) != 0) {
        return CERTSDB_E_DIFI;
    }

    uint64_t offIvfc = le64(difi + 0x08);
    uint64_t offDpfs = le64(difi + 0x18);
    v->ext_l4 = difi[0x38];
    v->selector = difi[0x39];
    v->ext_l4_off = le64(difi + 0x3C);

    if(!fits(offIvfc, 0x10 + 4 * 0x18, avail) || !fits(offDpfs, 0x08 + 3 * 0x18, avail)) {
        return CERTSDB_E_DIFI;
    }
    if(memcmp(difi + offIvfc, ivfcMagic, 8) != 0 || memcmp(difi + offDpfs, dpfsMagic, 8) != 0) {
        return CERTSDB_E_DIFI;
    }
    for(int i = 0; i < 4; i++) {
        read_level(&v->ivfc[i], difi + offIvfc + 0x10 + 0x18 * (size_t) i);
    }
    for(int i = 0; i < 3; i++) {
        read_level(&v->dpfs[i], difi + offDpfs + 0x08 + 0x18 * (size_t) i);
    }

    // DPFS: all three levels have two consecutive copies inside the partition.
    for(int i = 0; i < 3; i++) {
        const level* l = &v->dpfs[i];
        if(l->size == 0 || l->size > v->part_size / 2 || !fits(l->off, 2 * l->size, v->part_size)) {
            return CERTSDB_E_DPFS;
        }
    }
    // Level 1's block size is not used (the selector picks its copy). Levels 2 and 3: sensible blocks.
    if(v->dpfs[1].log2 < 2 || v->dpfs[1].log2 > 20 || v->dpfs[2].log2 < 2 || v->dpfs[2].log2 > 20) {
        return CERTSDB_E_DPFS;
    }

    if(v->ext_l4 != 0) {
        if(!fits(v->ext_l4_off, v->ivfc[3].size, v->part_size)) {
            return CERTSDB_E_IVFC4;
        }
    } else if(!fits(v->ivfc[3].off, v->ivfc[3].size, v->dpfs[2].size)) {
        return CERTSDB_E_IVFC4;
    }

    return CERTSDB_OK;
}

// Bit b of the map that starts at "map", mapSize bytes long. -1 if its word is outside the map.
static int map_bit(const uint8_t* map, uint64_t mapSize, uint64_t b) {
    uint64_t wo = (b >> 5) * 4;
    if(!fits(wo, 4, mapSize)) {
        return -1;
    }
    return (int) ((le32(map + wo) >> (31u - (uint32_t) (b & 31))) & 1u);
}

// The copy (0/1) a block "idx" of level 3 is read from.
static int l3_copy(const view* v, uint64_t idx) {
    const uint8_t* part = v->db + v->part_off;
    const level* l1 = &v->dpfs[0];
    const level* l2 = &v->dpfs[1];

    uint64_t wo = (idx >> 5) * 4; // the word of level 2 that holds the bit
    if(!fits(wo, 4, l2->size)) {
        return -1;
    }
    uint64_t l2block = wo >> l2->log2;

    const uint8_t* map1 = part + l1->off + (v->selector != 0 ? l1->size : 0);
    int c2 = map_bit(map1, l1->size, l2block);
    if(c2 < 0) {
        return -1;
    }

    const uint8_t* map2 = part + l2->off + (c2 ? l2->size : 0);
    return map_bit(map2, l2->size, idx);
}

// Bytes of DPFS level 3's virtual space (every block from the copy that is valid).
static certsdb_err virt_read(const view* v, uint64_t voff, void* dst, size_t len) {
    const level* l3 = &v->dpfs[2];
    if(!fits(voff, len, l3->size)) {
        return CERTSDB_E_DPFS;
    }
    uint8_t* out = (uint8_t*) dst;
    uint64_t bs = (uint64_t) 1 << l3->log2;
    const uint8_t* base = v->db + v->part_off + l3->off;

    while(len > 0) {
        uint64_t idx = voff >> l3->log2;
        int c = l3_copy(v, idx);
        if(c < 0) {
            return CERTSDB_E_DPFS;
        }
        uint64_t room = bs - (voff & (bs - 1));
        size_t n = (uint64_t) len < room ? len : (size_t) room;
        memcpy(out, base + (c ? l3->size : 0) + voff, n);
        out += n;
        voff += n;
        len -= n;
    }
    return CERTSDB_OK;
}

// Bytes of IVFC level 4, the data (inside the container or outside it).
static certsdb_err l4_read(const view* v, uint64_t off, void* dst, size_t len) {
    if(!fits(off, len, v->ivfc[3].size)) {
        return CERTSDB_E_IVFC4;
    }
    if(v->ext_l4 != 0) {
        memcpy(dst, v->db + v->part_off + v->ext_l4_off + off, len);
        return CERTSDB_OK;
    }
    return virt_read(v, v->ivfc[3].off + off, dst, len);
}

static certsdb_err cert_header(const view* v, uint32_t* used) {
    uint8_t h[0x10];
    certsdb_err r = l4_read(v, 0, h, sizeof(h));
    if(r != CERTSDB_OK) {
        return r == CERTSDB_E_IVFC4 ? CERTSDB_E_CERT_HDR : r;
    }
    if(memcmp(h, "CERT", 4) != 0 || be32(h + 4) != 0) {
        return CERTSDB_E_CERT_HDR;
    }
    uint32_t u = le32(h + 8);
    if(v->ivfc[3].size > 0xFFFFFFFFu || !fits(0x10, u, v->ivfc[3].size)) {
        return CERTSDB_E_CERT_HDR;
    }
    *used = u;
    return CERTSDB_OK;
}

static uint32_t sig_block(uint32_t t) {
    switch(t) {
        case 0x10000:
        case 0x10003: return 0x240;
        case 0x10001:
        case 0x10004: return 0x140;
        case 0x10002:
        case 0x10005: return 0x80;
        default: return 0;
    }
}

static uint32_t body_size(uint32_t keyType) {
    switch(keyType) {
        case 0: return 0x2C0;
        case 1: return 0x1C0;
        case 2: return 0x100;
        default: return 0;
    }
}

typedef struct {
    uint32_t pos;   // where the entry starts in level 4
    uint32_t total; // its size
    char issuer[0x41];
    char name[0x41];
} entry;

// Reads the entry that starts at *pos (the first at 0x10) and moves *pos after it. end = 0x10 + used.
static certsdb_err next_entry(const view* v, uint32_t end, uint32_t* pos, entry* e) {
    uint32_t p = *pos;
    uint8_t b[4];
    uint8_t body[0x84]; // issuer[0x40] + key type[4] + name[0x40]
    certsdb_err r;

    if(!fits(p, 4, end)) {
        return CERTSDB_E_CERT_ENTRY;
    }
    r = l4_read(v, p, b, 4);
    if(r != CERTSDB_OK) {
        return r;
    }
    uint32_t sig = sig_block(be32(b));
    if(sig == 0 || !fits((uint64_t) p + sig, sizeof(body), end)) {
        return CERTSDB_E_CERT_ENTRY;
    }
    r = l4_read(v, (uint64_t) p + sig, body, sizeof(body));
    if(r != CERTSDB_OK) {
        return r;
    }
    uint32_t bs = body_size(be32(body + 0x40));
    if(bs == 0 || !fits(p, (uint64_t) sig + bs, end)) {
        return CERTSDB_E_CERT_ENTRY;
    }
    e->pos = p;
    e->total = sig + bs;
    memcpy(e->issuer, body, 0x40);
    e->issuer[0x40] = 0;
    memcpy(e->name, body + 0x44, 0x40);
    e->name[0x40] = 0;
    *pos = p + e->total; // total >= 0x180: the scan always moves on
    return CERTSDB_OK;
}

// Are two entries the same bytes? Compared piece by piece (no big buffer).
static certsdb_err same_bytes(const view* v, uint32_t a, uint32_t b, uint32_t len, int* same) {
    uint8_t x[64], y[64];
    *same = 1;
    while(len > 0) {
        uint32_t n = len < sizeof(x) ? len : (uint32_t) sizeof(x);
        certsdb_err r = l4_read(v, a, x, n);
        if(r == CERTSDB_OK) {
            r = l4_read(v, b, y, n);
        }
        if(r != CERTSDB_OK) {
            return r;
        }
        if(memcmp(x, y, n) != 0) {
            *same = 0;
            return CERTSDB_OK;
        }
        a += n;
        b += n;
        len -= n;
    }
    return CERTSDB_OK;
}

certsdb_err certsdb_chain(const uint8_t* db, size_t size, const char* cp_name, const uint8_t* expect_sha, uint8_t out[CERTSDB_CHAIN_SIZE],
                          certsdb_info* info) {
    static const uint32_t wantSize[3] = {0x400, 0x300, 0x300};
    static const uint32_t outOff[3] = {0x000, 0x400, 0x700};
    certsdb_info local;
    view v;
    if(info == NULL) {
        info = &local;
    }
    memset(info, 0, sizeof(*info));
    if(out != NULL) {
        memset(out, 0, CERTSDB_CHAIN_SIZE); // with any error out stays zero
    }
    if(out == NULL || db == NULL || cp_name == NULL || strlen(cp_name) == 0 || strlen(cp_name) > 0x3F) {
        return CERTSDB_E_ARG;
    }

    certsdb_err r = view_open(&v, db, size);
    if(r != CERTSDB_OK) {
        return r;
    }
    info->file_size = size > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t) size;
    info->active_table = v.active_table;
    info->selector = v.selector;
    uint32_t used;
    r = cert_header(&v, &used);
    if(r != CERTSDB_OK) {
        return r;
    }
    info->used_size = used;

    const char* issuer[3] = {"Root", "Root-CA00000003", "Root-CA00000003"};
    const char* name[3] = {"CA00000003", "XS0000000c", cp_name};
    uint32_t at[3] = {0, 0, 0}, len[3] = {0, 0, 0};
    uint32_t end = 0x10 + used, pos = 0x10;

    while(pos < end) {
        entry e;
        r = next_entry(&v, end, &pos, &e);
        if(r != CERTSDB_OK) {
            if(r == CERTSDB_E_CERT_ENTRY && len[0] && len[1] && len[2]) {
                info->truncated_scan = 1;
                break;
            }
            return r;
        }
        info->entries++;
        for(int i = 0; i < 3; i++) {
            if(strcmp(e.issuer, issuer[i]) != 0 || strcmp(e.name, name[i]) != 0) {
                continue;
            }
            if(len[i] == 0) {
                at[i] = e.pos;
                len[i] = e.total;
            } else {
                int same = 0;
                if(len[i] == e.total) {
                    r = same_bytes(&v, at[i], e.pos, e.total, &same);
                    if(r != CERTSDB_OK) {
                        return r;
                    }
                }
                if(same) {
                    info->dup_same++;
                } else {
                    info->dup_diff++;
                }
            }
        }
    }

    info->pos_ca = at[0];
    info->pos_xs = at[1];
    info->pos_cp = at[2];
    info->len_ca = len[0];
    info->len_xs = len[1];
    info->len_cp = len[2];
    if(len[0] == 0) {
        return CERTSDB_E_MISSING_CA;
    }
    if(len[1] == 0) {
        return CERTSDB_E_MISSING_XS;
    }
    if(len[2] == 0) {
        return CERTSDB_E_MISSING_CP;
    }
    if(info->dup_diff != 0 && expect_sha == NULL) {
        return CERTSDB_E_AMBIGUOUS; // with no SHA-256 expected there is no way to know which of the two is right
    }
    // all the sizes first, then the copies: with an error out stays zero
    for(int i = 0; i < 3; i++) {
        if(len[i] != wantSize[i]) {
            return CERTSDB_E_CERT_SIZE;
        }
    }
    for(int i = 0; i < 3; i++) {
        r = l4_read(&v, at[i], out + outOff[i], len[i]);
        if(r != CERTSDB_OK) {
            memset(out, 0, CERTSDB_CHAIN_SIZE);
            return r;
        }
    }
    sha256(out, CERTSDB_CHAIN_SIZE, info->chain_sha);
    if(expect_sha != NULL && memcmp(info->chain_sha, expect_sha, 32) != 0) {
        memset(out, 0, CERTSDB_CHAIN_SIZE);
        return CERTSDB_E_CHAIN_HASH;
    }
    return CERTSDB_OK;
}

// SHA-256 of the retail chain every retail CIA carries: Root-CA00000003 + XS0000000c + CP0000000b.
static const uint8_t kRetailChainSha[32] = {0xc7, 0x2e, 0x1c, 0xa5, 0x61, 0xdc, 0x9b, 0xc8, 0x05, 0x58, 0x58, 0x9c, 0x63, 0x08, 0x1c, 0x8a,
                                            0x10, 0x78, 0xdf, 0x42, 0x99, 0x80, 0x3a, 0x68, 0x58, 0xf0, 0x41, 0xf9, 0xcb, 0x10, 0xe6, 0x35};

certsdb_err certsdb_retail_chain(const uint8_t* db, size_t size, const char* cp_name, uint8_t out[CERTSDB_CHAIN_SIZE], certsdb_info* info) {
    int retail = cp_name != NULL && strcmp(cp_name, "CP0000000b") == 0;
    return certsdb_chain(db, size, cp_name, retail ? kRetailChainSha : NULL, out, info);
}

static const char* found(uint32_t len, uint32_t want) {
    return len == 0 ? "MISSING" : (len == want ? (want == 0x400 ? "0x400 found" : "0x300 found") : "found, wrong size");
}

void certsdb_describe(const certsdb_info* info, certsdb_err r, const char* cp_name, char* out, size_t out_size) {
    if(out == NULL || out_size == 0) {
        return;
    }
    if(info == NULL) {
        snprintf(out, out_size, "certs.db: %s", certsdb_strerror(r));
        return;
    }
    char sha[9] = "-";
    if(info->chain_sha[0] || info->chain_sha[1] || info->chain_sha[2] || info->chain_sha[3]) {
        snprintf(sha, sizeof(sha), "%02x%02x%02x%02x", info->chain_sha[0], info->chain_sha[1], info->chain_sha[2], info->chain_sha[3]);
    }
    char verdict[64];
    if(r == CERTSDB_OK) {
        snprintf(verdict, sizeof(verdict), "chain ok");
    } else {
        snprintf(verdict, sizeof(verdict), "FAILED: %s", certsdb_strerror(r));
    }
    snprintf(out, out_size, "certs.db: %s | %u bytes, DIFF table %u selector %u, CERT used 0x%x, %u entries | Root/CA00000003 %s, XS0000000c %s, %s %s%s | chain sha %s",
             verdict, (unsigned) info->file_size, (unsigned) info->active_table, (unsigned) info->selector, (unsigned) info->used_size,
             (unsigned) info->entries, found(info->len_ca, 0x400), found(info->len_xs, 0x300), cp_name != NULL ? cp_name : "CP?",
             found(info->len_cp, 0x300), info->dup_same || info->dup_diff ? " (repeated entries)" : "", sha);
}
