// The Download Play child the app prepares with boot9.bin (1.1.4, analysis/piano-1.1.4-2026-11-15/specifiche/6-APP-boot9.md 9, piece APP-CORE): the pure
// part on the PC, with the app's own files built as they are (ConfigApp/source/aes_cbc.cpp, dlp_guest_logic.hpp, dlp_guest_compose.cpp) and TitleShare's
// aes, sha256, sdcrypt and the built-in values (builtin_keys.c). What it pins:
//  * AES: FIPS-197 C.1 and SP 800-38A F.2.2 decrypted, any key against aes.c's encryption, CBC carried across chunks of 16 B and 4 KB + 16;
//  * the key generator against sdcrypt.c's ncch_scramble with the real constant, and boot9.bin's two KeyX (whole and protected half; any other size refused);
//  * the whole chain on made-up children (Tests/settings_test/dlp_guest_synth.hpp: no byte of Nintendo, keys made up), streamed in chunks of 16 B, 4 KB + 16
//    and 256 KB, found in a RomFS by FindChildPackage as the console will: the output read back by a parser of this file - the length, the TMD's chain, its
//    type and hash, NoCrypto, the partition kept, the four ids and 0x160, the ExeFS and the RomFS in the clear, the certificates, the ticket's id; hidden:
//    the icon's bit off in the ExeFS and in the meta block, the two hashes made again;
//  * the refusals: a damaged content (kErrSourceHash, nothing reaches the AM sink), a wrong KeyY (kErrTitleKey before the stream: no byte of the work
//    file), every bad layout, ticket and TMD, the NCCH's methods, seed, fixed key and exheader size, a child with no icon (kErrCannotHide), kFixCrr;
//  * every result has its words;
//  * (the build 2e slot25) method 1: a made-up child whose secondary key is a made-up KeyX of "slot 0x25", found in a made-up boot.firm with false
//    candidates around it (dlp_guest_synth.hpp MakeFirm: NEVER a real key, in no test): found in the ARM9's section or in another one, not found,
//    no boot.firm, a boot.firm with a wrong hash or no "FIRM", no RomFS, 0x1E0 or .code's hash wrong; the line of the log, never the key in it;
//  * TestRealFiles: with the private files of the working tree (the child of Island Tour and boot9.bin, read where they are, never copied, never printed)
//    the app's composer makes, byte for byte, the PC's V2vis (visible: the only use of kVisible) and V2 (hidden) by their md5: P2a and P2n in the form
//    makerom gives an application of the SD card (the build 2e, analysis/piano-1.1.4-2026-11-15/home-figlio-2026-11-18/varianti). Without them - the
//    published tree - it says so loudly and is skipped.
// Built with -DDLPGUEST_TEST_VISIBLE (Tests/run.sh): the console's build refuses a visible child outright.
#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "aes_cbc.hpp"
#include "azl/dlp_title_block.hpp"
#include "azl/title_rules.hpp"
#include "dlp_guest_compose.hpp"
#include "dlp_guest_logic.hpp"
#include "dlp_guest_store.hpp"
#include "dlp_guest_synth.hpp"

extern "C" {
#include "../../ConfigApp/titleshare/common/sdcrypt.h"
#include "../../ConfigApp/titleshare_host/builtin_keys.h"
}

using namespace dlpguest;
using synth::Bytes;

static int g_failures = 0;
static int g_checks = 0;
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(cond)) {                                                                             \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                 \
        }                                                                                          \
    } while (0)
#define CHECK_EQ(a, b)                                                                                                        \
    do {                                                                                                                      \
        ++g_checks;                                                                                                           \
        const long long va_ = static_cast<long long>(a), vb_ = static_cast<long long>(b);                                     \
        if (va_ != vb_) {                                                                                                     \
            ++g_failures;                                                                                                     \
            std::fprintf(stderr, "  FAIL %s:%d: %s == %s (%lld != %lld)\n", __FILE__, __LINE__, #a, #b, va_, vb_);            \
        }                                                                                                                     \
    } while (0)

static Bytes Hex(const char* h) {
    Bytes b;
    for (; h[0] && h[1]; h += 2) {
        unsigned v = 0;
        std::sscanf(h, "%2x", &v);
        b.push_back(static_cast<u8>(v));
    }
    return b;
}

static std::string ToHex(const u8* p, std::size_t n) {
    std::string s;
    char t[3];
    for (std::size_t i = 0; i < n; ++i) {
        std::snprintf(t, sizeof(t), "%02x", p[i]);
        s += t;
    }
    return s;
}

// ---- MD5 (RFC 1321), for the md5 of the PC's oracles --------------------------------------------------------------------------------

struct Md5 {
    u32 h[4] = {0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u};
    u64 total = 0;
    u8 buf[64];
    std::size_t used = 0;
    static u32 Rol(u32 x, int c) {
        return (x << c) | (x >> (32 - c));
    }
    void Block(const u8* p) {
        static const u32 K[64] = {
            0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501, 0x698098d8, 0x8b44f7af, 0xffff5bb1,
            0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821, 0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453,
            0xd8a1e681, 0xe7d3fbc8, 0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a, 0xfffa3942,
            0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70, 0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05,
            0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665, 0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d,
            0x85845dd1, 0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391};
        static const int R[64] = {7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20, 5, 9,  14, 20,
                                  4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21};
        u32 m[16];
        for (int i = 0; i < 16; ++i) {
            m[i] = static_cast<u32>(p[4 * i]) | (static_cast<u32>(p[4 * i + 1]) << 8) | (static_cast<u32>(p[4 * i + 2]) << 16) | (static_cast<u32>(p[4 * i + 3]) << 24);
        }
        u32 a = h[0], b = h[1], c = h[2], d = h[3];
        for (int i = 0; i < 64; ++i) {
            u32 f;
            int g;
            if (i < 16) {
                f = (b & c) | (~b & d);
                g = i;
            } else if (i < 32) {
                f = (d & b) | (~d & c);
                g = (5 * i + 1) % 16;
            } else if (i < 48) {
                f = b ^ c ^ d;
                g = (3 * i + 5) % 16;
            } else {
                f = c ^ (b | ~d);
                g = (7 * i) % 16;
            }
            const u32 t = d;
            d = c;
            c = b;
            b = b + Rol(a + f + K[i] + m[g], R[i]);
            a = t;
        }
        h[0] += a;
        h[1] += b;
        h[2] += c;
        h[3] += d;
    }
    void Update(const u8* p, std::size_t n) {
        total += n;
        while (n > 0) {
            const std::size_t k = (64 - used) < n ? (64 - used) : n;
            std::memcpy(buf + used, p, k);
            used += k;
            p += k;
            n -= k;
            if (used == 64) {
                Block(buf);
                used = 0;
            }
        }
    }
    std::string Hex() {
        const u64 bits = total * 8;
        const u8 one = 0x80, zero = 0;
        Update(&one, 1);
        while (used != 56) {
            Update(&zero, 1);
        }
        u8 len[8];
        for (int i = 0; i < 8; ++i) {
            len[i] = static_cast<u8>(bits >> (8 * i));
        }
        Update(len, 8);
        u8 out[16];
        for (int i = 0; i < 4; ++i) {
            for (int j = 0; j < 4; ++j) {
                out[4 * i + j] = static_cast<u8>(h[i] >> (8 * j));
            }
        }
        return ToHex(out, 16);
    }
};

// ---- the I/O the composer is given: memory here ------------------------------------------------------------------------------------

struct Mem {
    const Bytes* data;
    u32 reads = 0;
    static bool Read(void* ctx, u64 off, u8* buf, u32 len) {
        Mem& m = *static_cast<Mem*>(ctx);
        ++m.reads;
        if (off > m.data->size() || len > m.data->size() - off) {
            return false;
        }
        std::memcpy(buf, m.data->data() + off, len);
        return true;
    }
};

struct Temp {
    Bytes bytes;
    u64 writes = 0, written = 0;
    bool in_order = true;
    static bool Write(void* ctx, u64 off, const u8* buf, u32 len) {
        Temp& t = *static_cast<Temp*>(ctx);
        t.in_order = t.in_order && off == t.bytes.size();
        if (t.bytes.size() < off + len) {
            t.bytes.resize(static_cast<std::size_t>(off + len));
        }
        std::memcpy(t.bytes.data() + off, buf, len);
        ++t.writes;
        t.written += len;
        return true;
    }
    static bool Read(void* ctx, u64 off, u8* buf, u32 len) {
        Temp& t = *static_cast<Temp*>(ctx);
        if (off > t.bytes.size() || len > t.bytes.size() - off) {
            return false;
        }
        std::memcpy(buf, t.bytes.data() + off, len);
        return true;
    }
};

struct Sink {  // the AM sink: sequential
    Bytes bytes;
    u32 calls = 0;
    bool in_order = true;
    Md5 md5;
    bool keep = true;
    static bool Write(void* ctx, u64 off, const u8* buf, u32 len) {
        Sink& s = *static_cast<Sink*>(ctx);
        ++s.calls;
        s.in_order = s.in_order && off == s.md5.total;
        s.md5.Update(buf, len);
        if (s.keep) {
            s.bytes.insert(s.bytes.end(), buf, buf + len);
        }
        return true;
    }
};

static Keys KeysOf(const synth::MadeKeys& k) {
    Keys out;
    std::memcpy(out.ncch_x, k.ncch_x, 16);
    std::memcpy(out.common_x, k.common_x, 16);
    std::memcpy(out.common_y0, k.common_y0, 16);
    std::memcpy(out.generator, k.generator, 16);
    return out;
}

struct Run {
    int compose = -1, emit = -1;
    Temp temp;
    Sink sink;
    u64 temp_writes_before_stream = 0;
    Slot25Step slot25 = Slot25Step::None;  // (the build 2e slot25) what Composed said of the search in boot.firm
    u32 slot25_at = 0, candidates = 0;
    int firm_asks = 0;                     // how many times boot.firm was asked for
    std::string line;                      // CryptoLine of the child (game 00040000000F8200)
    BannerState banner = BannerState::None;  // (DPAPP-visible-2) what became of the banner asked for
    u64 banner_delta = 0;
};

// (the review of DPAPP-2e slot25) a made-up clock for the line's time: +3 ms at every reading, +1000 for a read of boot.firm (FirmSource)
static u64 g_now = 0;
static bool g_clock = false;
static u64 TestClock() {
    return g_now += 3;
}

// boot.firm as the run gives it: the bytes, or none
struct FirmSource {
    const Bytes* bytes;
    int asks = 0;
    static bool Get(void* ctx, const u8** data, std::size_t* size) {
        FirmSource& f = *static_cast<FirmSource*>(ctx);
        ++f.asks;
        g_now += 1000;  // (a slow SD card)
        if (f.bytes == nullptr) {
            return false;
        }
        *data = f.bytes->data();
        *size = f.bytes->size();
        return true;
    }
};

static bool CancelAt(void* ctx, int stage, u64 done, u64 total) {
    (void) total;
    return !(stage == kStageDecrypt && done >= *static_cast<u64*>(ctx));
}

/// Composes the CIA at `cia_at` of `image` and, only when that worked (the worker's order), emits it into the sink.
static Run Compose1(const Bytes& image, u64 cia_at, u64 cia_size, const Keys& keys, u64 prepared, u8 variant, std::size_t chunk, StepFn step = nullptr,
                    void* sctx = nullptr, const Bytes* firm = nullptr, u64 am_title = 0, u16 version_add = 0, const Bytes* banner = nullptr) {
    Run r;
    Mem src{&image};
    FirmSource fs{firm};
    std::vector<u8> buf(chunk), work(kWorkBytes);
    ComposeIn in;
    in.read = &Mem::Read;
    in.rctx = &src;
    in.cia_at = cia_at;
    in.cia_size = cia_size;
    in.keys = &keys;
    in.prepared = prepared;
    in.am_title = am_title;  // (the build 2f: 0 = the prepared id, the old form)
    in.variant = variant;
    in.version_add = version_add;  // (DPAPP-visible)
    in.banner = banner == nullptr ? nullptr : banner->data();  // (DPAPP-visible-2)
    in.banner_size = banner == nullptr ? 0 : static_cast<u32>(banner->size());
    in.temp = &Temp::Write;
    in.tctx = &r.temp;
    in.step = step;
    in.sctx = sctx;
    in.buf = buf.data();
    in.buf_size = buf.size();
    in.work = work.data();
    in.work_size = work.size();
    if (firm != nullptr) {
        in.firm = &FirmSource::Get;
        in.fctx = &fs;
    }
    if (g_clock) {
        in.clock_ms = &TestClock;
    }
    Composed* c = new Composed;  // (on the heap, as on the console)
    r.compose = Compose(in, c);
    r.slot25 = c->slot25;
    r.slot25_at = c->slot25_at;
    r.candidates = c->slot25_candidates;
    r.firm_asks = fs.asks;
    r.banner = c->banner;
    r.banner_delta = c->banner_delta;
    char line[kCryptoLineBytes];
    CryptoLine(*c, 0x00040000000F8200ull, line, sizeof(line));
    r.line = line;
    if (r.compose == 0) {
        std::vector<u8> out(chunk + 7);  // (another size than the stream's)
        r.emit = Emit(*c, &Temp::Read, &r.temp, &Sink::Write, &r.sink, nullptr, nullptr, out.data(), out.size());
    }
    delete c;
    return r;
}

// ---- 1. AES -------------------------------------------------------------------------------------------------------------------------

static void TestAes() {
    std::printf("1: AES-128 decryption and CBC\n");
    aes_init();  // (aes.c's tables, for its encryption below; on the console bk_get readies them before any Compose)
    // FIPS-197 appendix C.1
    {
        const Bytes key = Hex("000102030405060708090a0b0c0d0e0f"), cipher = Hex("69c4e0d86a7b0430d8cdb78070b4c55a");
        AesDecKey k;
        AesDecSetKey(&k, key.data());
        u8 out[16];
        AesDecryptBlock(k, cipher.data(), out);
        CHECK(ToHex(out, 16) == "00112233445566778899aabbccddeeff");
        u8 same[16];
        std::memcpy(same, cipher.data(), 16);
        AesDecryptBlock(k, same, same);  // in place
        CHECK(std::memcmp(same, out, 16) == 0);
    }
    // SP 800-38A F.2.2, CBC-AES128.Decrypt
    {
        const Bytes key = Hex("2b7e151628aed2a6abf7158809cf4f3c");
        Bytes iv = Hex("000102030405060708090a0b0c0d0e0f");
        Bytes data = Hex("7649abac8119b246cee98e9b12e9197d5086cb9b507219ee95db113a917678b273bed6b8e3c1743b7116e69e222295163ff1caa1681fac09120eca307586e1a7");
        AesDecKey k;
        AesDecSetKey(&k, key.data());
        AesCbcDecrypt(k, iv.data(), data.data(), data.size());
        CHECK(ToHex(data.data(), data.size()) ==
              "6bc1bee22e409f96e93d7e117393172aae2d8a571e03ac9c9eb76fac45af8e5130c81c46a35ce411e5fbc1191a0a52eff69f2445df4f9b17ad2b417be66c3710");
        CHECK(ToHex(iv.data(), 16) == "3ff1caa1681fac09120eca307586e1a7");  // the IV left for the next chunk: the last cipher block
    }
    // any key: the inverse of aes.c's encryption
    synth::Rng r(77);
    for (int t = 0; t < 200; ++t) {
        u8 key[16], p[16], c[16], back[16];
        r.Fill(key, 16);
        r.Fill(p, 16);
        u32 rk[44];
        aes_set_key(rk, key);
        synth::EncBlock(rk, p, c);
        AesDecKey k;
        AesDecSetKey(&k, key);
        AesDecryptBlock(k, c, back);
        CHECK(std::memcmp(back, p, 16) == 0);
    }
    // the chain across chunks
    for (std::size_t chunk : {std::size_t(16), std::size_t(4096 + 16), std::size_t(0x10000)}) {
        u8 key[16], iv0[16];
        r.Fill(key, 16);
        r.Fill(iv0, 16);
        Bytes plain(0x10000 + 0x30);
        r.Fill(plain.data(), plain.size());
        Bytes c = plain;
        synth::CbcEncrypt(key, iv0, c.data(), c.size());
        AesDecKey k;
        AesDecSetKey(&k, key);
        u8 iv[16];
        std::memcpy(iv, iv0, 16);
        for (std::size_t at = 0; at < c.size(); at += chunk) {
            AesCbcDecrypt(k, iv, c.data() + at, std::min(chunk, c.size() - at));
        }
        CHECK(c == plain);
    }
}

// ---- 2-3. the key generator and boot9 ------------------------------------------------------------------------------------------------

static void TestKeys() {
    std::printf("2: the key generator against sdcrypt.c, boot9's two KeyX\n");
    uint8_t c[16];
    CHECK(bk_get(BK_GENERATOR_CONSTANT, c) == 0);
    synth::Rng r(5);
    for (int t = 0; t < 100; ++t) {
        u8 x[16], y[16], mine[16], theirs[16], other[16];
        r.Fill(x, 16);
        r.Fill(y, 16);
        Scramble(x, y, c, mine);
        ncch_scramble(x, y, theirs);  // (sdcrypt.c, the real constant through bk_get)
        CHECK(std::memcmp(mine, theirs, 16) == 0);
        u8 c2[16];
        r.Fill(c2, 16);
        Scramble(x, y, c2, mine);
        synth::KeyOf(x, y, c2, other);  // (any constant: the generator's own 128-bit arithmetic)
        CHECK(std::memcmp(mine, other, 16) == 0);
    }
    // boot9.bin: made up, every byte its own
    Bytes b9(kBoot9Whole);
    for (std::size_t i = 0; i < b9.size(); ++i) {
        b9[i] = static_cast<u8>(i * 7 + (i >> 8));
    }
    Keys k;
    std::memset(&k, 0xEE, sizeof(k));
    CHECK(KeysFromBoot9(b9.data(), b9.size(), &k));
    CHECK(std::memcmp(k.ncch_x, &b9[0x8000 + 0x59D0], 16) == 0);
    CHECK(std::memcmp(k.common_x, &b9[0x8000 + 0x5A20], 16) == 0);
    u8 sd_x[16];
    CHECK(sd_ncch_keyx(b9.data(), b9.size(), sd_x) == 0 && std::memcmp(sd_x, k.ncch_x, 16) == 0);  // the same KeyX 0x2C as the SD reader's
    CHECK(k.common_y0[0] == 0xEE && k.generator[15] == 0xEE);  // (the built-in two are not boot9's)
    Bytes half(b9.begin() + 0x8000, b9.end());
    Keys h;
    CHECK(KeysFromBoot9(half.data(), half.size(), &h));
    CHECK(std::memcmp(h.ncch_x, k.ncch_x, 16) == 0 && std::memcmp(h.common_x, k.common_x, 16) == 0);
    Bytes odd(0x8400);
    CHECK(!KeysFromBoot9(odd.data(), odd.size(), &h));
    CHECK(!KeysFromBoot9(b9.data(), 0x10001, &h));
    CHECK(!KeysFromBoot9(nullptr, kBoot9Whole, &h));
    // ComposeKeys: boot9's two and the built-in two
    Keys all;
    CHECK(ComposeKeys(b9.data(), b9.size(), &all) == 0);
    CHECK(std::memcmp(all.ncch_x, k.ncch_x, 16) == 0 && std::memcmp(all.generator, c, 16) == 0);
    uint8_t y0[16];
    CHECK(bk_get(BK_COMMON_KEY_Y0, y0) == 0 && std::memcmp(all.common_y0, y0, 16) == 0);
    Keys none;
    CHECK(ComposeKeys(odd.data(), odd.size(), &none) == kErrBoot9NoKeys);
    const u8 zero[sizeof(Keys)] = {0};
    CHECK(std::memcmp(&none, zero, sizeof(none)) == 0);
    Wipe(&all, sizeof(all));
    CHECK(std::memcmp(&all, zero, sizeof(all)) == 0);
}

// ---- 4. ids --------------------------------------------------------------------------------------------------------------------------

static void TestIds() {
    std::printf("4: the prepared id\n");
    CHECK(azl::title_rules::PreparedOf(0x00040000000F8200ull) == 0x000400000F8F8200ull);
    CHECK(azl::title_rules::PreparedOf(0x000400000003D100ull) == 0);  // (3DS Link's own id: no child possible, the worker says kErrIdIsApp)
    CHECK(std::string(Phrase(kErrIdIsApp)) != Phrase(-1));
}

// ---- the parser of the output (independent: nothing of dlp_guest_logic.hpp) --------------------------------------------------------

static u32 L32(const Bytes& b, u64 at) {
    return static_cast<u32>(b[at]) | (static_cast<u32>(b[at + 1]) << 8) | (static_cast<u32>(b[at + 2]) << 16) | (static_cast<u32>(b[at + 3]) << 24);
}
static u64 L64(const Bytes& b, u64 at) {
    return static_cast<u64>(L32(b, at)) | (static_cast<u64>(L32(b, at + 4)) << 32);
}
static u64 B64(const Bytes& b, u64 at) {
    u64 v = 0;
    for (int i = 0; i < 8; ++i) {
        v = (v << 8) | b[at + i];
    }
    return v;
}
static u16 B16(const Bytes& b, u64 at) {
    return static_cast<u16>((b[at] << 8) | b[at + 1]);
}
static bool ShaIs(const Bytes& b, u64 at, std::size_t n, const Bytes& where, u64 hash_at) {
    u8 h[32];
    sha256(b.data() + at, n, h);
    return std::memcmp(h, where.data() + hash_at, 32) == 0;
}

/// The output of a made-up child, every part looked at.
// `am` (the build 2f): the id AM installs the title by - the ticket, the TMD, 0x108 and 0x118; 0 = `prepared` (the old form). The exheader's ids
// (0x3C8, 0x400, 0x800) are `prepared` in both forms.
// `marked` (DPAPP-visible): the child HOME lists - the ExeFS's icon and the meta block's are smdh::BuildChild of the child's own, the title's version (TMD
// and ticket) is the child's plus `version_add`.
static void CheckOutput(const synth::Made& m, const Bytes& out, u64 prepared, bool hidden, u64 am = 0, bool marked = false, u16 version_add = 0) {
    if (am == 0) {
        am = prepared;
    }
    Bytes expected_smdh(0x36C0, 0);
    if (marked) {
        CHECK(smdh::BuildChild(m.plain.data() + m.icon_at, expected_smdh.data()));
    }
    CHECK_EQ(out.size(), m.cia.size());
    if (out.size() != m.cia.size()) {
        return;
    }
    CHECK(std::memcmp(out.data(), m.cia.data(), 0x2020) == 0);  // the header
    CHECK(std::memcmp(out.data() + m.cert_at, m.cert.data(), m.cert.size()) == 0);
    // the ticket: only its title id
    const u64 bt = m.ticket_at + 4 + 0x13C;
    CHECK(B64(out, bt + 0x9C) == am);
    CHECK_EQ(B16(out, bt + 0xA6), B16(m.cia, bt + 0xA6) + version_add);  // (the ticket's version: the child's plus the raise)
    for (u64 i = 0; i < m.ticket.size(); ++i) {
        const bool version_word = i >= bt - m.ticket_at + 0xA6 && i < bt - m.ticket_at + 0xA8;
        if (version_word) {
            continue;
        }
        if (i < bt - m.ticket_at + 0x9C || i >= bt - m.ticket_at + 0xA4) {
            if (out[m.ticket_at + i] != m.ticket[i]) {
                CHECK(!"the ticket changed outside its title id");
                break;
            }
        }
    }
    // the TMD
    const u64 tmd = m.tmd_at, b = tmd + 4 + 0x13C, info = b + 0xC4, chunk = info + 0x900;
    CHECK(B64(out, b + 0x4C) == am);
    CHECK(B16(out, chunk + 6) == 0);  // no title key
    CHECK(B64(out, chunk + 8) == m.plain.size());
    CHECK(ShaIs(out, info, 0x900, out, b + 0xA4));
    CHECK(ShaIs(out, chunk, 0x30, out, info + 4));
    CHECK(ShaIs(out, m.content_at, m.plain.size(), out, chunk + 0x10));
    CHECK(B16(out, b + 0x9C) == B16(m.cia, b + 0x9C) + version_add);  // (the TMD's version: the child's plus the raise)
    // the content: NCCH in the clear
    Bytes c(out.begin() + static_cast<std::ptrdiff_t>(m.content_at), out.begin() + static_cast<std::ptrdiff_t>(m.content_at + m.plain.size()));
    CHECK(c[0x18B] == 0);
    CHECK((c[0x18F] & 0x04) != 0 && (c[0x18F] & 0x01) == 0);
    CHECK(L64(c, 0x108) == am);  // the partition id is the program id, as makerom writes it (the build 2e: the output has no layer to count)
    CHECK_EQ(c[0x20D], m.plain[0x20D] | 0x02);  // the SCI's flags say SDApplication
    const bool desc_sd = (L32(m.plain, 0x9F0) & 0x100) != 0;
    CHECK_EQ(L32(c, 0x5F0), desc_sd ? (L32(m.plain, 0x5F0) | 0x100) : L32(m.plain, 0x5F0));  // the ACI's ARM9 says SdApplication only if its descriptor lets it
    CHECK(L64(c, 0x118) == am && L64(c, 0x3C8) == prepared && L64(c, 0x400) == prepared && L64(c, 0x800) == prepared);  // (2f: 0x400 never AM's)
    CHECK(ShaIs(c, 0x200, 0x400, c, 0x160));
    CHECK(std::memcmp(c.data(), m.plain.data(), 0x100) == 0);  // the signature (the layer's KeyY) kept
    // every other byte is the generator's plain one
    std::vector<std::pair<u64, u64>> changed = {{0x108, 8}, {0x118, 8}, {0x3C8, 8}, {0x400, 8}, {0x800, 8}, {0x20D, 1}, {0x5F0, 4}, {0x160, 32}, {0x18B, 1}, {0x18F, 1}};
    if (hidden) {
        changed.push_back({m.icon_at + 0x2028, 4});
        changed.push_back({m.icon_hash_at, 32});
        changed.push_back({0x1C0, 32});
    }
    if (marked) {
        changed.push_back({m.icon_at, 0x36C0});  // (the whole SMDH: its names, its flags, its two icons)
        changed.push_back({m.icon_hash_at, 32});
        changed.push_back({0x1C0, 32});
    }
    u64 other = 0;
    for (u64 i = 0; i < c.size(); ++i) {
        bool in = false;
        for (const auto& r : changed) {
            in = in || (i >= r.first && i < r.first + r.second);
        }
        other += (!in && c[i] != m.plain[i]) ? 1 : 0;
    }
    CHECK_EQ(other, 0);
    const u32 flags = L32(c, m.icon_at + 0x2028);
    CHECK_EQ(flags, hidden ? (L32(m.plain, m.icon_at + 0x2028) & ~1u) : (marked ? (L32(m.plain, m.icon_at + 0x2028) | 1u) : L32(m.plain, m.icon_at + 0x2028)));
    if (marked) {
        CHECK(std::memcmp(c.data() + m.icon_at, expected_smdh.data(), 0x36C0) == 0);  // (the ExeFS's icon IS the visible child's SMDH, byte for byte)
    }
    CHECK(ShaIs(c, m.icon_at, 0x36C0, c, m.icon_hash_at));
    CHECK(ShaIs(c, m.exefs_at, 0x200, c, 0x1C0));
    CHECK(ShaIs(c, m.romfs_at, 0x200, c, 0x1E0));
    // the paddings and the meta block
    for (u64 i = m.content_at + m.plain.size(); i < m.meta_at; ++i) {
        if (out[i] != 0) {
            CHECK(!"the padding after the content is not zeros");
            break;
        }
    }
    Bytes meta(out.begin() + static_cast<std::ptrdiff_t>(m.meta_at), out.end());
    if (marked) {
        CHECK(std::memcmp(meta.data() + 0x400, expected_smdh.data(), 0x36C0) == 0);  // (and the meta block's: the same bytes)
        std::memcpy(meta.data() + 0x400, m.meta.data() + 0x400, 0x36C0);
    } else {
        CHECK_EQ(L32(meta, 0x400 + 0x2028), hidden ? (L32(m.meta, 0x400 + 0x2028) & ~1u) : L32(m.meta, 0x400 + 0x2028));
        meta[0x400 + 0x2028] = m.meta[0x400 + 0x2028];
    }
    CHECK(meta == m.meta);
}

// ---- 6b. the two ids of the build 2f (2026-11-19): the hidden form M3c1 -----------------------------------------------------------------
static void TestTwoIds() {
    std::printf("6b: the two ids (the build 2f): AM's in the ticket, the TMD, 0x108 and 0x118; the prepared one in the exheader\n");
    const synth::Made m = synth::Make(synth::Opts());
    const Keys keys = KeysOf(m.keys);
    const u64 prepared = 0x000400000F8F8200ull, am = 0x000400010F8F8200ull;
    // HeaderPatches: 0x108 and 0x118 get AM's id, 0x3C8, 0x400 and 0x800 the prepared one - never AM's
    PatchList list;
    CHECK(HeaderPatches(m.plain.data(), prepared, am, &list) == NcchWhy::Ok && !list.lost);
    int seen = 0;
    for (u8 i = 0; i < list.n; ++i) {
        const u64 at = list.p[i].at;
        if (at == 0x108 || at == 0x118 || at == 0x3C8 || at == 0x400 || at == 0x800) {
            ++seen;
            CHECK(list.p[i].len == 8 && LoadLe64(list.p[i].bytes) == ((at == 0x108 || at == 0x118) ? am : prepared));
        }
    }
    CHECK_EQ(seen, 5);
    for (int hidden = 0; hidden < 2; ++hidden) {
        const u8 variant = hidden == 1 ? kHide : kVisible;
        Run old_form = Compose1(m.cia, 0, m.cia.size(), keys, prepared, variant, 4096);
        Run same = Compose1(m.cia, 0, m.cia.size(), keys, prepared, variant, 4096, nullptr, nullptr, nullptr, prepared);
        Run two = Compose1(m.cia, 0, m.cia.size(), keys, prepared, variant, 4096, nullptr, nullptr, nullptr, am);
        CHECK(old_form.compose == 0 && same.compose == 0 && two.compose == 0 && old_form.emit == 0 && two.emit == 0);
        CHECK(same.sink.bytes == old_form.sink.bytes);  // (am_title = the prepared id: byte for byte the old form, the fallback's CIA)
        CheckOutput(m, two.sink.bytes, prepared, hidden == 1, am);
        // the exheader is the same in the two forms: its hash at 0x160 too (0x108 and 0x118 are outside it)
        const u64 c = m.content_at;
        CHECK(two.sink.bytes.size() == old_form.sink.bytes.size() &&
              std::memcmp(two.sink.bytes.data() + c + 0x160, old_form.sink.bytes.data() + c + 0x160, 32) == 0 &&
              std::memcmp(two.sink.bytes.data() + c + 0x200, old_form.sink.bytes.data() + c + 0x200, 0x800) == 0);
        // what differs: the ticket's and the TMD's ids, 0x108, 0x118, and the hashes of the content that follow from them - nothing else
        u64 differ = 0;
        for (std::size_t i = 0; i < two.sink.bytes.size() && i < old_form.sink.bytes.size(); ++i) {
            differ += two.sink.bytes[i] != old_form.sink.bytes[i] ? 1 : 0;
        }
        CHECK(differ > 0 && differ <= 2 + 2 + 2 + 2 + 32 * 3);
    }
}

// (the build 2h) the system form: ONE id - the process's (the exheader's) and AM's (the ticket, the TMD, 0x108, 0x118) are 000400100F8F8200, what
// dlp_guest_run.cpp gives the composer (ProcessIdFor and AmTitleFor of kFormSystem). The same bytes as the old form made with that one id.
static void TestSystemForm() {
    std::printf("6c: the system form (the build 2h): 00040010 in the ticket, the TMD, 0x108, 0x118, 0x3C8, 0x400 and 0x800\n");
    const synth::Made m = synth::Make(synth::Opts());
    const Keys keys = KeysOf(m.keys);
    const u64 sys = 0x000400100F8F8200ull;
    PatchList list;
    CHECK(HeaderPatches(m.plain.data(), sys, sys, &list) == NcchWhy::Ok && !list.lost);
    int seen = 0;
    for (u8 i = 0; i < list.n; ++i) {
        const u64 at = list.p[i].at;
        if (at == 0x108 || at == 0x118 || at == 0x3C8 || at == 0x400 || at == 0x800) {
            ++seen;
            CHECK(list.p[i].len == 8 && LoadLe64(list.p[i].bytes) == sys);
        }
    }
    CHECK_EQ(seen, 5);
    Run one = Compose1(m.cia, 0, m.cia.size(), keys, sys, kHide, 4096, nullptr, nullptr, nullptr, sys);
    Run zero = Compose1(m.cia, 0, m.cia.size(), keys, sys, kHide, 4096); // (am_title 0 = the process's id: the same bytes)
    CHECK(one.compose == 0 && one.emit == 0 && zero.compose == 0 && one.sink.bytes == zero.sink.bytes);
    CheckOutput(m, one.sink.bytes, sys, true, sys);
    CiaLayout lay;
    TmdFacts tmd;
    TicketFacts tik;
    CHECK(ReadLayout(one.sink.bytes.data(), one.sink.bytes.size(), &lay) && ReadTmd(one.sink.bytes.data() + lay.tmd_at, lay.tmd, &tmd) &&
          ReadTicket(one.sink.bytes.data() + lay.ticket_at, lay.ticket, &tik));
    const u8* n = one.sink.bytes.data() + lay.content_at;
    CHECK(tmd.tid == sys && tik.tid == sys && LoadLe64(n + 0x108) == sys && LoadLe64(n + 0x118) == sys && LoadLe64(n + 0x3C8) == sys &&
          LoadLe64(n + 0x400) == sys && LoadLe64(n + 0x800) == sys);
    // Luma's loader gives a plugin to this category: (00040010 & 0xFFFFFFED) == 00040000 (loader.c:456)
    CHECK(((static_cast<u32>(LoadLe64(n + 0x400) >> 32)) & 0xFFFFFFEDu) == 0x00040000u);
}

// ---- 6-7. the whole chain on made-up children ---------------------------------------------------------------------------------------

static void TestChain() {
    std::printf("6: the whole chain on made-up children (chunks of 16 B, 4 KB + 16, 256 KB; found in a RomFS)\n");
    const u64 prepared = 0x000400000F8F8200ull;
    const synth::Made m = synth::Make(synth::Opts());
    const Keys keys = KeysOf(m.keys);
    u64 file_at = 0;
    const Bytes image = synth::InRomFs(m.cia, "00040001000f8200.cia", &file_at);
    // where the console finds it: FindChildPackage, then the CIA from its meta block's SMDH
    Mem mem{&image};
    azl::dlp_real::ChildPackage pkg;
    CHECK(azl::dlp_real::FindChildPackage(&Mem::Read, &mem, 0x000F8200u, &pkg) == azl::dlp_real::PackageWhy::Ok);
    const u64 cia_at = pkg.smdh_at - pkg.transfer_size - kMetaSmdhAt;
    CHECK_EQ(cia_at, file_at);
    CHECK_EQ(pkg.required_size, m.cia.size());
    for (std::size_t chunk : {std::size_t(16), std::size_t(4096 + 16), std::size_t(256 * 1024)}) {
        for (u8 variant : {static_cast<u8>(kHide), static_cast<u8>(kVisible)}) {
            Run r = Compose1(image, cia_at, pkg.required_size, keys, prepared, variant, chunk);
            CHECK_EQ(r.compose, 0);
            CHECK_EQ(r.emit, 0);
            CHECK(r.temp.in_order && r.sink.in_order);
            CHECK_EQ(r.temp.written, m.plain.size());
            CheckOutput(m, r.sink.bytes, prepared, variant == kHide);
        }
    }
    CHECK(kDefaultVariant == kMark);

    // a container that is NoCrypto already, a content with no title key: the same output, the steps skipped
    {
        synth::Opts o;
        o.ncch_layer = false;
        o.title_key = false;
        o.rng = 2;
        const synth::Made p = synth::Make(o);
        Run r = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096);
        CHECK_EQ(r.compose, 0);
        CheckOutput(p, r.sink.bytes, prepared, true);
    }
    // (the build 2e) a child whose access descriptor does not let the ACI say SdApplication: the ACI's ARM9 stays as it is (an ACI that asks more than its
    // descriptor is refused when the title starts), the rest of the form makerom is made
    {
        synth::Opts o;
        o.desc_sd = false;
        o.rng = 4;
        const synth::Made p = synth::Make(o);
        Run r = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096);
        CHECK_EQ(r.compose, 0);
        CheckOutput(p, r.sink.bytes, prepared, true);
        const u64 at = p.content_at;
        CHECK(r.sink.bytes.size() == p.cia.size() && (L32(r.sink.bytes, at + 0x5F0) & 0x100) == 0 && (r.sink.bytes[at + 0x20D] & 0x02) != 0);
    }
    // (the review of the build 2e) a child in the form already, SDApplication in its SCI and SdApplication in its ACI: the |= leaves both as they are
    {
        synth::Opts o;
        o.sci_sd = true;
        o.aci_sd = true;
        o.rng = 5;
        const synth::Made p = synth::Make(o);
        Run r = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096);
        CHECK_EQ(r.compose, 0);
        CheckOutput(p, r.sink.bytes, prepared, true);
        const u64 at = p.content_at;
        CHECK(r.sink.bytes.size() == p.cia.size() && r.sink.bytes[at + 0x20D] == p.plain[0x20D] && L32(r.sink.bytes, at + 0x5F0) == L32(p.plain, 0x5F0));  // (the form already: no bit moves)
    }
    // ... an ACI that says SdApplication while its descriptor does not: left as the child has it (the composer never takes a bit away)
    {
        synth::Opts o;
        o.aci_sd = true;   // (above its descriptor)
        o.desc_sd = false; // (the descriptor without the bit)
        o.rng = 6;
        const synth::Made p = synth::Make(o);
        Run r = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096);
        CHECK_EQ(r.compose, 0);
        CheckOutput(p, r.sink.bytes, prepared, true);
        const u64 at = p.content_at;
        CHECK(r.sink.bytes.size() == p.cia.size() && (L32(r.sink.bytes, at + 0x5F0) & 0x100) != 0 && L32(r.sink.bytes, at + 0x5F0) == L32(p.plain, 0x5F0));  // (an ACI above its descriptor kept)
    }
    // ... a change the full PatchList refuses is never lost in silence: HeaderPatches (10 changes) and HidePatches (3) say Patches
    {
        const u8 one = 0;
        PatchList room;
        for (u64 i = 0; i < 14; ++i) {
            CHECK(room.Add(0x100000 + i, &one, 1));
        }
        CHECK(HeaderPatches(m.plain.data(), prepared, prepared, &room) == NcchWhy::Ok && room.n == 24 && !room.lost);  // (14 + 10: the list full, none lost)
        PatchList full;
        for (u64 i = 0; i < 15; ++i) {
            CHECK(full.Add(0x100000 + i, &one, 1));
        }
        CHECK(HeaderPatches(m.plain.data(), prepared, prepared, &full) == NcchWhy::Patches && full.lost && full.n == 24);  // (15 + 10: one refused, said)
        PatchList bad;
        CHECK(!bad.Add(0x100000, &one, 0) && bad.lost && bad.n == 0);  // (a length out of 1..32: refused, said)
        const IconPlace place{m.icon_at, m.icon_hash_at};
        for (u64 extra : {21ull, 22ull}) {
            PatchList h;
            for (u64 i = 0; i < extra; ++i) {
                h.Add(0x100000 + i, &one, 1);
            }
            u32 before = 0;
            const NcchWhy why = HidePatches(m.plain.data(), m.exefs_at, m.plain.data() + m.exefs_at, 0x200, place, m.plain.data() + m.icon_at, &h, &before);
            CHECK(why == (extra == 21 ? NcchWhy::Ok : NcchWhy::Patches));  // (21 + 3 fit, 22 + 3 do not)
        }
    }
    // an icon that is hidden already: still a good child, the bit stays off
    {
        synth::Opts o;
        o.icon_flags = 0x144;
        o.rng = 3;
        const synth::Made p = synth::Make(o);
        Run r = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096);
        CHECK_EQ(r.compose, 0);
        CheckOutput(p, r.sink.bytes, prepared, true);
    }
    // the steps: told in order, and a cancel in the stream stops it
    {
        u64 at = 0x4000;
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, &CancelAt, &at);
        CHECK_EQ(r.compose, kErrCancel);
        CHECK_EQ(r.sink.calls, 0);
        CHECK(r.temp.written <= 0x4000);
    }

    std::printf("7: a damaged content, a wrong KeyY\n");
    {
        Bytes bad = m.cia;
        bad[m.content_at + m.romfs_at + 0x300] ^= 0x01;  // (a byte of the RomFS: only the TMD's hash can tell)
        Run r = Compose1(bad, 0, bad.size(), keys, prepared, kHide, 4096);
        CHECK_EQ(r.compose, kErrSourceHash);
        CHECK_EQ(r.sink.calls, 0);  // nothing reaches the AM sink
    }
    {
        Keys wrong = keys;
        wrong.common_y0[3] ^= 0x40;
        Run r = Compose1(m.cia, 0, m.cia.size(), wrong, prepared, kHide, 4096);
        CHECK_EQ(r.compose, kErrTitleKey);
        CHECK_EQ(r.temp.writes, 0);  // known before the stream: no byte of the work file
        CHECK_EQ(r.sink.calls, 0);
    }
    {
        Keys wrong = keys;
        wrong.ncch_x[0] ^= 0x80;  // the NCCH layer's key: the exheader's hash says it
        Run r = Compose1(m.cia, 0, m.cia.size(), wrong, prepared, kHide, 4096);
        CHECK_EQ(r.compose, kErrNcch);
        CHECK_EQ(r.temp.writes, 0);
    }
    {
        Keys wrong = keys;
        wrong.generator[15] ^= 0x01;
        Run r = Compose1(m.cia, 0, m.cia.size(), wrong, prepared, kHide, 4096);
        CHECK(r.compose == kErrTitleKey || r.compose == kErrNcch);
        CHECK_EQ(r.temp.writes, 0);
    }
}

// ---- 5. the refusals ---------------------------------------------------------------------------------------------------------------

static int ComposeOf(const synth::Opts& o, const Keys* keys_over = nullptr, u8 variant = kHide) {
    const synth::Made p = synth::Make(o);
    const Keys k = keys_over ? *keys_over : KeysOf(p.keys);
    Run r = Compose1(p.cia, 0, p.cia.size(), k, 0x000400000F8F8200ull, variant, 4096);
    CHECK(r.compose == 0 || r.sink.calls == 0);
    return r.compose;
}

static void TestRefusals() {
    std::printf("5: the refusals\n");
    const synth::Made m = synth::Make(synth::Opts());
    const Keys keys = KeysOf(m.keys);
    const u64 prepared = 0x000400000F8F8200ull;
    // the layout
    CHECK_EQ(Compose1(m.cia, 0, m.cia.size() - 1, keys, prepared, kHide, 4096).compose, kErrNotCia);  // the file is shorter than its parts
    {
        Bytes cut(m.cia.begin(), m.cia.end() - 0x100);
        CHECK_EQ(Compose1(cut, 0, m.cia.size(), keys, prepared, kHide, 4096).compose, kErrNoSource);  // the reads end before the file says
    }
    {
        Bytes bad = m.cia;
        synth::Le32(bad, 0x14, 0x3AC0 + 0x40);  // the meta block: the parts no longer add up to the file
        CHECK_EQ(Compose1(bad, 0, bad.size(), keys, prepared, kHide, 4096).compose, kErrNotCia);
        bad = m.cia;
        synth::Le32(bad, 0, 0x2000);  // the header's size
        CHECK_EQ(Compose1(bad, 0, bad.size(), keys, prepared, kHide, 4096).compose, kErrNotCia);
        bad = m.cia;
        bad[m.tmd_at + 3] = 0x09;  // a type of signature nobody has
        CHECK_EQ(Compose1(bad, 0, bad.size(), keys, prepared, kHide, 4096).compose, kErrNotCia);
        bad = m.cia;
        bad[m.ticket_at + 3] = 0x77;
        CHECK_EQ(Compose1(bad, 0, bad.size(), keys, prepared, kHide, 4096).compose, kErrNotCia);
        bad = m.cia;
        bad[m.tmd_at + 4 + 0x13C + 0x4C + 7] ^= 1;  // the TMD's title id is not the ticket's
        CHECK_EQ(Compose1(bad, 0, bad.size(), keys, prepared, kHide, 4096).compose, kErrNotCia);
        bad = m.cia;
        bad[m.tmd_at + 4 + 0x13C + 0xC4 + 0x900 + 0x14] ^= 1;  // the content record changed under its hash
        CHECK_EQ(Compose1(bad, 0, bad.size(), keys, prepared, kHide, 4096).compose, kErrNotCia);
    }
    synth::Opts o;
    o.contents = 2;
    CHECK_EQ(ComposeOf(o), kErrNotCia);
    o = synth::Opts();
    o.info_count = 2;
    CHECK_EQ(ComposeOf(o), kErrNotCia);
    o = synth::Opts();
    o.child = 0x00040000000F8200ull;  // not a Download Play child
    CHECK_EQ(ComposeOf(o), kErrNotCia);
    o = synth::Opts();
    o.key_index = 1;
    CHECK_EQ(ComposeOf(o), kErrCommonKey);
    o = synth::Opts();
    o.tik_sig = 0x10000;  // RSA-4096: another body, read right
    o.tmd_sig = 0x10005;
    CHECK_EQ(ComposeOf(o), 0);
    // the NCCH
    o = synth::Opts();
    o.method = 1;
    CHECK_EQ(ComposeOf(o), kErrChildCrypto);
    o = synth::Opts();
    o.seed = true;
    CHECK_EQ(ComposeOf(o), kErrChildCrypto);
    o = synth::Opts();
    o.fixed_key = true;
    CHECK_EQ(ComposeOf(o), kErrChildCrypto);
    o = synth::Opts();
    o.exheader_size = 0x200;
    CHECK_EQ(ComposeOf(o), kErrNcch);
    // hidden: no icon, an icon whose hash does not hold
    o = synth::Opts();
    o.icon = false;
    CHECK_EQ(ComposeOf(o), kErrCannotHide);
    CHECK_EQ(ComposeOf(o, nullptr, kVisible), 0);  // (the same child visible: the tests' only use)
    {
        // a byte of the icon damaged under both layers: its hash no longer holds, the child is not hidden (and never installed visible)
        Bytes bad = m.cia;
        bad[m.content_at + m.icon_at + 0x2100] ^= 0x10;  // (cipher bytes: the CBC block and the next change, the icon's hash fails, the TMD's too)
        Run r = Compose1(bad, 0, bad.size(), keys, prepared, kHide, 4096);
        CHECK_EQ(r.compose, kErrCannotHide);
        CHECK_EQ(r.temp.writes, 0);
    }
    CHECK_EQ(ComposeOf(synth::Opts(), nullptr, kHide | kFixCrr), kErrVariant);
    // bad buffers
    {
        Mem src{&m.cia};
        ComposeIn in;
        in.read = &Mem::Read;
        in.rctx = &src;
        in.cia_size = m.cia.size();
        in.keys = &keys;
        in.prepared = prepared;
        Temp t;
        in.temp = &Temp::Write;
        in.tctx = &t;
        std::vector<u8> buf(4096 + 8), work(kWorkBytes - 1);
        in.buf = buf.data();
        in.buf_size = buf.size();  // not a multiple of 16
        in.work = work.data();
        in.work_size = kWorkBytes;
        Composed* c = new Composed;
        CHECK_EQ(Compose(in, c), kErrNoMemory);
        in.buf_size = 4096;
        in.work_size = work.size();  // too small
        CHECK_EQ(Compose(in, c), kErrNoMemory);
        delete c;
    }
}

// ---- 12. method 1: the KeyX of slot 0x25 in boot.firm (the build 2e slot25) - made-up keys and a made-up boot.firm only ----------------------

static std::string Lower(std::string s) {
    for (char& ch : s) {
        ch = (ch >= 'A' && ch <= 'F') ? static_cast<char>(ch - 'A' + 'a') : ch;
    }
    return s;
}

static void TestSlot25() {
    std::printf("12: method 1, the KeyX of slot 0x25 in a made-up boot.firm (made-up keys only)\n");
    const u64 prepared = 0x000400000F8F8200ull;
    synth::Opts o;
    o.method = 1;
    o.banner = true;
    o.logo = true;
    o.rng = 11;
    const synth::Made m = synth::Make(o);
    const Keys keys = KeysOf(m.keys);
    const synth::Firm firm = synth::MakeFirm(m.keys.slot25_x, synth::FirmOpts());
    const std::string key_hex = Lower(ToHex(m.keys.slot25_x, 16));
    // found in the ARM9's section, at every chunk, hidden and visible: the same plain child a child of method 0 gives (CheckOutput), the KeyX's offset
    // said and nothing of it; boot.firm asked for once
    for (std::size_t chunk : {std::size_t(16), std::size_t(4096 + 16), std::size_t(256 * 1024)}) {
        for (u8 variant : {static_cast<u8>(kHide), static_cast<u8>(kVisible)}) {
            Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, variant, chunk, nullptr, nullptr, &firm.bytes);
            CHECK_EQ(r.compose, 0);
            CHECK_EQ(r.emit, 0);
            CheckOutput(m, r.sink.bytes, prepared, variant == kHide);
            CHECK(r.slot25 == Slot25Step::Found && r.slot25_at == firm.key_at && r.firm_asks == 1);
            CHECK_EQ(r.candidates, (0x5200 - 0x200) / 4 + 1);  // (the first pass, the ARM9's section, up to the KeyX: the false ones before it refused)
        }
    }
    {
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, &firm.bytes);
        CHECK(r.line == "guest: child crypto 00040001000F8200 game 00040000000F8200 flags 0000000101030000 slot 0x25 key found at 0x00005200, 5121 candidates, 0 ms");
        CHECK(Lower(r.line).find(key_hex) == std::string::npos);  // the KeyX is never in the line
        CHECK(r.line.size() < kCryptoLineBytes - 1);
    }
    // (the review of DPAPP-2e slot25) the time of the line is the search's alone: boot.firm's read (1000 ms of the made-up clock) is not in it
    {
        g_now = 0;
        g_clock = true;
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, &firm.bytes);
        g_clock = false;
        CHECK(r.slot25 == Slot25Step::Found);
        CHECK(r.line.find(" key found at 0x00005200, 5121 candidates, 3 ms") != std::string::npos);
    }
    // (the review) the candidates are aligned to 4 where the section is loaded, not in the file: a section loaded 2 bytes off the file's boundaries
    {
        synth::FirmOpts f;
        f.unaligned = true;         // the KeyX at 0x5202 of the file...
        f.arm9_load = 0x08006002u;  // ... at 0x0800B004 in the ARM9's memory: aligned
        const synth::Firm moved = synth::MakeFirm(m.keys.slot25_x, f);
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, &moved.bytes);
        CHECK_EQ(r.compose, 0);
        CheckOutput(m, r.sink.bytes, prepared, true);
        CHECK(r.slot25 == Slot25Step::Found && r.slot25_at == moved.key_at && moved.key_at == 0x5202);
        CHECK_EQ(r.candidates, (0x5202 - 0x202) / 4 + 1);
    }
    // (the review) a damaged exheader is 309 before boot.firm is asked for: the search runs once the primary key holds the exheader's hash
    {
        Bytes cia = m.cia;
        cia[m.content_at + 0x300] ^= 0x01;
        Run r = Compose1(cia, 0, cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, &firm.bytes);
        CHECK_EQ(r.compose, kErrNcch);
        CHECK(r.firm_asks == 0 && r.slot25 == Slot25Step::None && r.temp.writes == 0);
    }
    // the KeyX in the ARM11's section only: found by the second pass, after every candidate of the ARM9's
    {
        synth::FirmOpts f;
        f.in_arm9 = false;
        const synth::Firm other = synth::MakeFirm(m.keys.slot25_x, f);
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, &other.bytes);
        CHECK_EQ(r.compose, 0);
        CheckOutput(m, r.sink.bytes, prepared, true);
        CHECK(r.slot25 == Slot25Step::Found && r.slot25_at == other.key_at);
        CHECK_EQ(r.candidates, ((0x8000 - 16) / 4 + 1) + ((0x8300 - 0x8200) / 4 + 1));
    }
    // not found: no KeyX, or only at an offset not aligned to 4 - every candidate of the three sections tried; known before the stream
    for (int unaligned = 0; unaligned < 2; ++unaligned) {
        synth::FirmOpts f;
        f.key = unaligned == 1;
        f.unaligned = unaligned == 1;
        const synth::Firm none = synth::MakeFirm(m.keys.slot25_x, f);
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, &none.bytes);
        CHECK_EQ(r.compose, kErrChildCrypto);
        CHECK(r.slot25 == Slot25Step::NoKey && r.slot25_at == 0);
        CHECK_EQ(r.candidates, ((0x8000 - 16) / 4 + 1) + ((0x4000 - 16) / 4 + 1) + ((0x1000 - 16) / 4 + 1));
        CHECK_EQ(r.temp.writes, 0);
        CHECK_EQ(r.sink.calls, 0);
        CHECK(r.line == "guest: child crypto 00040001000F8200 game 00040000000F8200 flags 0000000101030000 why Method (0x18B=01: slot 0x25) step no key, 13303 candidates, 0 ms");
    }
    // no boot.firm: as before the build, 308, with the step
    {
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096);
        CHECK_EQ(r.compose, kErrChildCrypto);
        CHECK(r.slot25 == Slot25Step::FirmMissing && r.temp.writes == 0 && r.sink.calls == 0);
        CHECK(r.line == "guest: child crypto 00040001000F8200 game 00040000000F8200 flags 0000000101030000 why Method (0x18B=01: slot 0x25) step firm missing, 0 candidates, 0 ms");
        FirmSource gone{nullptr};
        const u8* data = nullptr;
        std::size_t size = 0;
        CHECK(!FirmSource::Get(&gone, &data, &size));
    }
    {
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, nullptr);  // (no FirmFn at all)
        CHECK(r.slot25 == Slot25Step::FirmMissing && r.firm_asks == 0);
    }
    // a boot.firm that is not one to trust: a section's SHA-256 wrong, no "FIRM", a file too short or too big - no candidate is tried
    {
        synth::FirmOpts f;
        f.bad_hash = true;
        const synth::Firm bad = synth::MakeFirm(m.keys.slot25_x, f);
        f = synth::FirmOpts();
        f.magic = false;
        const synth::Firm nomagic = synth::MakeFirm(m.keys.slot25_x, f);
        Bytes small(firm.bytes.begin(), firm.bytes.begin() + 0x100);
        Bytes big = firm.bytes;
        big.resize(kFirmMaxBytes + 1, 0);
        Bytes cut(firm.bytes.begin(), firm.bytes.end() - 0x10);  // (the last section outside the file)
        for (const Bytes* b : std::vector<const Bytes*>{&bad.bytes, &nomagic.bytes, &small, &big, &cut}) {
            Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, b);
            CHECK_EQ(r.compose, kErrChildCrypto);
            CHECK(r.slot25 == Slot25Step::FirmBad && r.candidates == 0 && r.temp.writes == 0);
        }
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, &bad.bytes);
        CHECK(r.line == "guest: child crypto 00040001000F8200 game 00040000000F8200 flags 0000000101030000 why Method (0x18B=01: slot 0x25) step firm bad, 0 candidates, 0 ms");
    }
    // no RomFS: nothing to know the key by - boot.firm is not even asked for
    {
        synth::Opts n = o;
        n.romfs_units = 0;
        const synth::Made p = synth::Make(n);
        Run r = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096, nullptr, nullptr, &firm.bytes);
        CHECK_EQ(r.compose, kErrChildCrypto);
        CHECK(r.slot25 == Slot25Step::NoRomfs && r.firm_asks == 0 && r.temp.writes == 0);
    }
    // (the review) a superblock larger than the room to check it: its own step, no candidate tried, boot.firm not asked for
    {
        synth::Opts n = o;
        n.romfs_hashed_units = 0x1C;  // (0x3800 bytes: more than kSmdhSize)
        const synth::Made p = synth::Make(n);
        Run r = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096, nullptr, nullptr, &firm.bytes);
        CHECK_EQ(r.compose, kErrChildCrypto);
        CHECK(r.slot25 == Slot25Step::RomfsLarge && r.firm_asks == 0 && r.candidates == 0);
        CHECK(r.line.find(" step romfs too large, 0 candidates, 0 ms") != std::string::npos);
    }
    // 0x1E0 wrong: the candidate gives "IVFC" but not the superblock's hash - refused, its offset said (the first confirmation)
    {
        synth::Opts n = o;
        n.bad_romfs_hash = true;
        const synth::Made p = synth::Make(n);
        const synth::Firm pf = synth::MakeFirm(p.keys.slot25_x, synth::FirmOpts());
        Run r = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096, nullptr, nullptr, &pf.bytes);
        CHECK_EQ(r.compose, kErrChildCrypto);
        CHECK(r.slot25 == Slot25Step::RomfsHash && r.slot25_at == pf.key_at && r.temp.writes == 0);
        CHECK(r.line.find(" step romfs hash at 0x00005200, 13303 candidates, 0 ms") != std::string::npos);
    }
    // .code's hash wrong: the key found, the stream made, .code does not hold - nothing reaches the AM sink (the second confirmation)
    {
        synth::Opts n = o;
        n.bad_code_hash = true;
        const synth::Made p = synth::Make(n);
        const synth::Firm pf = synth::MakeFirm(p.keys.slot25_x, synth::FirmOpts());
        Run r = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096, nullptr, nullptr, &pf.bytes);
        CHECK_EQ(r.compose, kErrChildCrypto);
        CHECK(r.slot25 == Slot25Step::CodeHash && r.slot25_at == pf.key_at && r.sink.calls == 0);
        CHECK(r.line.find(" step code hash at 0x00005200, 5121 candidates") != std::string::npos);
    }
    // a boot.firm whose only "KeyX" is the one of slot 0x2C (the primary key's): it gives no "IVFC" - method 1's RomFS is under the other key
    {
        const synth::Firm wrong = synth::MakeFirm(m.keys.ncch_x, synth::FirmOpts());
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, &wrong.bytes);
        CHECK_EQ(r.compose, kErrChildCrypto);
        CHECK(r.slot25 == Slot25Step::NoKey);
    }
    // a child of method 0 never asks for boot.firm, and its output does not move (CheckOutput above, TestChain); method 1 with NoCrypto neither
    {
        const synth::Made z = synth::Make(synth::Opts());
        Run r = Compose1(z.cia, 0, z.cia.size(), KeysOf(z.keys), prepared, kHide, 4096, nullptr, nullptr, &firm.bytes);
        CHECK_EQ(r.compose, 0);
        CHECK(r.firm_asks == 0 && r.slot25 == Slot25Step::None);
        synth::Opts n = o;
        n.ncch_layer = false;
        const synth::Made p = synth::Make(n);
        Run q = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096, nullptr, nullptr, &firm.bytes);
        CHECK_EQ(q.compose, 0);
        CHECK(q.firm_asks == 0 && q.slot25 == Slot25Step::None);
    }
    // the other cases of 308, said by the line: 0x0A, 0x0B, a value nobody knows, seed, fixed key
    {
        const struct {
            u8 method;
            bool seed, fixed;
            const char* tail;
        } cases[] = {{0x0A, false, false, "flags 0000000A01030000 why Method (0x18B=0A: slot 0x18, not supported)"},
                     {0x0B, false, false, "flags 0000000B01030000 why Method (0x18B=0B: slot 0x1B, not supported)"},
                     {0x05, false, false, "flags 0000000501030000 why Method (0x18B=05: unknown)"},
                     {0x00, true, false, "flags 0000000001030020 why Seed (0x18F=20)"},
                     {0x00, false, true, "flags 0000000001030001 why FixedKey (0x18F=01)"}};
        for (const auto& k : cases) {
            synth::Opts n;
            n.method = k.method;
            n.seed = k.seed;
            n.fixed_key = k.fixed;
            const synth::Made p = synth::Make(n);
            Run r = Compose1(p.cia, 0, p.cia.size(), KeysOf(p.keys), prepared, kHide, 4096, nullptr, nullptr, &firm.bytes);
            CHECK_EQ(r.compose, kErrChildCrypto);
            CHECK(r.firm_asks == 0 && r.slot25 == Slot25Step::None);
            CHECK(r.line == std::string("guest: child crypto 00040001000F8200 game 00040000000F8200 ") + k.tail);
        }
    }
    // ExefsKeys: which file under which key, and the ExeFS's that are refused
    {
        NcchPlan plan{};
        plan.exefs_at = 0xA00;
        plan.exefs_size = 0x200 + 0x4000;
        u8 h[0x200] = {};
        const auto entry = [&h](int i, const char* name, u32 off, u32 size) {
            std::memcpy(h + 16 * i, name, std::strlen(name));
            StoreLe32(h + 16 * i + 8, off);
            StoreLe32(h + 16 * i + 12, size);
        };
        entry(0, ".code", 0, 0x1001);
        entry(1, "icon", 0x1200, 0x1E00);
        entry(2, "banner", 0x3000, 0x400);
        entry(3, "logo", 0x3400, 0x10);
        h[0xC0 + 9 * 32] = 0x77;
        CHECK(ExefsKeys(h, &plan) == NcchWhy::Ok);
        CHECK_EQ(plan.n_secondary, 2);  // .code and logo; icon and banner under the primary key
        CHECK(plan.secondary[0].at == 0xC00 && plan.secondary[0].size == 0x1200);  // (.code to its end rounded up to 0x200)
        CHECK(plan.secondary[1].at == 0xC00 + 0x3400 && plan.secondary[1].size == 0x200);
        CHECK(plan.code_at == 0xC00 && plan.code_size == 0x1001 && plan.code_hash[0] == 0x77);
        u8 bad[0x200];
        std::memcpy(bad, h, sizeof(bad));
        StoreLe32(bad + 3 * 16 + 8, 0x3408);  // (logo not on 16 bytes)
        CHECK(ExefsKeys(bad, &plan) == NcchWhy::Regions);
        std::memcpy(bad, h, sizeof(bad));
        StoreLe32(bad + 3 * 16 + 8, 0x1000);  // (logo over .code's rounded end)
        CHECK(ExefsKeys(bad, &plan) == NcchWhy::Regions);
        std::memcpy(bad, h, sizeof(bad));
        StoreLe32(bad + 3 * 16 + 12, 0x4000);  // (past the ExeFS)
        CHECK(ExefsKeys(bad, &plan) == NcchWhy::Regions);
        std::memcpy(bad, h, sizeof(bad));
        StoreLe32(bad + 1 * 16 + 8, 0x1010);  // (icon inside .code's span rounded up to 0x200, not inside .code: the review of DPAPP-2e slot25)
        StoreLe32(bad + 1 * 16 + 12, 0x100);
        CHECK(ExefsKeys(bad, &plan) == NcchWhy::Regions);
        std::memcpy(bad, h, sizeof(bad));
        StoreLe32(bad + 2 * 16 + 8, 0x3200);  // (banner under logo's span)
        StoreLe32(bad + 3 * 16 + 8, 0x3100);
        CHECK(ExefsKeys(bad, &plan) == NcchWhy::Regions);
    }
}


// ---- 6d. DPAPP-visible (2026-11-23): the icon and the names of the child HOME lists -----------------------------------------------------

static std::u16string Field(const Bytes& smdh_bytes, u32 at, u32 units) {
    std::u16string t;
    for (u32 i = 0; i < units; ++i) {
        const char16_t u = static_cast<char16_t>(smdh_bytes[at + 2 * i] | (smdh_bytes[at + 2 * i + 1] << 8));
        if (u == 0) {
            break;
        }
        t += u;
    }
    return t;
}
static std::u16string Ascii(const char* s) {
    std::u16string t;
    for (; *s != '\0'; ++s) {
        t += static_cast<char16_t>(static_cast<u8>(*s));
    }
    return t;
}
static void SetName(Bytes& sm, u32 lang, const std::u16string& name) {
    u8* at = sm.data() + smdh::kTitlesAt + lang * smdh::kTitleBytes;
    std::memset(at, 0, smdh::kTitleBytes);
    for (std::size_t i = 0; i < name.size(); ++i) {
        at[2 * i] = static_cast<u8>(name[i]);
        at[2 * i + 1] = static_cast<u8>(name[i] >> 8);
    }
}

static void TestSmdh() {
    std::printf("6d: the visible child's SMDH (DPAPP-visible): names in 16 languages, flags, the band CHILD on both icons\n");
    using namespace smdh;
    // the pixels: Morton order, the tiles of 8x8, every pixel of an icon a place of its own
    CHECK_EQ(Morton(0, 0), 0);
    CHECK_EQ(Morton(1, 0), 1);
    CHECK_EQ(Morton(0, 1), 2);
    CHECK_EQ(Morton(1, 1), 3);
    CHECK_EQ(Morton(2, 0), 4);
    CHECK_EQ(Morton(0, 2), 8);
    CHECK_EQ(Morton(4, 0), 16);
    CHECK_EQ(Morton(0, 4), 32);
    CHECK_EQ(Morton(7, 7), 63);
    CHECK_EQ(PixelAt(48, 8, 0), 64 * 2);           // the second tile of the first row
    CHECK_EQ(PixelAt(48, 0, 8), 6 * 64 * 2);       // the first tile of the second row of six
    CHECK_EQ(PixelAt(24, 0, 8), 3 * 64 * 2);       // (the small icon: three tiles a row)
    CHECK_EQ(PixelAt(48, 47, 47), kLargeBytes - 2);  // (the last pixel of the last tile)
    for (u32 side : {kLargeSide, kSmallSide}) {
        std::vector<int> seen(side * side * 2, 0);
        for (u32 y = 0; y < side; ++y) {
            for (u32 x = 0; x < side; ++x) {
                const u32 at = PixelAt(side, x, y);
                CHECK(at % 2 == 0 && at + 2 <= side * side * 2);
                if (at + 2 <= side * side * 2) {
                    ++seen[at];
                }
            }
        }
        u64 once = 0;
        for (u32 i = 0; i < side * side * 2; i += 2) {
            once += seen[i] == 1 ? 1 : 0;
        }
        CHECK_EQ(once, side * side);  // (a bijection)
    }
    CHECK_EQ(Rgb565(255, 255, 255), 0xFFFF);
    CHECK_EQ(Rgb565(255, 128, 0), 0xFC00);

    // a child's SMDH: the names of the synthetic child, random icons
    synth::Rng rng(77);
    Bytes src = synth::MakeSmdh(rng, 0x145);
    Bytes out(kSize, 0);
    CHECK(BuildChild(src.data(), out.data()));
    CHECK(!BuildChild(src.data(), src.data()));  // (never over itself)
    Bytes bad = src;
    bad[0] = 'X';
    CHECK(!BuildChild(bad.data(), out.data()));
    CHECK(!BuildChild(nullptr, out.data()) && !BuildChild(src.data(), nullptr));
    // the names: every one of the sixteen languages
    for (u32 lang = 0; lang < kLanguages; ++lang) {
        const u32 at = kTitlesAt + lang * kTitleBytes;
        CHECK(Field(out, at + kShortAt, kShortUnits) == u"[Child] Made-up Party");
        const std::u16string want_long = u"Made-up Party\n" + Ascii(lang == kItalian ? kPhraseIt : kPhraseEn);
        CHECK(Field(out, at + kLongAt, kLongUnits) == want_long);
        CHECK(Field(out, at + kPublisherAt, kPublisherUnits) == u"3DS Link");
    }
    CHECK(Field(out, kTitlesAt + kItalian * kTitleBytes + kLongAt, kLongUnits).find(u"Avvialo con 3DS Link") != std::u16string::npos);
    CHECK(Field(out, kTitlesAt + kEnglish * kTitleBytes + kLongAt, kLongUnits).find(u"Open with 3DS Link") != std::u16string::npos);
    // the flags: bit 0 ON whatever the source had, the other bits as they were (0x100, the record of use, among them)
    CHECK_EQ(Le32(out.data() + kFlagsAt), 0x145u);
    for (u32 f : {0x144u, 0x145u, 0u, 0x100u, 0xFFFFFFFEu}) {
        Bytes a = src, b(kSize, 0);
        PutLe32(a.data() + kFlagsAt, f);
        CHECK(BuildChild(a.data(), b.data()));
        CHECK_EQ(Le32(b.data() + kFlagsAt), f | 1u);
        CHECK(((Le32(b.data() + kFlagsAt) ^ f) & ~1u) == 0);
    }
    // nothing else changes: the header, the settings between the titles and the icons, the reserved bytes - and above the band the icons are the game's
    u64 outside = 0;
    for (u32 i = 0; i < kSize; ++i) {
        const bool titles = i >= kTitlesAt && i < kTitlesAt + kLanguages * kTitleBytes, flags = i >= kFlagsAt && i < kFlagsAt + 4,
                   icons = i >= kSmallAt && i < kSize;
        outside += (!titles && !flags && !icons && out[i] != src[i]) ? 1 : 0;
    }
    CHECK_EQ(outside, 0);
    u64 above = 0;
    for (u32 y = 0; y < kLargeBandTop; ++y) {
        for (u32 x = 0; x < kLargeSide; ++x) {
            above += GetPixel(out.data() + kLargeAt, kLargeSide, x, y) != GetPixel(src.data() + kLargeAt, kLargeSide, x, y) ? 1 : 0;
        }
    }
    for (u32 y = 0; y < kSmallBandTop; ++y) {
        for (u32 x = 0; x < kSmallSide; ++x) {
            above += GetPixel(out.data() + kSmallAt, kSmallSide, x, y) != GetPixel(src.data() + kSmallAt, kSmallSide, x, y) ? 1 : 0;
        }
    }
    CHECK_EQ(above, 0);
    // the band: orange all over, the letters white, as many white pixels as the letters have bits
    u32 white_large = 0, white_small = 0, band_large = 0, band_small = 0, bits5 = 0, bits3 = 0;
    for (u32 y = kLargeBandTop; y < kLargeSide; ++y) {
        for (u32 x = 0; x < kLargeSide; ++x) {
            const u16 px = GetPixel(out.data() + kLargeAt, kLargeSide, x, y);
            white_large += px == kLetterColor ? 1 : 0;
            band_large += px == kBandColor ? 1 : 0;
        }
    }
    for (u32 y = kSmallBandTop; y < kSmallSide; ++y) {
        for (u32 x = 0; x < kSmallSide; ++x) {
            const u16 px = GetPixel(out.data() + kSmallAt, kSmallSide, x, y);
            white_small += px == kLetterColor ? 1 : 0;
            band_small += px == kBandColor ? 1 : 0;
        }
    }
    for (u32 l = 0; l < kLetters; ++l) {
        for (u32 r = 0; r < 7; ++r) {
            bits5 += static_cast<u32>(__builtin_popcount(kFont5x7[l][r]));
        }
        for (u32 r = 0; r < 5; ++r) {
            bits3 += static_cast<u32>(__builtin_popcount(kFont3x5[l][r]));
        }
    }
    CHECK_EQ(white_large + band_large, (kLargeSide - kLargeBandTop) * kLargeSide);
    CHECK_EQ(white_large, bits5);
    CHECK_EQ(white_small + band_small, (kSmallSide - kSmallBandTop) * kSmallSide);
    CHECK_EQ(white_small, bits3);
    CHECK(bits5 > 30 && bits3 > 15);  // (a word is drawn: the letters are not empty)
    // the top-left of the C, in the large icon: row 39 has the bits 01110 from column 9 -> white at 10, 11, 12, orange at 9 and 13
    CHECK_EQ(GetPixel(out.data() + kLargeAt, kLargeSide, 9, 39), kBandColor);
    CHECK_EQ(GetPixel(out.data() + kLargeAt, kLargeSide, 10, 39), kLetterColor);
    CHECK_EQ(GetPixel(out.data() + kLargeAt, kLargeSide, 12, 39), kLetterColor);
    CHECK_EQ(GetPixel(out.data() + kLargeAt, kLargeSide, 13, 39), kBandColor);
    CHECK_EQ(GetPixel(out.data() + kLargeAt, kLargeSide, 9, 40), kLetterColor);  // (row 40: 10001)
    // the D's bowl ends at column 9 + 4 * 6 + 3, the last white column of the word in the large icon is 9 + 4 * 6 + 3
    u32 last_white = 0;
    for (u32 y = kLargeBandTop; y < kLargeSide; ++y) {
        for (u32 x = 0; x < kLargeSide; ++x) {
            if (GetPixel(out.data() + kLargeAt, kLargeSide, x, y) == kLetterColor && x > last_white) {
                last_white = x;
            }
        }
    }
    CHECK_EQ(last_white, 9u + 4 * 6 + 4);  // (the D: 11110 / 10001: the 5th column is white from the second row)
    CHECK_EQ(GetPixel(out.data() + kSmallAt, kSmallSide, 2, 18), kLetterColor);  // (the C of the small icon: row 18 is 111)
    CHECK_EQ(GetPixel(out.data() + kSmallAt, kSmallSide, 1, 18), kBandColor);
    CHECK_EQ(GetPixel(out.data() + kSmallAt, kSmallSide, 5, 18), kBandColor);

    // the languages that have no name use the English one, then the first that has, then "Download Play"
    {
        Bytes a = src, b(kSize, 0);
        SetName(a, kItalian, u"");
        SetName(a, 0, u"Japanese name");
        CHECK(BuildChild(a.data(), b.data()));
        CHECK(Field(b, kTitlesAt + kItalian * kTitleBytes + kShortAt, kShortUnits) == u"[Child] Made-up Party");  // (the English one)
        SetName(a, kEnglish, u"");
        CHECK(BuildChild(a.data(), b.data()));
        CHECK(Field(b, kTitlesAt + kItalian * kTitleBytes + kShortAt, kShortUnits) == u"[Child] Japanese name");  // (the first language that has one)
        for (u32 l = 0; l < kLanguages; ++l) {
            SetName(a, l, u"");
        }
        CHECK(BuildChild(a.data(), b.data()));
        CHECK(Field(b, kTitlesAt + 5 * kTitleBytes + kShortAt, kShortUnits) == u"[Child] Download Play");
        CHECK(Field(b, kTitlesAt + 5 * kTitleBytes + kLongAt, kLongUnits) == u"Download Play\n" + Ascii(kPhraseEn));
    }
    // a name too long: the short title keeps 63 units (the tag and 55 of the name), the long one keeps its phrase whole
    {
        Bytes a = src, b(kSize, 0);
        const std::u16string name(63, u'N');
        SetName(a, kEnglish, name);
        CHECK(BuildChild(a.data(), b.data()));
        const std::u16string shortt = Field(b, kTitlesAt + kEnglish * kTitleBytes + kShortAt, kShortUnits);
        CHECK_EQ(shortt.size(), 63);
        CHECK(shortt == u"[Child] " + std::u16string(55, u'N'));
        const std::u16string longt = Field(b, kTitlesAt + kEnglish * kTitleBytes + kLongAt, kLongUnits);
        const std::size_t phrase_len = Ascii(kPhraseEn).size();
        CHECK_EQ(longt.size(), 36 + 1 + phrase_len);  // (the name line is cut to 36 units, the phrase stays whole)
        CHECK(longt.size() <= 127 && longt.size() >= phrase_len + 1);
        CHECK(longt.substr(longt.size() - phrase_len) == Ascii(kPhraseEn));
        CHECK(longt[longt.size() - phrase_len - 1] == u'\n');
        // the field ends with its 0
        CHECK_EQ(b[kTitlesAt + kEnglish * kTitleBytes + kShortAt + 2 * 63], 0);
        CHECK_EQ(b[kTitlesAt + kEnglish * kTitleBytes + kShortAt + 2 * 63 + 1], 0);
        // a pair of surrogates at the cut is never split: 54 letters, then U+1F600 (D83D DE00): the cut is after the 54
        std::u16string pair(54, u'N');
        pair += u"\xD83D\xDE00";
        SetName(a, kEnglish, pair);
        CHECK(BuildChild(a.data(), b.data()));
        const std::u16string cut = Field(b, kTitlesAt + kEnglish * kTitleBytes + kShortAt, kShortUnits);
        CHECK(cut == u"[Child] " + std::u16string(54, u'N'));
        CHECK(cut.back() < 0xD800 || cut.back() > 0xDBFF);
        // and exactly 55 letters fit whole
        SetName(a, kEnglish, std::u16string(55, u'M'));
        CHECK(BuildChild(a.data(), b.data()));
        CHECK(Field(b, kTitlesAt + kEnglish * kTitleBytes + kShortAt, kShortUnits) == u"[Child] " + std::u16string(55, u'M'));
    }
    // the description fits HOME's top screen (about 37-38 characters a line; the console test of 2026-11-23 cut the long phrase): in EVERY language of the SMDH
    // both lines of the long text are 36 UTF-16 units at most, the phrase whole, and a language without its own phrase shows the English one
    {
        CHECK(Ascii(kPhraseEn) == u"Open with 3DS Link");
        CHECK(Ascii(kPhraseIt) == u"Avvialo con 3DS Link");
        CHECK_EQ(Ascii(kPhraseEn).size(), 18);
        CHECK_EQ(Ascii(kPhraseIt).size(), 20);
        Bytes a = src, b(kSize, 0);
        for (const std::u16string& name : {std::u16string(u"Made-up Party"), std::u16string(63, u'W'), std::u16string(u"Short")}) {
            for (u32 l = 0; l < kLanguages; ++l) {
                SetName(a, l, name);
            }
            CHECK(BuildChild(a.data(), b.data()));
            for (u32 lang = 0; lang < kLanguages; ++lang) {
                const std::u16string longt = Field(b, kTitlesAt + lang * kTitleBytes + kLongAt, kLongUnits);
                const std::size_t lf = longt.find(u'\n');
                CHECK(lf != std::u16string::npos);
                CHECK(lf <= 36 && longt.size() - lf - 1 <= 36);  // (each line, at most 36 units)
                CHECK(longt.substr(lf + 1) == Ascii(lang == kItalian ? kPhraseIt : kPhraseEn));  // (Italian its own, all the others the English one)
                CHECK(longt.substr(0, lf) == name.substr(0, 36));
            }
        }
    }
    const smdh::u16 abc[3] = {'a', 'b', 'c'}, lone[2] = {'a', 0xD83D}, pairs[3] = {'a', 0xD83D, 0xDE00};
    CHECK(Trim(abc, 3, 5) == 3 && Trim(abc, 3, 2) == 2 && Trim(lone, 2, 5) == 1 && Trim(pairs, 3, 2) == 1 && Trim(pairs, 3, 3) == 3 && Trim(abc, 0, 4) == 0);
}

// ---- 6e. the child HOME lists, made by the composer (kMark) -----------------------------------------------------------------------------------

static void TestMark() {
    std::printf("6e: the composer's kMark (DPAPP-visible): the SMDH of the ExeFS and of the meta block, the version raised\n");
    const synth::Made m = synth::Make(synth::Opts());
    const Keys keys = KeysOf(m.keys);
    const u64 prepared = 0x000400000F8F8200ull;
    for (std::size_t chunk : {std::size_t(16), std::size_t(4096 + 16), std::size_t(256 * 1024)}) {
        for (u16 add : {static_cast<u16>(0), static_cast<u16>(1), static_cast<u16>(2)}) {
            // the form of the builds now: ONE id, the prepared one, everywhere (am_title = the process's id)
            Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, chunk, nullptr, nullptr, nullptr, prepared, add);
            CHECK_EQ(r.compose, 0);
            CHECK_EQ(r.emit, 0);
            CHECK(r.temp.in_order && r.sink.in_order);
            CheckOutput(m, r.sink.bytes, prepared, false, prepared, true, add);
        }
    }
    // the same with M3c1's two ids (the old form is still made by the tests of the form)
    {
        const u64 am = 0x000400010F8F8200ull;
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, 4096, nullptr, nullptr, nullptr, am, 1);
        CHECK(r.compose == 0 && r.emit == 0);
        CheckOutput(m, r.sink.bytes, prepared, false, am, true, 1);
    }
    // the same child through the three variants: kVisible and kHide are as they were, kMark never is
    {
        Run v = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kVisible, 4096);
        Run h = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096);
        Run k = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, 4096);
        CHECK(v.compose == 0 && h.compose == 0 && k.compose == 0);
        CHECK(v.sink.bytes != k.sink.bytes && h.sink.bytes != k.sink.bytes && v.sink.bytes != h.sink.bytes);
    }
    // refusals: both kMark and kHide, kFixCrr, a version that cannot be raised, a child with no icon, an icon whose hash does not hold
    CHECK_EQ(Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark | kHide, 4096).compose, kErrVariant);
    CHECK_EQ(Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark | kFixCrr, 4096).compose, kErrVariant);
    {
        synth::Opts o;
        o.version = 0xFFFF;
        const synth::Made top = synth::Make(o);
        const Keys tk = KeysOf(top.keys);
        CHECK_EQ(Compose1(top.cia, 0, top.cia.size(), tk, prepared, kMark, 4096, nullptr, nullptr, nullptr, prepared, 1).compose, kErrVariant);
        CHECK_EQ(Compose1(top.cia, 0, top.cia.size(), tk, prepared, kMark, 4096, nullptr, nullptr, nullptr, prepared, 0).compose, 0);  // (no raise: it is made)
        o.version = 0xFFFE;
        const synth::Made near_top = synth::Make(o);
        const Keys nk = KeysOf(near_top.keys);
        CHECK_EQ(Compose1(near_top.cia, 0, near_top.cia.size(), nk, prepared, kMark, 4096, nullptr, nullptr, nullptr, prepared, 1).compose, 0);
        CHECK_EQ(Compose1(near_top.cia, 0, near_top.cia.size(), nk, prepared, kMark, 4096, nullptr, nullptr, nullptr, prepared, 2).compose, kErrVariant);
    }
    {
        synth::Opts o;
        o.icon = false;
        o.rng = 5;
        const synth::Made none = synth::Make(o);
        CHECK_EQ(Compose1(none.cia, 0, none.cia.size(), KeysOf(none.keys), prepared, kMark, 4096).compose, kErrCannotHide);
    }
    // the words of the refusal: the icon, never "hidden"
    CHECK(std::string(Phrase(kErrCannotHide)).find("icon") != std::string::npos && std::string(Phrase(kErrCannotHide)).find("hidden") == std::string::npos);
    // the list of patches: a region is applied over the bytes, a small patch over the region, in every chunking; ShaPatched sees both
    {
        PatchList list;
        Bytes region(100, 0xAA);
        CHECK(list.AddRegion(10, 100, region.data()));
        const u8 one = 0x55;
        CHECK(list.Add(20, &one, 1));
        Bytes whole(200, 0);
        ApplyPatches(list, 0, whole.data(), whole.size());
        CHECK(whole[9] == 0 && whole[10] == 0xAA && whole[19] == 0xAA && whole[20] == 0x55 && whole[21] == 0xAA && whole[109] == 0xAA && whole[110] == 0);
        for (std::size_t piece : {std::size_t(1), std::size_t(7), std::size_t(64)}) {
            Bytes parts(200, 0);
            for (std::size_t at = 0; at < parts.size(); at += piece) {
                ApplyPatches(list, at, parts.data() + at, std::min(piece, parts.size() - at));
            }
            CHECK(parts == whole);
        }
        u8 h1[32], h2[32];
        const Bytes zeros(200, 0);
        ShaPatched(zeros.data(), 0, 200, list, h1);
        sha256(whole.data(), whole.size(), h2);
        CHECK(std::memcmp(h1, h2, 32) == 0);
        CHECK(list.AddRegion(150, 10, region.data()) && !list.AddRegion(160, 10, region.data()) && list.lost);  // (two regions at most)
        PatchList empty;
        CHECK(!empty.AddRegion(0, 0, region.data()) && empty.lost);
        PatchList none;
        CHECK(!none.AddRegion(0, 5, nullptr) && none.lost);
    }
}

// ---- 10. the words --------------------------------------------------------------------------------------------------------------------

// ---- 6f. 3DS Link's banner in the ExeFS of the marked child (DPAPP-visible-2) ----------------------------------------------------------------

static u64 UpTo(u64 x, u64 a) {
    return (x + a - 1) / a * a;
}

/// A made-up banner of `n` bytes: the magic of a CBMD, then noise.
static Bytes MadeUpBanner(std::size_t n, u64 seed) {
    synth::Rng rng(seed);
    Bytes b(n, 0);
    rng.Fill(b.data(), n);
    std::memcpy(b.data(), "CBMD", 4);
    return b;
}

/// The ExeFS of a plain content, read as a reader that knows only the format: every entry is aligned, lies inside the ExeFS, and holds the hash the header has for it; the
/// ExeFS ends where its last file does (rounded up to 0x200). The names go to `names` (entry order).
static void CheckExefsWhole(const Bytes& c, std::vector<std::string>* names) {
    const u64 at = static_cast<u64>(L32(c, 0x1A0)) * 0x200, size = static_cast<u64>(L32(c, 0x1A4)) * 0x200;
    u64 end = 0;
    for (u64 i = 0; i < 10; ++i) {
        const u64 e = at + 16 * i;
        if (c[e] == 0) {
            continue;
        }
        const u64 off = L32(c, e + 8), n = L32(c, e + 12);
        CHECK(off % 0x200 == 0 && 0x200 + off + n <= size);
        CHECK(ShaIs(c, at + 0x200 + off, static_cast<std::size_t>(n), c, at + 0xC0 + (9 - i) * 32));
        end = std::max(end, off + UpTo(n, 0x200));
        std::string name;
        for (u64 k = 0; k < 8 && c[e + k] != 0; ++k) {
            name += static_cast<char>(c[e + k]);
        }
        names->push_back(name);
    }
    CHECK_EQ(0x200 + end, size);
}

/// `with` (the marked child composed with `banner`) against `without` (the same child, composed with none, that CheckOutput has held): the content is longer by the banner's
/// room, and the only differences are the banner's - the NCCH header's three sizes and places, the new ExeFS entry and its hash, the ExeFS header's hash, the banner and the
/// zeros after it, the RomFS moved whole; the CIA header's and the TMD's content size and the hashes that hang from it; nothing else.
static void CheckBannerOutput(const synth::Made& m, const Bytes& with, const Bytes& without, const Bytes& banner, bool has_romfs) {
    const u64 room = UpTo(banner.size(), 0x200), delta = UpTo(room, 0x1000);
    CHECK_EQ(with.size(), without.size() + delta);
    if (with.size() != without.size() + delta) {
        return;
    }
    const u64 old_size = m.plain.size(), new_size = old_size + delta;
    const u64 P = m.exefs_at + m.exefs_size;
    // the CIA header: only the content size
    CHECK_EQ(L64(with, 0x18), new_size);
    CHECK(std::memcmp(with.data(), without.data(), 0x18) == 0 && std::memcmp(with.data() + 0x20, without.data() + 0x20, m.cert_at - 0x20) == 0);
    // the certificates and the ticket as they were
    CHECK(std::memcmp(with.data() + m.cert_at, without.data() + m.cert_at, m.tmd_at - m.cert_at) == 0);
    // the TMD: the content size, and what hangs from it; nothing else
    const u64 b = m.tmd_at + 4 + 0x13C, info = b + 0xC4, chunk = info + 0x900;
    CHECK_EQ(B64(with, chunk + 8), new_size);
    CHECK(ShaIs(with, info, 0x900, with, b + 0xA4));
    CHECK(ShaIs(with, chunk, 0x30, with, info + 4));
    CHECK(ShaIs(with, m.content_at, static_cast<std::size_t>(new_size), with, chunk + 0x10));
    u64 tmd_other = 0;
    for (u64 i = 0; i < m.tmd.size(); ++i) {
        const u64 at = m.tmd_at + i;
        const bool hanging = (at >= chunk + 8 && at < chunk + 0x30) || (at >= info + 4 && at < info + 0x24) || (at >= b + 0xA4 && at < b + 0xC4);
        tmd_other += (!hanging && with[at] != without[at]) ? 1 : 0;
    }
    CHECK_EQ(tmd_other, 0);
    // the content
    const Bytes c1(with.begin() + static_cast<std::ptrdiff_t>(m.content_at), with.begin() + static_cast<std::ptrdiff_t>(m.content_at + new_size));
    const Bytes c0(without.begin() + static_cast<std::ptrdiff_t>(m.content_at), without.begin() + static_cast<std::ptrdiff_t>(m.content_at + old_size));
    CHECK_EQ(static_cast<u64>(L32(c1, 0x104)) * 0x200, new_size);
    CHECK_EQ(static_cast<u64>(L32(c1, 0x1A4)) * 0x200, m.exefs_size + room);
    CHECK_EQ(static_cast<u64>(L32(c1, 0x1B0)) * 0x200, has_romfs ? m.romfs_at + delta : 0);
    // the first free entry of the ExeFS header takes the banner: its name, its offset (the end of the ExeFS's data) and its size
    u64 slot = 10;
    for (u64 i = 0; i < 10 && slot == 10; ++i) {
        slot = c0[m.exefs_at + 16 * i] == 0 ? i : 10;
    }
    CHECK(slot < 10);
    const u64 entry = m.exefs_at + 16 * slot;
    CHECK(std::memcmp(c1.data() + entry, "banner\0\0", 8) == 0);
    CHECK_EQ(L32(c1, entry + 8), m.exefs_size - 0x200);
    CHECK_EQ(L32(c1, entry + 12), banner.size());
    CHECK(ShaIs(banner, 0, banner.size(), c1, m.exefs_at + 0xC0 + (9 - slot) * 32));
    CHECK(ShaIs(c1, m.exefs_at, 0x200, c1, 0x1C0));
    // the banner itself, and zeros to the end of its room; the gap and the RomFS after them as they were
    CHECK(std::memcmp(c1.data() + P, banner.data(), banner.size()) == 0);
    u64 not_zero = 0;
    for (u64 i = P + banner.size(); i < P + delta; ++i) {
        not_zero += c1[i] != 0 ? 1 : 0;
    }
    CHECK_EQ(not_zero, 0);
    CHECK(std::memcmp(c1.data() + P + delta, c0.data() + P, static_cast<std::size_t>(old_size - P)) == 0);
    // before the banner: as it was but for the changes of the headers
    std::vector<std::pair<u64, u64>> changed = {{0x104, 4}, {0x1A4, 4}, {entry, 16}, {m.exefs_at + 0xC0 + (9 - slot) * 32, 32}, {0x1C0, 32}};
    if (has_romfs) {
        changed.push_back({0x1B0, 4});
    }
    u64 other = 0;
    for (u64 i = 0; i < P; ++i) {
        bool in = false;
        for (const auto& r : changed) {
            in = in || (i >= r.first && i < r.first + r.second);
        }
        other += (!in && c1[i] != c0[i]) ? 1 : 0;
    }
    CHECK_EQ(other, 0);
    // the RomFS is where the header says, whole, and its hash holds
    if (has_romfs) {
        CHECK(ShaIs(c1, m.romfs_at + delta, 0x200, c1, 0x1E0));
        CHECK(std::memcmp(c1.data() + m.romfs_at + delta, "IVFC", 4) == 0);
    }
    // the ExeFS read as the format says
    std::vector<std::string> names;
    CheckExefsWhole(c1, &names);
    CHECK(std::find(names.begin(), names.end(), "banner") != names.end());
    // the padding after the content and the meta block, at their new place
    const u64 meta_at = m.content_at + UpTo(new_size, 64);
    CHECK_EQ(with.size(), meta_at + m.meta.size());
    for (u64 i = m.content_at + new_size; i < meta_at; ++i) {
        if (with[i] != 0) {
            CHECK(!"the padding after the content is not zeros");
            break;
        }
    }
    CHECK(std::equal(with.begin() + static_cast<std::ptrdiff_t>(meta_at), with.end(), without.begin() + static_cast<std::ptrdiff_t>(m.meta_at)));
}

static void TestBanner() {
    std::printf("6f: 3DS Link's banner in the ExeFS of the marked child (DPAPP-visible-2): the ExeFS, the NCCH header, the hashes, the CIA, at every chunk\n");
    const u64 prepared = 0x000400000F8F8200ull;
    const u16 add = 2;
    // the child of the generator, every chunk size (one cutting the ExeFS's end - 4096 + 16 - and one that holds the whole), every banner size (a whole number of units, one
    // byte over, an odd one, the size of the app's own banner)
    {
        const synth::Made m = synth::Make(synth::Opts());
        const Keys keys = KeysOf(m.keys);
        Run none = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, 4096, nullptr, nullptr, nullptr, prepared, add);
        CHECK(none.compose == 0 && none.emit == 0 && none.banner == BannerState::None && none.banner_delta == 0);
        CheckOutput(m, none.sink.bytes, prepared, false, prepared, true, add);
        for (const std::size_t size : {std::size_t(0x200), std::size_t(0x1000), std::size_t(0x1001), std::size_t(0x2345), std::size_t(159876)}) {
            const Bytes banner = MadeUpBanner(size, 7 + size);
            std::string md5;
            Bytes first;
            for (const std::size_t chunk : {std::size_t(16), std::size_t(4096 + 16), std::size_t(256 * 1024)}) {
                Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, chunk, nullptr, nullptr, nullptr, prepared, add, &banner);
                CHECK_EQ(r.compose, 0);
                CHECK_EQ(r.emit, 0);
                CHECK(r.temp.in_order && r.sink.in_order);
                CHECK(r.banner == BannerState::Added && r.banner_delta == UpTo(UpTo(size, 0x200), 0x1000));
                CheckBannerOutput(m, r.sink.bytes, none.sink.bytes, banner, true);
                if (md5.empty()) {
                    md5 = r.sink.md5.Hex();
                    first = r.sink.bytes;
                } else {
                    CHECK(first.size() == r.sink.bytes.size());
                    for (std::size_t i = 0; i < first.size() && i < r.sink.bytes.size(); ++i) {
                        if (first[i] != r.sink.bytes[i]) {
                            std::fprintf(stderr, "  chunk %zu, banner %zu: first difference at 0x%zX\n", chunk, size, i);
                            CHECK(!"the output depends on the chunk");
                            break;
                        }
                    }
                }
            }
        }
    }
    // a child with no RomFS: the banner ends the content (nothing after the ExeFS moves)
    {
        synth::Opts o;
        o.romfs_units = 0;
        const synth::Made m = synth::Make(o);
        const Keys keys = KeysOf(m.keys);
        const Bytes banner = MadeUpBanner(0x1234, 3);
        Run none = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, 4096, nullptr, nullptr, nullptr, prepared, add);
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, 4096, nullptr, nullptr, nullptr, prepared, add, &banner);
        CHECK(none.compose == 0 && r.compose == 0 && r.emit == 0 && r.temp.in_order && r.banner == BannerState::Added);
        CheckBannerOutput(m, r.sink.bytes, none.sink.bytes, banner, false);
    }
    // method 1 (the secondary key for .code and the logo, the primary one for the icon and the banner): the banner goes in plain next to them, the layer is as it was
    {
        synth::Opts o;
        o.method = 1;
        o.logo = true;
        o.rng = 11;
        const synth::Made m = synth::Make(o);
        const Keys keys = KeysOf(m.keys);
        const synth::Firm firm = synth::MakeFirm(m.keys.slot25_x, synth::FirmOpts());
        const Bytes banner = MadeUpBanner(0x2345, 5);
        for (const std::size_t chunk : {std::size_t(16), std::size_t(4096 + 16), std::size_t(256 * 1024)}) {
            Run none = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, chunk, nullptr, nullptr, &firm.bytes, prepared, add);
            Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, chunk, nullptr, nullptr, &firm.bytes, prepared, add, &banner);
            CHECK(none.compose == 0 && none.emit == 0 && r.compose == 0 && r.emit == 0 && r.temp.in_order && r.banner == BannerState::Added);
            CHECK(r.slot25 == Slot25Step::Found);
            CheckBannerOutput(m, r.sink.bytes, none.sink.bytes, banner, true);
        }
    }
    // a child that has a banner of its own keeps it: nothing is inserted, the output is the one with none asked for
    {
        synth::Opts o;
        o.method = 1;
        o.banner = true;
        o.logo = true;
        o.rng = 11;
        const synth::Made m = synth::Make(o);
        const Keys keys = KeysOf(m.keys);
        const synth::Firm firm = synth::MakeFirm(m.keys.slot25_x, synth::FirmOpts());
        const Bytes banner = MadeUpBanner(0x2345, 5);
        Run none = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, 4096, nullptr, nullptr, &firm.bytes, prepared, add);
        Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, 4096, nullptr, nullptr, &firm.bytes, prepared, add, &banner);
        CHECK(none.compose == 0 && r.compose == 0 && r.emit == 0 && r.banner == BannerState::Kept && r.banner_delta == 0);
        CHECK(r.sink.bytes == none.sink.bytes && r.sink.bytes.size() == m.cia.size());
    }
    // a banner that is not one (no CBMD), one too large, none at all: the child is as it was, and it is said (Skipped / None); the variants that do not mark ignore it
    {
        const synth::Made m = synth::Make(synth::Opts());
        const Keys keys = KeysOf(m.keys);
        Run none = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, 4096, nullptr, nullptr, nullptr, prepared, add);
        Bytes notbanner = MadeUpBanner(0x2000, 1);
        notbanner[0] = 'X';
        const Bytes huge = MadeUpBanner(kBannerMax + 1, 2);
        const Bytes* const bads[2] = {&notbanner, &huge};
        for (const Bytes* bad : bads) {
            Run r = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, 4096, nullptr, nullptr, nullptr, prepared, add, bad);
            CHECK(r.compose == 0 && r.emit == 0 && r.banner == BannerState::Skipped && r.banner_delta == 0 && r.sink.bytes == none.sink.bytes);
        }
        const Bytes banner = MadeUpBanner(0x2000, 3);
        Run hidden = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096, nullptr, nullptr, nullptr, 0, 0, &banner);
        Run hidden0 = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kHide, 4096);
        CHECK(hidden.compose == 0 && hidden.banner == BannerState::None && hidden.sink.bytes == hidden0.sink.bytes);
        // a cancel in the middle of the stream, past the banner: nothing is emitted, and no write of the work file went out of order
        u64 stop_at = m.exefs_at + m.exefs_size + 0x100;
        Run c = Compose1(m.cia, 0, m.cia.size(), keys, prepared, kMark, 4096, &CancelAt, &stop_at, nullptr, prepared, add, &banner);
        CHECK(c.compose == kErrCancel && c.emit == -1 && c.temp.in_order);
    }
    // PlanBanner alone, on headers that are not makerom's: the banner never goes where it would break the child
    {
        u8 ncch[0x200] = {}, exefs[0x200] = {};
        NcchPlan plan{};
        plan.exefs_at = 0xA00;
        plan.exefs_size = 0x4200;
        plan.romfs_at = 0x4C00;
        plan.romfs_size = 0x10000;
        std::memcpy(exefs, ".code\0\0\0", 8);
        StoreLe32(exefs + 8, 0);
        StoreLe32(exefs + 12, 0x400);
        std::memcpy(exefs + 16, "icon\0\0\0\0", 8);
        StoreLe32(exefs + 16 + 8, 0x400);
        StoreLe32(exefs + 16 + 12, 0x3800);
        const Bytes banner = MadeUpBanner(0x3000, 9);
        BannerPlan bp;
        PlanBanner(ncch, exefs, plan, 0x14C00, banner.data(), static_cast<u32>(banner.size()), &bp);
        CHECK(bp.state == BannerState::Added && bp.at == 0x4C00 && bp.delta == 0x3000 && bp.slot == 2 && bp.rel_off == 0x4000 && bp.size == 0x3000);
        CHECK(bp.has_romfs && bp.units_total == (0x14C00 + 0x3000) / 0x200 && bp.units_exefs == (0x4200 + 0x3000) / 0x200 && bp.units_romfs == (0x4C00 + 0x3000) / 0x200);
        PlanBanner(ncch, exefs, plan, 0x14C00, nullptr, 0, &bp);
        CHECK(bp.state == BannerState::None);
        PlanBanner(ncch, exefs, plan, 0x14C00, banner.data(), 0, &bp);
        CHECK(bp.state == BannerState::None);
        // ten entries: no free slot
        u8 full[0x200];
        std::memcpy(full, exefs, sizeof(full));
        for (int i = 2; i < 10; ++i) {
            std::memcpy(full + 16 * i, "file\0\0\0\0", 8);
            StoreLe32(full + 16 * i + 8, 0);
            StoreLe32(full + 16 * i + 12, 0x10);
        }
        PlanBanner(ncch, full, plan, 0x14C00, banner.data(), static_cast<u32>(banner.size()), &bp);
        CHECK(bp.state == BannerState::Skipped);
        // a file that ends after the ExeFS does (a header that lies)
        u8 lie[0x200];
        std::memcpy(lie, exefs, sizeof(lie));
        StoreLe32(lie + 16 + 12, 0x40000);
        PlanBanner(ncch, lie, plan, 0x14C00, banner.data(), static_cast<u32>(banner.size()), &bp);
        CHECK(bp.state == BannerState::Skipped);
        // the RomFS before the end of the ExeFS; the plain region or the logo after the ExeFS's start
        NcchPlan odd = plan;
        odd.romfs_at = 0x2000;
        PlanBanner(ncch, exefs, odd, 0x14C00, banner.data(), static_cast<u32>(banner.size()), &bp);
        CHECK(bp.state == BannerState::Skipped);
        u8 head2[0x200];
        std::memcpy(head2, ncch, sizeof(head2));
        StoreLe32(head2 + 0x190, 0x30);  // the plain region at 0x6000 (media units 0x30), after the ExeFS's start
        StoreLe32(head2 + 0x194, 1);
        PlanBanner(head2, exefs, plan, 0x14C00, banner.data(), static_cast<u32>(banner.size()), &bp);
        CHECK(bp.state == BannerState::Skipped);
        std::memcpy(head2, ncch, sizeof(head2));
        StoreLe32(head2 + 0x198, 2);  // a logo region before the ExeFS: fine
        StoreLe32(head2 + 0x19C, 1);
        PlanBanner(head2, exefs, plan, 0x14C00, banner.data(), static_cast<u32>(banner.size()), &bp);
        CHECK(bp.state == BannerState::Added);
        // a content that would pass 4 GiB
        PlanBanner(ncch, exefs, plan, 0xFFFFF000ull, banner.data(), static_cast<u32>(banner.size()), &bp);
        CHECK(bp.state == BannerState::Skipped);
        // an ExeFS with a "banner" already: kept; the entries of a name that only begins like it are not
        u8 own[0x200];
        std::memcpy(own, exefs, sizeof(own));
        std::memcpy(own + 32, "banner\0\0", 8);
        PlanBanner(ncch, own, plan, 0x14C00, banner.data(), static_cast<u32>(banner.size()), &bp);
        CHECK(bp.state == BannerState::Kept);
        std::memcpy(own + 32, "bannerx\0", 8);
        StoreLe32(own + 32 + 8, 0x3C00);
        StoreLe32(own + 32 + 12, 0x10);
        PlanBanner(ncch, own, plan, 0x14C00, banner.data(), static_cast<u32>(banner.size()), &bp);
        CHECK(bp.state == BannerState::Added && bp.slot == 3);
    }
}

static void TestWords() {
    std::printf("10: every result has its words\n");
    const std::string fallback = Phrase(-1);
    for (int e = kErrFirst; e <= kErrLast; ++e) {
        CHECK(std::string(Phrase(e)) != fallback);
        CHECK(std::strlen(Advice(e)) > 0);
        CHECK(std::strlen(Phrase(e)) < 80 && std::strlen(Advice(e)) < 90);
    }
    CHECK(std::string(Phrase(kErrTitleKey)).find("boot9.bin") != std::string::npos);  // (a wrong title key means a wrong boot9.bin: the critic's finding 12)
    CHECK(!CanTryAgain(kErrCannotHide) && !CanTryAgain(kErrTitleKey) && CanTryAgain(kErrNoSpace));
    CHECK(std::string(Advice(kErrTooMany)) == "Remove some guests in Download Play > Enable games.");  // (the build 2e: the page's name now)
    CHECK(std::string(Phrase(kErrChildCrypto)) == "The guest is locked in a way 3DS Link could not open (see the log).");  // (DPAPP-2e slot25 rev)
    CHECK(std::string(Advice(kErrChildCrypto)) == "Start Luma3DS from sd:/boot.firm and try again; if it fails, join with your own copy.");
    // (the final review of 1.1.4) a card's route F: FS's "not found" (lvl 25, sum 4, mod 17, desc 120; any level) is "no child", remembered;
    // every other refusal - another description, summary or module, success - is "no source", tried again (written out, not the code's masks)
    const u32 not_found = (25u << 27) | (4u << 21) | (17u << 10) | 120u;
    CHECK_EQ(not_found, 0xC8804478u);
    CHECK_EQ(CardRouteFRefused(not_found), kErrNoChild);
    CHECK_EQ(CardRouteFRefused((27u << 27) | (4u << 21) | (17u << 10) | 120u), kErrNoChild);
    CHECK_EQ(CardRouteFRefused(not_found + 1), kErrNoSource);             // (desc 121)
    CHECK_EQ(CardRouteFRefused((25u << 27) | (5u << 21) | (17u << 10) | 120u), kErrNoSource);  // (another summary)
    CHECK_EQ(CardRouteFRefused((25u << 27) | (4u << 21) | (16u << 10) | 120u), kErrNoSource);  // (another module)
    CHECK_EQ(CardRouteFRefused(0xD8A0A3F9u), kErrNoSource);
    CHECK_EQ(CardRouteFRefused(0u), kErrNoSource);
}

// ---- 11. the private files of the working tree ----------------------------------------------------------------------------------------

static bool ReadFile(const char* path, Bytes* out) {
    FILE* f = std::fopen(path, "rb");
    if (f == nullptr) {
        return false;
    }
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    out->assign(n > 0 ? static_cast<std::size_t>(n) : 0, 0);
    const bool ok = n > 0 && std::fread(out->data(), 1, out->size(), f) == out->size();
    std::fclose(f);
    return ok;
}

static void TestRealFiles() {
    std::printf("11: the child of Island Tour against the PC's V2vis, V2, M3c1 and M3a (private files, read where they are)\n");
    const char* kSource = "analysis/island-tour-2026-11-13/figlio/romfs/00040001000f8200.cia";
    const char* kBoot9 = "../keys/boot9.bin";
    // (the build 2f) the third: the hidden form M3c1 - AM's id 000400010F8F8200 (prova-2e-2026-11-19/prova-pc/varianti, made by componi_m3.py from
    // IT-V2 and again by componi_figlio.py from the child's own CIA: the same md5); V2 stays the oracle of the old form, the fallback's
    // (the build 2h) the fourth: the form made now, M3a - ONE id 000400100F8F8200 in the ticket, the TMD, the NCCH and the exheader
    // (prova-2e-2026-11-19/prova-pc/varianti/IT-M3a.cia, made by componi_m3.py from IT-V2; componi_figlio.py of the build 2h makes it again from the
    // child's own CIA with the same md5, and leggi_cia.py, which shares no code with either, reads every id of it as 000400100F8F8200)
    // (DPAPP-visible, 2026-11-23) the fifth: the form made now - ONE id 000400000F8F8200 everywhere, the SMDH of the visible child ("[Child] ...", the band
    // CHILD), the version raised by one. No PC tool made it: analysis/figlio-visibile-2026-11-23/verifiche/dump_figlio.cpp (the app's composer, in a program
    // of its own - a test never writes the game's bytes) wrote it and leggi_figlio.py read it with no code of the app's; its md5 here is the one that was read
    // (DPAPP-visible-2, 2026-11-23) the sixth: the child of the composer 6 - the same, the version raised by two, the short phrase, and 3DS Link's banner (the app's resource
    // ConfigApp/data/banner.bin) in its ExeFS, the content 0x28000 bytes longer. dump_figlio.cpp made it, leggi_figlio.py read it (the ExeFS file by file, the RomFS, the hashes, the banner
    // byte for byte) and `ctrtool --verify` checked it. The fifth is the composer 5's own (the build 9fd0c381's, now with the short phrase of composer 6's text: the md5 moved with it).
    const char* const kOracles[6] = {"analysis/piano-1.1.4-2026-11-15/home-figlio-2026-11-18/varianti/IT-V2vis.cia",
                                     "analysis/piano-1.1.4-2026-11-15/home-figlio-2026-11-18/varianti/IT-V2.cia",
                                     "analysis/piano-1.1.4-2026-11-15/prova-2e-2026-11-19/prova-pc/varianti/IT-M3c1.cia",
                                     "analysis/piano-1.1.4-2026-11-15/prova-2e-2026-11-19/prova-pc/varianti/IT-M3a.cia",
                                     "analysis/figlio-visibile-2026-11-23/verifiche/IT-visibile.cia",
                                     "analysis/figlio-visibile-2026-11-23/verifiche/IT-visibile-banner.cia"};
    const char* const kMd5[6] = {"a3774a9d6e22d4bc221afdfefef78a24", "50482992c22b89727dca37491a6c23c8", "9896d8d132208da5d63fb13ad62aa83f",
                                 "0709e310f52fe9e64c27ba521986f1f8", "b29d3766653300d39677cc382c30b747", "64b31f42068f8fa9247a7d9aa4075fc3"};
    const char* const kNames[6] = {"V2vis (visible)", "V2 (hidden)    ", "M3c1 (hidden)  ", "M3a (hidden)   ", "marked c5      ", "marked c6+banner"};
    Bytes source, boot9;
    if (!ReadFile(kSource, &source) || !ReadFile(kBoot9, &boot9)) {
        std::printf("   *** TestRealFiles SKIPPED: %s or %s is not here (a published tree has neither): the md5 of V2vis and V2 were NOT checked ***\n",
                    kSource, kBoot9);
        return;
    }
    Keys keys;
    const int keyed = ComposeKeys(boot9.data(), boot9.size(), &keys);
    Wipe(boot9.data(), boot9.size());
    CHECK_EQ(keyed, 0);
    const u64 prepared = azl::title_rules::PreparedOf(0x00040000000F8200ull);
    CHECK_EQ(prepared, 0x000400000F8F8200ull);
    Bytes banner;
    const bool banner_here = ReadFile("ConfigApp/data/banner.bin", &banner) && banner.size() > 4 && std::memcmp(banner.data(), "CBMD", 4) == 0;
    if (!banner_here) {
        std::printf("   *** the sixth oracle (the banner in the ExeFS) SKIPPED: ConfigApp/data/banner.bin is not here (DlpLink/tools/make_banner.sh makes it) ***\n");
    }
    for (int v = 0; v < (banner_here ? 6 : 5); ++v) {
        const u8 variant = v == 0 ? kVisible : (v >= 4 ? kMark : kHide);
        const u64 am = v == 2 ? 0x000400010F8F8200ull : (v == 3 ? 0x000400100F8F8200ull : 0);
        // (the build 2h) the system form: the process's id (the exheader's) is the system id too - what dlp_guest_run.cpp gives the composer
        const u64 process = v == 3 ? azl::title_rules::PreparedSystemOf(prepared) : prepared;
        CHECK(v != 3 || process == am);
        Run r = Compose1(source, 0, source.size(), keys, process, variant, 256 * 1024, nullptr, nullptr, nullptr, am, v == 4 ? VersionAdd(5) : (v == 5 ? VersionAdd(6) : 0), v == 5 ? &banner : nullptr);
        CHECK_EQ(r.compose, 0);
        CHECK_EQ(r.emit, 0);
        const std::string md5 = r.sink.md5.Hex();
        CHECK(md5 == kMd5[v]);
        Bytes oracle;
        if (ReadFile(kOracles[v], &oracle)) {
            u64 differ = oracle.size() == r.sink.bytes.size() ? 0 : 1;
            for (std::size_t i = 0; differ == 0 && i < oracle.size(); ++i) {
                differ += oracle[i] != r.sink.bytes[i] ? 1 : 0;
            }
            CHECK_EQ(differ, 0);
            std::printf("   %s: %zu bytes, md5 %s, %s the PC's %s byte for byte\n", kNames[v], r.sink.bytes.size(), md5.c_str(),
                        differ == 0 ? "the same as" : "NOT the same as", kOracles[v]);
        } else {
            std::printf("   %s: md5 %s (%s), the oracle file is not here to compare byte for byte\n", kNames[v], md5.c_str(),
                        md5 == kMd5[v] ? "the PC's" : "NOT the PC's");
        }
    }
    Wipe(&keys, sizeof(keys));
}

int main() {
    TestAes();
    TestKeys();
    TestIds();
    TestRefusals();
    TestChain();
    TestTwoIds();
    TestSystemForm();
    TestSmdh();
    TestMark();
    TestBanner();
    TestWords();
    TestSlot25();
    TestRealFiles();
    std::printf("dlp_guest_test: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
