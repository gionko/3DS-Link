// certsdb_test: the reader of the system's certs.db (ConfigApp/titleshare_host/certsdb.c) against the containers Tests/certsdb_fixtures.py makes:
// a New console's layout, an Old console's (a certificate half in each copy of the double buffer, the other copies holding an older state of the
// file), every layout of the copies, the geometries a container may have, and broken ones; then every length of a truncated file and every bit
// flipped, with the sanitizers: whatever the file is, the answer is either an error or EXACTLY the chain that was put in.
//   certsdb_test <folder of the fixtures> [<a real certs.db> <the real chain of a CIA (0xA00 bytes)>]
//   certsdb_test --real <a certs.db> <the real chain>          (only the real pair)
// The real pair is optional (the files are not in the repository): when it is given the retail chain is asked for as the app does.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "certsdb.h"
#include "cia_front.h"
#include "sha256.h"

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

static uint8_t* slurp(const char* path, size_t* n) {
    FILE* f = fopen(path, "rb");
    if(f == NULL) {
        printf("cannot open %s\n", path);
        exit(2);
    }
    fseek(f, 0, SEEK_END);
    long l = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t* b = malloc(l > 0 ? (size_t) l : 1);
    if(b == NULL || fread(b, 1, (size_t) l, f) != (size_t) l) {
        printf("cannot read %s\n", path);
        exit(2);
    }
    fclose(f);
    *n = (size_t) l;
    return b;
}

static void unhex(const char* s, uint8_t* out, size_t n) {
    for(size_t i = 0; i < n; i++) {
        unsigned v = 0;
        sscanf(s + 2 * i, "%2x", &v);
        out[i] = (uint8_t) v;
    }
}

static const char* errname(certsdb_err e) {
    static const char* names[] = {"OK", "ARG", "NOT_DIFF", "HEADER", "DIFI", "DPFS", "IVFC4", "CERT_HDR", "CERT_ENTRY", "MISSING_CA", "MISSING_XS", "MISSING_CP",
                                  "CERT_SIZE", "AMBIGUOUS", "CHAIN_HASH"};
    return (unsigned) e < sizeof(names) / sizeof(names[0]) ? names[e] : "?";
}

static int all_zero(const uint8_t* p, size_t n) {
    for(size_t i = 0; i < n; i++) {
        if(p[i]) {
            return 0;
        }
    }
    return 1;
}

// A copy of exactly n bytes on the heap: a read past the end is the sanitizer's to see.
static uint8_t* exact(const uint8_t* src, size_t n) {
    uint8_t* b = malloc(n > 0 ? n : 1);
    if(n > 0) {
        memcpy(b, src, n);
    }
    return b;
}

static int real_pair(const char* dbPath, const char* chainPath) {
    size_t n, cn;
    uint8_t* db = slurp(dbPath, &n);
    uint8_t* chain = slurp(chainPath, &cn);
    uint8_t out[CERTSDB_CHAIN_SIZE];
    certsdb_info info;
    certsdb_err r = certsdb_retail_chain(db, n, "CP0000000b", out, &info);
    int ok = r == CERTSDB_OK && cn == CERTSDB_CHAIN_SIZE && memcmp(out, chain, cn) == 0;
    char line[400];
    certsdb_describe(&info, r, "CP0000000b", line, sizeof(line));
    printf("real file %s: %s | %s\n", dbPath, ok ? "the retail chain" : "NOT the reference chain", line);
    free(db);
    free(chain);
    return ok;
}

int main(int argc, char** argv) {
    if(argc < 2) {
        printf("usage: certsdb_test <fixtures> [<real certs.db> <real chain>] | --real <certs.db> <chain>\n");
        return 2;
    }
    if(strcmp(argv[1], "--real") == 0 && argc == 4) {
        return real_pair(argv[2], argv[3]) ? 0 : 1;
    }
    char path[1024];
    snprintf(path, sizeof(path), "%s/cases.txt", argv[1]);
    size_t listSize;
    char* list = (char*) slurp(path, &listSize);
    list = realloc(list, listSize + 1);
    list[listSize] = 0;

    uint8_t goodSha[32] = {0};
    int cases = 0, okCases = 0, errCases = 0, legacyWrong = 0, legacyFail = 0;
    char legacyNames[512] = "";
    for(char* line = strtok(list, "\n"); line != NULL; line = strtok(NULL, "\n")) {
        char name[128], kind[16], arg[128] = "", extra[16] = "";
        if(strncmp(line, "good ", 5) == 0) {
            CHECK(strlen(line) == 5 + 64, "the line of the good chain: %s", line);
            unhex(line + 5, goodSha, 32);
            continue;
        }
        int got = sscanf(line, "%127s %15s %127s %15s", name, kind, arg, extra);
        if(got < 3) {
            CHECK(0, "bad line: %s", line);
            continue;
        }
        cases++;
        snprintf(path, sizeof(path), "%s/%s.db", argv[1], name);
        size_t n;
        uint8_t* file = slurp(path, &n);
        uint8_t* db = exact(file, n);
        free(file);
        uint8_t out[CERTSDB_CHAIN_SIZE];
        certsdb_info info;
        if(strcmp(kind, "ok") == 0) {
            uint8_t want[32], chain[CERTSDB_CHAIN_SIZE];
            unhex(arg, want, 32);
            snprintf(path, sizeof(path), "%s/%s.chain", argv[1], name);
            size_t cn;
            uint8_t* c = slurp(path, &cn);
            CHECK(cn == CERTSDB_CHAIN_SIZE, "%s: chain file of %zu bytes", name, cn);
            memcpy(chain, c, cn < sizeof(chain) ? cn : sizeof(chain));
            free(c);
            certsdb_err r = certsdb_chain(db, n, "CP0000000b", want, out, &info);
            CHECK(r == CERTSDB_OK, "%s: expected the chain, got %s", name, errname(r));
            CHECK(memcmp(out, chain, sizeof(out)) == 0, "%s: the chain is not the one put in", name);
            r = certsdb_chain(db, n, "CP0000000b", NULL, out, NULL); // with no SHA-256 expected too (no ambiguity in the good cases but dup_diff_*)
            if(strncmp(name, "dup_diff", 8) != 0) {
                CHECK(r == CERTSDB_OK && memcmp(out, chain, sizeof(out)) == 0, "%s: no SHA expected: %s", name, errname(r));
            }
            okCases++;
            // what the old code made of the same file
            uint8_t old[CIA_CERT_SIZE];
            int lr = cia_find_certs(db, n, "CP0000000b", old);
            if(lr != 0) {
                legacyFail++;
            } else if(memcmp(old, chain, sizeof(old)) != 0) {
                legacyWrong++;
                if(strlen(legacyNames) < 400) {
                    strcat(legacyNames, " ");
                    strcat(legacyNames, name);
                }
            }
        } else {
            int nosha = strcmp(extra, "nosha") == 0;
            certsdb_err r = certsdb_chain(db, n, "CP0000000b", nosha ? NULL : goodSha, out, &info);
            CHECK(strcmp(errname(r), arg) == 0, "%s: expected %s, got %s", name, arg, errname(r));
            CHECK(all_zero(out, sizeof(out)), "%s: an error left bytes in out", name);
            errCases++;
        }
        free(db);
    }
    printf("%d cases (%d with a chain, %d errors); the old code (cia_find_certs) fails on %d of the chains and makes a different chain on %d%s\n", cases, okCases,
           errCases, legacyFail, legacyWrong, legacyNames);

    // The truncated file and every bit flipped: an error, or the chain that was put in. Never another chain.
    const char* sweep[] = {"old_like", "new_c1", "ext_l4"};
    for(size_t s = 0; s < sizeof(sweep) / sizeof(sweep[0]); s++) {
        snprintf(path, sizeof(path), "%s/%s.db", argv[1], sweep[s]);
        size_t n;
        uint8_t* file = slurp(path, &n);
        snprintf(path, sizeof(path), "%s/%s.chain", argv[1], sweep[s]);
        size_t cn;
        uint8_t* chain = slurp(path, &cn);
        uint8_t out[CERTSDB_CHAIN_SIZE];
        long okCount = 0, errCount = 0;
        for(size_t len = 0; len <= n; len++) {
            uint8_t* db = exact(file, len);
            certsdb_err r = certsdb_chain(db, len, "CP0000000b", goodSha, out, NULL);
            CHECK((len == n) == (r == CERTSDB_OK), "%s cut to %zu of %zu: %s", sweep[s], len, n, errname(r)); // only the whole file holds the partition
            if(r == CERTSDB_OK) {
                CHECK(memcmp(out, chain, sizeof(out)) == 0, "%s cut to %zu: another chain", sweep[s], len);
                okCount++;
            } else {
                CHECK(all_zero(out, sizeof(out)), "%s cut to %zu: an error left bytes in out", sweep[s], len);
                errCount++;
            }
            free(db);
        }
        printf("%s: every length 0..%zu: %ld gave the chain, %ld an error\n", sweep[s], n, okCount, errCount);
        // every bit
        uint8_t want[32];
        sha256(chain, cn, want);
        uint8_t* db = exact(file, n);
        okCount = errCount = 0;
        for(size_t i = 0; i < n; i++) {
            for(int b = 0; b < 8; b++) {
                db[i] ^= (uint8_t) (1u << b);
                certsdb_err r = certsdb_chain(db, n, "CP0000000b", want, out, NULL);
                if(r == CERTSDB_OK) {
                    CHECK(memcmp(out, chain, sizeof(out)) == 0, "%s bit %zu.%d: another chain", sweep[s], i, b);
                    okCount++;
                } else {
                    CHECK(all_zero(out, sizeof(out)), "%s bit %zu.%d: an error left bytes in out", sweep[s], i, b);
                    errCount++;
                }
                db[i] ^= (uint8_t) (1u << b);
            }
        }
        printf("%s: every bit of its %zu bytes flipped: %ld still gave the chain (a bit of a copy that is not read, of padding), %ld an error\n", sweep[s], n,
               okCount, errCount);
        free(db);
        free(file);
        free(chain);
    }

    // The app's call: CP0000000b must be the RETAIL chain (the SHA-256 of the real one). A made-up chain is refused, whatever the layout.
    {
        snprintf(path, sizeof(path), "%s/old_like.db", argv[1]);
        size_t n;
        uint8_t* db = slurp(path, &n);
        uint8_t out[CERTSDB_CHAIN_SIZE];
        certsdb_err r = certsdb_retail_chain(db, n, "CP0000000b", out, NULL);
        CHECK(r == CERTSDB_E_CHAIN_HASH && all_zero(out, sizeof(out)), "the retail chain asked of a made-up container: %s", errname(r));
        r = certsdb_retail_chain(db, n, "CP0000000a", out, NULL);
        CHECK(r == CERTSDB_E_MISSING_CP, "another CP name is looked up as it is: %s", errname(r));
        r = certsdb_retail_chain(db, n, NULL, out, NULL);
        CHECK(r == CERTSDB_E_ARG, "no CP name: %s", errname(r));
        r = certsdb_retail_chain(NULL, 0, "CP0000000b", out, NULL);
        CHECK(r == CERTSDB_E_ARG, "no data: %s", errname(r));
        char line[400];
        certsdb_info info;
        certsdb_chain(db, n, "CP0000000b", NULL, out, &info);
        certsdb_describe(&info, CERTSDB_OK, "CP0000000b", line, sizeof(line));
        CHECK(strstr(line, "chain ok") != NULL && strstr(line, "Root/CA00000003 0x400 found") != NULL && strstr(line, "XS0000000c 0x300 found") != NULL &&
                  strstr(line, "CP0000000b 0x300 found") != NULL,
              "the line for the log: %s", line);
        printf("log line: %s\n", line);
        certsdb_describe(&info, CERTSDB_E_CHAIN_HASH, "CP0000000b", line, sizeof(line));
        CHECK(strstr(line, "FAILED: not the retail chain") != NULL, "the line of a refusal: %s", line);
        certsdb_describe(NULL, CERTSDB_E_NOT_DIFF, "CP0000000b", line, 12); // a short buffer: cut, never past the end
        CHECK(strlen(line) < 12, "short buffer");
        free(db);
    }

    if(argc >= 4 && !real_pair(argv[2], argv[3])) {
        gFail++;
    }

    free(list);
    printf(gFail ? "certsdb_test: %d FAILURES\n" : "certsdb_test: ok\n", gFail);
    return gFail ? 1 : 0;
}
