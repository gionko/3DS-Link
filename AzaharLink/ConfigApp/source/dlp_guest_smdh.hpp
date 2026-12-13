// The icon and the names of a prepared Download Play child, as HOME shows them (DPAPP-visible, 2026-11-23, analysis/figlio-visibile-2026-11-23/PIANO.md).
// The child is now a normal application of the SD card (ONE id 00040000|0F8xxxxx, the form kFormApplication): HOME lists it next to the game, so it
// must be told apart at a glance - the game's own icon with a band "CHILD" in its lower part, the name "[Child] <game>" in every language, and a long
// description that says it is the game's Download Play child, to start from 3DS Link > Download Play.
// The pure part of that (no libctru, no heap, no file): the layout of an SMDH (3dbrew SMDH: 0x08 sixteen titles of 0x200 bytes - short 0x80, long 0x100,
// publisher 0x80, UTF-16LE -, 0x2028 the flags, 0x2040 the 24x24 icon, 0x24C0 the 48x48 one: RGB565 little-endian in tiles of 8x8, each tile in Morton
// order), the drawing of the band, the names. BuildChild(source, out) makes the 0x36C0 bytes the composer (dlp_guest_logic.hpp MarkPatches) puts in the
// ExeFS's "icon" and in the CIA's meta block. Tests/settings_test/dlp_guest_test.cpp holds every byte of it.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace dlpguest {
namespace smdh {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;

constexpr u32 kSize = 0x36C0;
constexpr u32 kTitlesAt = 0x08;     ///< sixteen titles, one after the other
constexpr u32 kLanguages = 16;      ///< 12 of the system (0 JP, 1 EN, 2 FR, 3 DE, 4 IT, 5 ES, 6 ZH-S, 7 KO, 8 NL, 9 PT, 10 RU, 11 ZH-T) and 4 reserved
constexpr u32 kEnglish = 1, kItalian = 4;
constexpr u32 kTitleBytes = 0x200;  ///< one language: short, long, publisher
constexpr u32 kShortAt = 0x00, kLongAt = 0x80, kPublisherAt = 0x180;  ///< in a title
constexpr u32 kShortUnits = 0x40, kLongUnits = 0x80, kPublisherUnits = 0x40;  ///< UTF-16 units, the terminating 0 included
constexpr u32 kFlagsAt = 0x2028;
constexpr u32 kFlagVisible = 0x0001;      ///< bit 0: HOME lists the application (off: the title is hidden)
constexpr u32 kFlagRecordUsage = 0x0100;  ///< bit 8: HOME records the use (never changed here: the child keeps what it has)
constexpr u32 kSmallAt = 0x2040, kSmallSide = 24, kSmallBytes = 0x480;
constexpr u32 kLargeAt = 0x24C0, kLargeSide = 48, kLargeBytes = 0x1200;
static_assert(kSmallAt + kSmallBytes == kLargeAt && kLargeAt + kLargeBytes == kSize, "the two icons end the SMDH");
static_assert(kTitlesAt + kLanguages * kTitleBytes == 0x2008, "the titles end where the settings begin");

inline u32 Le32(const u8* p) {
    return static_cast<u32>(p[0]) | (static_cast<u32>(p[1]) << 8) | (static_cast<u32>(p[2]) << 16) | (static_cast<u32>(p[3]) << 24);
}
inline void PutLe32(u8* p, u32 v) {
    for (int i = 0; i < 4; ++i) {
        p[i] = static_cast<u8>(v >> (8 * i));
    }
}

// ---- the pixels ------------------------------------------------------------------------------------------------------------------------

/// The index of (x, y) inside an 8x8 tile in Morton order (the bits of x and y interleaved, x's lowest).
constexpr u32 Morton(u32 x, u32 y) {
    return (x & 1u) | ((y & 1u) << 1) | ((x & 2u) << 1) | ((y & 2u) << 2) | ((x & 4u) << 2) | ((y & 4u) << 3);
}
/// The byte of the pixel (x, y) of an icon `side` pixels wide (tiles of 8x8, left to right, top to bottom; two bytes a pixel).
constexpr u32 PixelAt(u32 side, u32 x, u32 y) {
    return (((y >> 3) * (side >> 3) + (x >> 3)) * 64u + Morton(x & 7u, y & 7u)) * 2u;
}
constexpr u16 Rgb565(u32 r, u32 g, u32 b) {
    return static_cast<u16>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
constexpr u16 kBandColor = Rgb565(255, 128, 0);   ///< the band: a strong orange, no game's icon is made of it
constexpr u16 kLetterColor = Rgb565(255, 255, 255);

inline u16 GetPixel(const u8* icon, u32 side, u32 x, u32 y) {
    const u8* p = icon + PixelAt(side, x, y);
    return static_cast<u16>(p[0] | (p[1] << 8));
}
inline void SetPixel(u8* icon, u32 side, u32 x, u32 y, u16 v) {
    u8* p = icon + PixelAt(side, x, y);
    p[0] = static_cast<u8>(v);
    p[1] = static_cast<u8>(v >> 8);
}

// ---- the letters of "CHILD": 5x7 for the large icon, 3x5 for the small one (a bit per column, the leftmost column the highest bit) ---------
constexpr u32 kLetters = 5;
constexpr char kTag[kLetters + 1] = {'C', 'H', 'I', 'L', 'D', '\0'};
constexpr u8 kFont5x7[kLetters][7] = {
    {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E},  // C
    {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11},  // H
    {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x1F},  // I
    {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F},  // L
    {0x1E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1E},  // D
};
constexpr u8 kFont3x5[kLetters][5] = {
    {0x7, 0x4, 0x4, 0x4, 0x7},  // C
    {0x5, 0x5, 0x7, 0x5, 0x5},  // H
    {0x7, 0x2, 0x2, 0x2, 0x7},  // I
    {0x4, 0x4, 0x4, 0x4, 0x7},  // L
    {0x6, 0x5, 0x5, 0x5, 0x6},  // D
};
/// The band of the large icon: the 11 lowest rows (37..47); the letters 5x7 with one blank column between them, from column 9, rows 39..45.
constexpr u32 kLargeBandTop = 37, kLargeLettersX = 9, kLargeLettersY = 39;
/// The band of the small icon: the 7 lowest rows (17..23); the letters 3x5 with one blank column between them, from column 2, rows 18..22.
constexpr u32 kSmallBandTop = 17, kSmallLettersX = 2, kSmallLettersY = 18;

/// The band and the word on the large icon (48x48, kLargeBytes) and on the small one (24x24, kSmallBytes). Everything above the band is the game's.
inline void MarkLarge(u8* icon) {
    for (u32 y = kLargeBandTop; y < kLargeSide; ++y) {
        for (u32 x = 0; x < kLargeSide; ++x) {
            SetPixel(icon, kLargeSide, x, y, kBandColor);
        }
    }
    for (u32 l = 0; l < kLetters; ++l) {
        for (u32 row = 0; row < 7; ++row) {
            for (u32 col = 0; col < 5; ++col) {
                if ((kFont5x7[l][row] >> (4 - col)) & 1u) {
                    SetPixel(icon, kLargeSide, kLargeLettersX + l * 6 + col, kLargeLettersY + row, kLetterColor);
                }
            }
        }
    }
}
inline void MarkSmall(u8* icon) {
    for (u32 y = kSmallBandTop; y < kSmallSide; ++y) {
        for (u32 x = 0; x < kSmallSide; ++x) {
            SetPixel(icon, kSmallSide, x, y, kBandColor);
        }
    }
    for (u32 l = 0; l < kLetters; ++l) {
        for (u32 row = 0; row < 5; ++row) {
            for (u32 col = 0; col < 3; ++col) {
                if ((kFont3x5[l][row] >> (2 - col)) & 1u) {
                    SetPixel(icon, kSmallSide, kSmallLettersX + l * 4 + col, kSmallLettersY + row, kLetterColor);
                }
            }
        }
    }
}
static_assert(kLargeLettersX + kLetters * 6 - 1 <= kLargeSide && kLargeLettersY + 7 <= kLargeSide, "the word fits the large icon");
static_assert(kSmallLettersX + kLetters * 4 - 1 <= kSmallSide && kSmallLettersY + 5 <= kSmallSide, "the word fits the small icon");

// ---- the names -------------------------------------------------------------------------------------------------------------------------

constexpr char kTagText[] = "[Child] ";
constexpr char kPhraseEn[] = "Open with 3DS Link";
constexpr char kPhraseIt[] = "Avvialo con 3DS Link";
constexpr char kPublisher[] = "3DS Link";
constexpr char kNoName[] = "Download Play";
/// HOME's top screen and FBI show about 37-38 characters a line (the console test of 2026-11-23: the long phrase was cut): each line of the long text - the
/// game's name, the phrase - is 36 UTF-16 units at most. Only English and Italian are written; every other language shows the English phrase.
constexpr u32 kLineMax = 36;
static_assert(sizeof(kPhraseEn) - 1 <= kLineMax && sizeof(kPhraseIt) - 1 <= kLineMax, "a phrase fits a line of HOME's top screen");
static_assert(sizeof(kTagText) - 1 + 55 <= kShortUnits - 1, "the tag leaves a name of 55 units at least");

inline u32 StrLen(const char* s) {
    u32 n = 0;
    while (s[n] != '\0') {
        ++n;
    }
    return n;
}

/// The units of a UTF-16LE field of `max_units` units (to its 0, or its end).
inline u32 ReadUnits(const u8* field, u32 max_units, u16* out) {
    u32 n = 0;
    while (n < max_units) {
        const u16 u = static_cast<u16>(field[2 * n] | (field[2 * n + 1] << 8));
        if (u == 0) {
            break;
        }
        out[n++] = u;
    }
    return n;
}

/// `n` units kept at most `max`, never ending in the first half of a surrogate pair (it would be a broken character).
inline u32 Trim(const u16* s, u32 n, u32 max) {
    if (n > max) {
        n = max;
    }
    if (n > 0 && s[n - 1] >= 0xD800 && s[n - 1] <= 0xDBFF) {
        --n;
    }
    return n;
}

/// A field of `max_units` units filled with `s[0..n)` (n < max_units) and the rest zero.
inline void PutUnits(u8* field, u32 max_units, const u16* s, u32 n) {
    std::memset(field, 0, 2u * max_units);
    for (u32 i = 0; i < n && i + 1 < max_units; ++i) {
        field[2 * i] = static_cast<u8>(s[i]);
        field[2 * i + 1] = static_cast<u8>(s[i] >> 8);
    }
}

inline u32 Append(u16* dst, u32 at, u32 cap, const char* ascii) {
    for (; *ascii != '\0' && at < cap; ++ascii) {
        dst[at++] = static_cast<u16>(static_cast<u8>(*ascii));
    }
    return at;
}

/// The game's name for language `lang`: the child's short title in that language; if it has none, the English one; if none, the first language that has
/// one; none at all, "Download Play". Returns the units.
inline u32 NameFor(const u8* source, u32 lang, u16* out /* kShortUnits */) {
    u32 n = ReadUnits(source + kTitlesAt + lang * kTitleBytes + kShortAt, kShortUnits, out);
    if (n == 0) {
        n = ReadUnits(source + kTitlesAt + kEnglish * kTitleBytes + kShortAt, kShortUnits, out);
    }
    for (u32 l = 0; n == 0 && l < kLanguages; ++l) {
        n = ReadUnits(source + kTitlesAt + l * kTitleBytes + kShortAt, kShortUnits, out);
    }
    if (n == 0) {
        n = Append(out, 0, kShortUnits, kNoName);
    }
    return n;
}

/// The title of language `lang` of the child: short "[Child] <name>" (63 units at most), long "<name>" (36 units at most), a line feed, the phrase (36 units
/// at most, whole), publisher "3DS Link". `out` is kTitleBytes.
inline void BuildTitle(const u8* source, u32 lang, u8* out) {
    u16 name[kShortUnits];
    const u32 n = NameFor(source, lang, name);
    const char* phrase = lang == kItalian ? kPhraseIt : kPhraseEn;
    u16 text[kLongUnits];
    // short
    u32 at = Append(text, 0, kShortUnits - 1, kTagText);
    u32 keep = Trim(name, n, kShortUnits - 1 - at);
    for (u32 i = 0; i < keep; ++i) {
        text[at + i] = name[i];
    }
    PutUnits(out + kShortAt, kShortUnits, text, at + keep);
    // long
    keep = Trim(name, n, kLineMax);
    for (u32 i = 0; i < keep; ++i) {
        text[i] = name[i];
    }
    at = keep;
    text[at++] = 0x000A;
    at = Append(text, at, kLongUnits - 1, phrase);
    PutUnits(out + kLongAt, kLongUnits, text, at);
    // publisher
    at = Append(text, 0, kPublisherUnits - 1, kPublisher);
    PutUnits(out + kPublisherAt, kPublisherUnits, text, at);
}

/// The SMDH of the child as HOME will show it: `source` (the child's own, kSize bytes, "SMDH") with the sixteen titles written again, the visible bit
/// of the flags ON (the child is listed in HOME; the other bits - the record of use among them - as the child has them) and the band on both icons.
/// false (nothing written) for a source that is not an SMDH. `out` may not be `source`.
inline bool BuildChild(const u8* source, u8* out) {
    if (source == nullptr || out == nullptr || out == source || std::memcmp(source, "SMDH", 4) != 0) {
        return false;
    }
    std::memcpy(out, source, kSize);
    for (u32 lang = 0; lang < kLanguages; ++lang) {
        BuildTitle(source, lang, out + kTitlesAt + lang * kTitleBytes);
    }
    PutLe32(out + kFlagsAt, Le32(source + kFlagsAt) | kFlagVisible);
    MarkSmall(out + kSmallAt);
    MarkLarge(out + kLargeAt);
    return true;
}

} // namespace smdh
} // namespace dlpguest
