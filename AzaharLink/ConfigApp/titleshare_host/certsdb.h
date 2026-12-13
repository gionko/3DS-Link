// The system's certificate database (/dbs/certs.db) read as what it is: a DIFF container (a DISA/DIFF file with an IVFC hash tree on a DPFS
// "double buffer": every 512-byte block of its data exists in two copies and the maps say which one is the valid one). The old code took
// the file as flat bytes and looked for the certificates in it; on a console whose database was rewritten in place (the Old 3DS) a
// certificate lies half in one copy and half in the other, so the bytes of the file are not the certificate. Here every byte is read
// through the maps, and the three certificates of the retail chain are chosen by their issuer and name, not by where they are.
//
// Plain C99, no allocation, no system call: Tests/certsdb_test.c runs it on the PC against containers made by Tests/certsdb_fixtures.py (the
// layouts of a New and of an Old console, truncated and corrupt ones) with the sanitizers. Every access to the file is checked.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define CERTSDB_CHAIN_SIZE 0xA00u // Root-CA00000003 (0x400) + XS0000000c (0x300) + the title's CP certificate (0x300), the order of a CIA

typedef enum {
    CERTSDB_OK = 0,
    CERTSDB_E_ARG,
    CERTSDB_E_NOT_DIFF,   // too short for a header, or another magic (DISA included)
    CERTSDB_E_HEADER,     // a table or the partition is outside the file
    CERTSDB_E_DIFI,       // the DIFI/IVFC/DPFS descriptor is not valid
    CERTSDB_E_DPFS,       // a DPFS level is outside the partition, or its maps are too short
    CERTSDB_E_IVFC4,      // IVFC level 4 is out of measure
    CERTSDB_E_CERT_HDR,   // the "CERT" header is not valid
    CERTSDB_E_CERT_ENTRY, // an entry is not valid before the three certificates were found
    CERTSDB_E_MISSING_CA,
    CERTSDB_E_MISSING_XS,
    CERTSDB_E_MISSING_CP,
    CERTSDB_E_CERT_SIZE,  // a certificate has an unexpected size
    CERTSDB_E_AMBIGUOUS,  // two entries with the same issuer and name and different bytes, and no SHA-256 to tell which one is right
    CERTSDB_E_CHAIN_HASH  // the chain is not the one whose SHA-256 is expected
} certsdb_err;

typedef struct {
    uint32_t file_size;
    uint32_t active_table; // 0 or 1: which of the two descriptors the header says is the valid one
    uint32_t selector;     // the DPFS level 1 map copy in use
    uint32_t used_size;    // the bytes of entries the "CERT" header says are used
    uint32_t entries;      // entries read up to the end (or the first bad one, once the three were found)
    uint32_t dup_same;     // repeated entries of the three certificates, with the same bytes
    uint32_t dup_diff;     // repeated entries, with other bytes
    uint32_t pos_ca, pos_xs, pos_cp; // where each one starts, in the container's data (level 4)
    uint32_t len_ca, len_xs, len_cp; // and how long it is (0: not found)
    int truncated_scan;    // the scan stopped on a bad entry after the three were found
    uint8_t chain_sha[32]; // the SHA-256 of the chain made (set once it was made)
} certsdb_info;

const char* certsdb_strerror(certsdb_err e);

// Makes the chain of a CIA from certs.db: the certificates "Root"/CA00000003, "Root-CA00000003"/XS0000000c and "Root-CA00000003"/cp_name
// (what the title's TMD says it is signed by: CP0000000b), each read through the container's maps. expect_sha: when it is not NULL the chain
// must have that SHA-256 (else CERTSDB_E_CHAIN_HASH); NULL accepts any chain, but an ambiguity (the same name twice with different bytes) is
// then an error. On every error out is zero. info may be NULL.
certsdb_err certsdb_chain(const uint8_t* db, size_t size, const char* cp_name, const uint8_t* expect_sha, uint8_t out[CERTSDB_CHAIN_SIZE],
                          certsdb_info* info);

// The same for the app: for CP0000000b (every retail title) the chain must be the retail one, SHA-256 c72e1ca5...10e635, which is what the
// receiver's AM and Process9 accept; another CP name has no known chain and is accepted as read. Never a chain that is not that one.
certsdb_err certsdb_retail_chain(const uint8_t* db, size_t size, const char* cp_name, uint8_t out[CERTSDB_CHAIN_SIZE], certsdb_info* info);

// One line for the logs: what was read (the container, the three certificates by name and size, the chain's SHA-256) or why not.
void certsdb_describe(const certsdb_info* info, certsdb_err r, const char* cp_name, char* out, size_t out_size);
