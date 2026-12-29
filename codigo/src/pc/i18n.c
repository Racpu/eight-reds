#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "i18n.h"
#include "i18n_ui.h"
#include "i18n_courses.h"
#include "i18n_dialogs_pt.h"
#include "i18n_dialogs_es.h"
#include "i18n_dialogs_fr.h"
#include "i18n_dialogs_it.h"
#include "i18n_dialogs_de.h"

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

static const char *const sLanguageNames[NUM_LANGUAGES] = {
    "English",
    "Português",
    "Español",
    "Français",
    "Italiano",
    "Deutsch",
};

// Extended SM64 US font byte codes (unused slots in VERSION_US:
// 0xA0..0xBB = 28 slots for lowercase accents + ß ¿ ¡ /
// 0x70..0x87 = 24 slots for uppercase accents
// Zero collisions with US glyphs 0x00..0x6F, 0x9E..0x9F, 0xD0..0xFF)

#define C_LA_ACUTE 0xA0
#define C_LA_GRAVE 0xA1
#define C_LA_CIRC  0xA2
#define C_LA_TILDE 0xA3
#define C_LA_UML   0xA4
#define C_LE_ACUTE 0xA5
#define C_LE_GRAVE 0xA6
#define C_LE_CIRC  0xA7
#define C_LE_UML   0xA8
#define C_LI_ACUTE 0xA9
#define C_LI_GRAVE 0xAA
#define C_LI_CIRC  0xAB
#define C_LI_UML   0xAC
#define C_LO_ACUTE 0xAD
#define C_LO_GRAVE 0xAE
#define C_LO_CIRC  0xAF
#define C_LO_TILDE 0xB0
#define C_LO_UML   0xB1
#define C_LU_ACUTE 0xB2
#define C_LU_GRAVE 0xB3
#define C_LU_CIRC  0xB4
#define C_LU_UML   0xB5
#define C_LC_CED   0xB6
#define C_LN_TILDE 0xB7
#define C_ESZETT   0xB8
#define C_INV_Q    0xB9
#define C_INV_EXCL 0xBA
#define C_SLASH    0xBB

#define C_UA_ACUTE 0x70
#define C_UA_GRAVE 0x71
#define C_UA_CIRC  0x72
#define C_UA_TILDE 0x73
#define C_UA_UML   0x74
#define C_UE_ACUTE 0x75
#define C_UE_GRAVE 0x76
#define C_UE_CIRC  0x77
#define C_UE_UML   0x78
#define C_UI_ACUTE 0x79
#define C_UI_GRAVE 0x7A
#define C_UI_CIRC  0x7B
#define C_UI_UML   0x7C
#define C_UO_ACUTE 0x7D
#define C_UO_GRAVE 0x7E
#define C_UO_CIRC  0x7F
#define C_UO_TILDE 0x80
#define C_UO_UML   0x81
#define C_UU_ACUTE 0x82
#define C_UU_GRAVE 0x83
#define C_UU_CIRC  0x84
#define C_UU_UML   0x85
#define C_UC_CED   0x86
#define C_UN_TILDE 0x87

// Original 8x16 IA4 glyph textures (transposed 16x8 layout matching VERSION_US vertex_ia8_char)
enum CustomTexId {
    TEX_ACUTE, TEX_GRAVE, TEX_CIRC, TEX_TILDE, TEX_UML, TEX_CEDILLA,
    TEX_DOTLESS_I, TEX_ESZETT, TEX_INV_Q, TEX_INV_EXCL, TEX_SLASH,
    NUM_CUSTOM_TEX
};

static uint8_t sCustomTex[NUM_CUSTOM_TEX][64];
static bool sGlyphsReady;

// Converts a readable 8x16 ASCII bitmap (row 0 = top, col 0 = left) into N64 VERSION_US transposed IA4 (16x8)
static void build_ia4_glyph(const char *const rows[16], uint8_t out[64]) {
    memset(out, 0, 64);
    for (int r = 0; r < 16; r++) {
        for (int c = 0; c < 8; c++) {
            char ch = rows[r][c];
            uint8_t val = ch == '#' ? 0xFu : ch == '.' ? 0x0u : 0x9u;
            if (val == 0) {
                continue;
            }
            int t = 7 - c;
            int s = 15 - r;
            int idx = t * 8 + (s >> 1);
            if ((s & 1) == 0) {
                out[idx] |= (uint8_t) (val << 4);
            } else {
                out[idx] |= val;
            }
        }
    }
}

static void init_custom_glyphs(void) {
    if (sGlyphsReady) {
        return;
    }
    static const char *const gAcute[16] = {
        "........",
        "....##..",
        "...##...",
        "..##....",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
    };
    static const char *const gGrave[16] = {
        "........",
        "..##....",
        "...##...",
        "....##..",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
    };
    static const char *const gCirc[16] = {
        "........",
        "...##...",
        "..#..#..",
        ".#....#.",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
    };
    static const char *const gTilde[16] = {
        "........",
        "........",
        "..##..#.",
        ".#..##..",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
    };
    static const char *const gUml[16] = {
        "........",
        "........",
        ".##..##.",
        ".##..##.",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
    };
    static const char *const gCedilla[16] = {
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "........",
        "...#....",
        "...##...",
        "..##....",
        "........",
    };
    static const char *const gDotlessI[16] = {
        "........",
        "........",
        "........",
        "........",
        "........",
        "..##....",
        "..##....",
        "..##....",
        "..##....",
        "..##....",
        "..##....",
        "..##....",
        "..##....",
        "........",
        "........",
        "........",
    };
    static const char *const gEszett[16] = {
        "........",
        "........",
        "..###...",
        ".##.##..",
        ".##.##..",
        ".##.##..",
        ".####...",
        ".##.##..",
        ".##.##..",
        ".##.##..",
        ".##.##..",
        ".####...",
        ".##.....",
        ".##.....",
        "........",
        "........",
    };
    static const char *const gInvQ[16] = {
        "........",
        "........",
        "........",
        "...##...",
        "...##...",
        "........",
        "...##...",
        "..##....",
        ".##.....",
        ".##..#..",
        ".##..#..",
        "..###...",
        "........",
        "........",
        "........",
        "........",
    };
    static const char *const gInvExcl[16] = {
        "........",
        "........",
        "........",
        "..##....",
        "..##....",
        "........",
        "..##....",
        "..##....",
        "..##....",
        "..##....",
        "..##....",
        "..##....",
        "..##....",
        "........",
        "........",
        "........",
    };
    static const char *const gSlash[16] = {
        "........",
        "........",
        ".....#..",
        "....##..",
        "....#...",
        "...##...",
        "...#....",
        "..##....",
        "..#.....",
        ".##.....",
        ".#......",
        "##......",
        "#.......",
        "........",
        "........",
        "........",
    };

    build_ia4_glyph(gAcute,    sCustomTex[TEX_ACUTE]);
    build_ia4_glyph(gGrave,    sCustomTex[TEX_GRAVE]);
    build_ia4_glyph(gCirc,     sCustomTex[TEX_CIRC]);
    build_ia4_glyph(gTilde,    sCustomTex[TEX_TILDE]);
    build_ia4_glyph(gUml,      sCustomTex[TEX_UML]);
    build_ia4_glyph(gCedilla,  sCustomTex[TEX_CEDILLA]);
    build_ia4_glyph(gDotlessI, sCustomTex[TEX_DOTLESS_I]);
    build_ia4_glyph(gEszett,   sCustomTex[TEX_ESZETT]);
    build_ia4_glyph(gInvQ,     sCustomTex[TEX_INV_Q]);
    build_ia4_glyph(gInvExcl,  sCustomTex[TEX_INV_EXCL]);
    build_ia4_glyph(gSlash,    sCustomTex[TEX_SLASH]);
    sGlyphsReady = true;
}

struct ExtGlyphDef {
    uint8_t code;
    uint32_t unicode;
    uint8_t baseGlyph; // 0xFF if standalone custom texture
    int8_t baseTex;    // -1 if using main_font_lut[baseGlyph]
    int8_t markTex;    // -1 if no overlay mark
    int8_t dx, dy;     // Mark offset in dialog pixels
    uint8_t fallbackWidth;
};

#define US_A 0x0A
#define US_C 0x0C
#define US_E 0x0E
#define US_I 0x12
#define US_N 0x17
#define US_O 0x18
#define US_U 0x1E
#define US_a 0x24
#define US_c 0x26
#define US_e 0x28
#define US_i 0x2C
#define US_n 0x31
#define US_o 0x32
#define US_u 0x38

static const struct ExtGlyphDef sExtDefs[] = {
    // Lowercase accented vowels & consonants
    { C_LA_ACUTE, 0x00E1, US_a, -1, TEX_ACUTE,   0,  1, 6 }, // á
    { C_LA_GRAVE, 0x00E0, US_a, -1, TEX_GRAVE,   0,  1, 6 }, // à
    { C_LA_CIRC,  0x00E2, US_a, -1, TEX_CIRC,    0,  1, 6 }, // â
    { C_LA_TILDE, 0x00E3, US_a, -1, TEX_TILDE,   0,  1, 6 }, // ã
    { C_LA_UML,   0x00E4, US_a, -1, TEX_UML,     0,  1, 6 }, // ä
    { C_LE_ACUTE, 0x00E9, US_e, -1, TEX_ACUTE,   0,  1, 5 }, // é
    { C_LE_GRAVE, 0x00E8, US_e, -1, TEX_GRAVE,   0,  1, 5 }, // è
    { C_LE_CIRC,  0x00EA, US_e, -1, TEX_CIRC,    0,  1, 5 }, // ê
    { C_LE_UML,   0x00EB, US_e, -1, TEX_UML,     0,  1, 5 }, // ë
    { C_LI_ACUTE, 0x00ED, 0xFF, TEX_DOTLESS_I, TEX_ACUTE, -1, 1, 4 }, // í
    { C_LI_GRAVE, 0x00EC, 0xFF, TEX_DOTLESS_I, TEX_GRAVE, -1, 1, 4 }, // ì
    { C_LI_CIRC,  0x00EE, 0xFF, TEX_DOTLESS_I, TEX_CIRC,  -1, 1, 4 }, // î
    { C_LI_UML,   0x00EF, 0xFF, TEX_DOTLESS_I, TEX_UML,   -1, 1, 4 }, // ï
    { C_LO_ACUTE, 0x00F3, US_o, -1, TEX_ACUTE,   0,  1, 5 }, // ó
    { C_LO_GRAVE, 0x00F2, US_o, -1, TEX_GRAVE,   0,  1, 5 }, // ò
    { C_LO_CIRC,  0x00F4, US_o, -1, TEX_CIRC,    0,  1, 5 }, // ô
    { C_LO_TILDE, 0x00F5, US_o, -1, TEX_TILDE,   0,  1, 5 }, // õ
    { C_LO_UML,   0x00F6, US_o, -1, TEX_UML,     0,  1, 5 }, // ö
    { C_LU_ACUTE, 0x00FA, US_u, -1, TEX_ACUTE,   0,  1, 5 }, // ú
    { C_LU_GRAVE, 0x00F9, US_u, -1, TEX_GRAVE,   0,  1, 5 }, // ù
    { C_LU_CIRC,  0x00FB, US_u, -1, TEX_CIRC,    0,  1, 5 }, // û
    { C_LU_UML,   0x00FC, US_u, -1, TEX_UML,     0,  1, 5 }, // ü
    { C_LC_CED,   0x00E7, US_c, -1, TEX_CEDILLA, 0, -1, 5 }, // ç
    { C_LN_TILDE, 0x00F1, US_n, -1, TEX_TILDE,   0,  1, 5 }, // ñ
    { C_ESZETT,   0x00DF, 0xFF, TEX_ESZETT, -1,  0,  0, 7 }, // ß
    { C_INV_Q,    0x00BF, 0xFF, TEX_INV_Q,  -1,  0,  0, 7 }, // ¿
    { C_INV_EXCL, 0x00A1, 0xFF, TEX_INV_EXCL,-1, 0,  0, 5 }, // ¡
    { C_SLASH,    0x002F, 0xFF, TEX_SLASH,  -1,  0,  0, 6 }, // /
    // Uppercase accented vowels & consonants
    { C_UA_ACUTE, 0x00C1, US_A, -1, TEX_ACUTE,   0,  3, 6 }, // Á
    { C_UA_GRAVE, 0x00C0, US_A, -1, TEX_GRAVE,   0,  3, 6 }, // À
    { C_UA_CIRC,  0x00C2, US_A, -1, TEX_CIRC,    0,  3, 6 }, // Â
    { C_UA_TILDE, 0x00C3, US_A, -1, TEX_TILDE,   0,  3, 6 }, // Ã
    { C_UA_UML,   0x00C4, US_A, -1, TEX_UML,     0,  3, 6 }, // Ä
    { C_UE_ACUTE, 0x00C9, US_E, -1, TEX_ACUTE,   0,  3, 6 }, // É
    { C_UE_GRAVE, 0x00C8, US_E, -1, TEX_GRAVE,   0,  3, 6 }, // È
    { C_UE_CIRC,  0x00CA, US_E, -1, TEX_CIRC,    0,  3, 6 }, // Ê
    { C_UE_UML,   0x00CB, US_E, -1, TEX_UML,     0,  3, 6 }, // Ë
    { C_UI_ACUTE, 0x00CD, US_I, -1, TEX_ACUTE,  -1,  3, 5 }, // Í
    { C_UI_GRAVE, 0x00CC, US_I, -1, TEX_GRAVE,  -1,  3, 5 }, // Ì
    { C_UI_CIRC,  0x00CE, US_I, -1, TEX_CIRC,   -1,  3, 5 }, // Î
    { C_UI_UML,   0x00CF, US_I, -1, TEX_UML,    -1,  3, 5 }, // Ï
    { C_UO_ACUTE, 0x00D3, US_O, -1, TEX_ACUTE,   0,  3, 6 }, // Ó
    { C_UO_GRAVE, 0x00D2, US_O, -1, TEX_GRAVE,   0,  3, 6 }, // Ò
    { C_UO_CIRC,  0x00D4, US_O, -1, TEX_CIRC,    0,  3, 6 }, // Ô
    { C_UO_TILDE, 0x00D5, US_O, -1, TEX_TILDE,   0,  3, 6 }, // Õ
    { C_UO_UML,   0x00D6, US_O, -1, TEX_UML,     0,  3, 6 }, // Ö
    { C_UU_ACUTE, 0x00DA, US_U, -1, TEX_ACUTE,   0,  3, 6 }, // Ú
    { C_UU_GRAVE, 0x00D9, US_U, -1, TEX_GRAVE,   0,  3, 6 }, // Ù
    { C_UU_CIRC,  0x00DB, US_U, -1, TEX_CIRC,    0,  3, 6 }, // Û
    { C_UU_UML,   0x00DC, US_U, -1, TEX_UML,     0,  3, 6 }, // Ü
    { C_UC_CED,   0x00C7, US_C, -1, TEX_CEDILLA, 0, -1, 6 }, // Ç
    { C_UN_TILDE, 0x00D1, US_N, -1, TEX_TILDE,   0,  3, 6 }, // Ñ
};

void i18n_init_char_widths(uint8_t widths[256]) {
    init_custom_glyphs();
    for (size_t i = 0; i < ARRAY_LEN(sExtDefs); i++) {
        const struct ExtGlyphDef *d = &sExtDefs[i];
        widths[d->code] = (d->baseGlyph != 0xFF && widths[d->baseGlyph] > 0) ? widths[d->baseGlyph] : d->fallbackWidth;
    }
}

bool i18n_ext_char_info(uint8_t c, uint8_t *baseGlyph, const uint8_t **baseTex, const uint8_t **markTex, float *dx, float *dy) {
    if (!((c >= 0x70 && c <= 0x87) || (c >= 0xA0 && c <= 0xBB))) {
        return false;
    }
    init_custom_glyphs();
    for (size_t i = 0; i < ARRAY_LEN(sExtDefs); i++) {
        if (sExtDefs[i].code == c) {
            *baseGlyph = sExtDefs[i].baseGlyph;
            *baseTex = sExtDefs[i].baseTex >= 0 ? sCustomTex[sExtDefs[i].baseTex] : NULL;
            *markTex = sExtDefs[i].markTex >= 0 ? sCustomTex[sExtDefs[i].markTex] : NULL;
            *dx = (float) sExtDefs[i].dx;
            *dy = (float) sExtDefs[i].dy;
            return true;
        }
    }
    return false;
}

uint8_t i18n_menu_fallback_glyph(uint8_t c) {
    if (c >= 0x24 && c <= 0x3D) {
        return (uint8_t) (c - 0x24 + 0x0A); // Lowercase -> Uppercase in menu_font_lut
    }
    if (!((c >= 0x70 && c <= 0x87) || (c >= 0xA0 && c <= 0xBB))) {
        return c;
    }
    for (size_t i = 0; i < ARRAY_LEN(sExtDefs); i++) {
        if (sExtDefs[i].code == c) {
            uint8_t b = sExtDefs[i].baseGlyph;
            if (b >= 0x24 && b <= 0x3D) {
                return (uint8_t) (b - 0x24 + 0x0A); // Lowercase -> Uppercase in menu_font_lut
            }
            if (b != 0xFF) {
                return b;
            }
            if (c >= C_LI_ACUTE && c <= C_LI_UML) return US_I;
            if (c == C_ESZETT) return 0x1C;   // S
            if (c == C_INV_Q) return 0xF4;    // ?
            if (c == C_INV_EXCL) return 0xF2; // !
            return 0x9F;                      // -
        }
    }
    return c;
}

const char *i18n_language_name(unsigned int lang) {
    return lang < NUM_LANGUAGES ? sLanguageNames[lang] : sLanguageNames[0];
}

const char *i18n_ui(const char *en) {
    if (en == NULL || en[0] == '\0' || configLanguage == LANG_EN || configLanguage >= NUM_LANGUAGES) {
        return en;
    }
    const unsigned int idx = configLanguage - 1;
    for (size_t i = 0; i < ARRAY_LEN(sUiTable); i++) {
        if (strcmp(sUiTable[i].en, en) == 0) {
            return sUiTable[i].tr[idx] != NULL ? sUiTable[i].tr[idx] : en;
        }
    }
    return en;
}

static uint32_t decode_utf8(const char **p) {
    const unsigned char *s = (const unsigned char *) *p;
    uint32_t cp = s[0];
    if (cp < 0x80) {
        *p += 1;
        return cp;
    }
    if ((cp & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
        *p += 2;
        return ((cp & 0x1F) << 6) | (s[1] & 0x3F);
    }
    if ((cp & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        *p += 3;
        return ((cp & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    }
    if ((cp & 0xF8) == 0xF0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        *p += 4;
        return ((cp & 0x07) << 18) | ((s[1] & 0x3F) << 12) | ((s[2] & 0x3F) << 6) | (s[3] & 0x3F);
    }
    *p += 1;
    return '?';
}

size_t i18n_encode_utf8(const char *utf8, uint8_t *out, size_t cap, bool is_dialog) {
    if (out == NULL || cap == 0) {
        return 0;
    }
    if (utf8 == NULL) {
        out[0] = 0xFF;
        return 0;
    }
    size_t n = 0;
    bool openQuote = true;
    const char *p = utf8;

    while (*p != '\0' && n + 1 < cap) {
        // Bracketed SM64 control tokens: [%], [A], [B], [C], [Z], [R], [C^], [Cv], [C<], [C>]
        if (*p == '[') {
            if (p[1] == '%' && p[2] == ']') { out[n++] = 0xE0; p += 3; continue; }
            if (p[1] == 'A' && p[2] == ']') { out[n++] = 0x54; p += 3; continue; }
            if (p[1] == 'B' && p[2] == ']') { out[n++] = 0x55; p += 3; continue; }
            if (p[1] == 'C' && p[2] == ']') { out[n++] = 0x56; p += 3; continue; }
            if (p[1] == 'Z' && p[2] == ']') { out[n++] = 0x57; p += 3; continue; }
            if (p[1] == 'R' && p[2] == ']') { out[n++] = 0x58; p += 3; continue; }
            if (p[1] == 'C' && p[2] == '^' && p[3] == ']') { out[n++] = 0x50; p += 4; continue; }
            if (p[1] == 'C' && p[2] == 'v' && p[3] == ']') { out[n++] = 0x51; p += 4; continue; }
            if (p[1] == 'C' && p[2] == '<' && p[3] == ']') { out[n++] = 0x52; p += 4; continue; }
            if (p[1] == 'C' && p[2] == '>' && p[3] == ']') { out[n++] = 0x53; p += 4; continue; }
        }
        uint32_t cp = decode_utf8(&p);
        if (cp >= '0' && cp <= '9') {
            out[n++] = (uint8_t) (cp - '0');
        } else if (cp >= 'A' && cp <= 'Z') {
            out[n++] = (uint8_t) (cp - 'A' + 0x0A);
        } else if (cp >= 'a' && cp <= 'z') {
            out[n++] = (uint8_t) (cp - 'a' + 0x24);
        } else {
            uint8_t code = 0x9E; // Space default
            switch (cp) {
                case ' ':  code = 0x9E; break;
                case '\n': code = 0xFE; break;
                case '\'': case 0x2019: case 0x2018: code = 0x3E; break;
                case '.':  code = 0x3F; break;
                case ',':  code = 0x6F; break;
                case '-':  case 0x2013: case 0x2014: code = 0x9F; break;
                case '/':  code = is_dialog ? 0xD0 : C_SLASH; break;
                case '(':  code = 0xE1; break;
                case ')':  code = 0xE3; break;
                case '&':  code = 0xE5; break;
                case ':':  code = 0xE6; break;
                case '^':  code = 0x50; break;
                case '|':  code = 0x51; break;
                case '<':  code = 0x52; break;
                case '>':  code = 0x53; break;
                case '!':  code = 0xF2; break;
                case '%':  code = 0xF3; break;
                case '?':  code = 0xF4; break;
                case '"':  code = openQuote ? 0xF5 : 0xF6; openQuote = !openQuote; break;
                case 0x300E: case 0x201C: case 0x00AB: code = 0xF5; break;
                case 0x300F: case 0x201D: case 0x00BB: code = 0xF6; break;
                case '~':  code = 0xF7; break;
                case 0x2605: code = 0xFA; break; // ★
                case 0x00D7: code = 0xFB; break; // ×
                case 0x2606: code = 0xFD; break; // ☆
                default:
                    for (size_t i = 0; i < ARRAY_LEN(sExtDefs); i++) {
                        if (sExtDefs[i].unicode == cp) {
                            code = sExtDefs[i].code;
                            break;
                        }
                    }
                    break;
            }
            out[n++] = code;
        }
    }
    out[n] = 0xFF;
    return n;
}

const uint8_t *i18n_sm64_str(const char *en) {
    static uint8_t sBufs[16][128];
    static int sNext;
    uint8_t *buf = sBufs[sNext++ & 15];
    i18n_encode_utf8(i18n_ui(en), buf, sizeof(sBufs[0]), false);
    return buf;
}

const uint8_t *i18n_course_name(int index) {
    static uint8_t sBufs[4][64];
    static int sNext;
    if (configLanguage == LANG_EN || configLanguage >= NUM_LANGUAGES || index < 0 || index >= 26) {
        return NULL;
    }
    uint8_t *buf = sBufs[sNext++ & 3];
    i18n_encode_utf8(sCourses[configLanguage - 1][index], buf, sizeof(sBufs[0]), false);
    return buf;
}

const uint8_t *i18n_act_name(int index) {
    static uint8_t sBufs[4][64];
    static int sNext;
    if (configLanguage == LANG_EN || configLanguage >= NUM_LANGUAGES || index < 0 || index >= 90) {
        return NULL;
    }
    uint8_t *buf = sBufs[sNext++ & 3];
    i18n_encode_utf8(sActs[configLanguage - 1][index], buf, sizeof(sBufs[0]), false);
    return buf;
}

const uint8_t *i18n_extra_text(int index) {
    static uint8_t sBuf[96];
    if (configLanguage == LANG_EN || configLanguage >= NUM_LANGUAGES || index != 0) {
        return NULL;
    }
    i18n_encode_utf8(sExtraText0[configLanguage - 1], sBuf, sizeof(sBuf), false);
    return sBuf;
}

const uint8_t *i18n_dialog_text(int dialogId) {
    static uint8_t sDialogBuf[1024];
    static int sCachedId = -1;
    static unsigned int sCachedLang = 999;

    if (configLanguage == LANG_EN || configLanguage >= NUM_LANGUAGES || dialogId < 0 || dialogId >= 170) {
        return NULL;
    }
    if (sCachedId == dialogId && sCachedLang == configLanguage) {
        return sDialogBuf;
    }
    const char *const *table = NULL;
    switch (configLanguage) {
        case LANG_PT: table = sDialogs_PT; break;
        case LANG_ES: table = sDialogs_ES; break;
        case LANG_FR: table = sDialogs_FR; break;
        case LANG_IT: table = sDialogs_IT; break;
        case LANG_DE: table = sDialogs_DE; break;
        default: return NULL;
    }
    if (table[dialogId] == NULL) {
        return NULL;
    }
    i18n_encode_utf8(table[dialogId], sDialogBuf, sizeof(sDialogBuf), true);
    sCachedId = dialogId;
    sCachedLang = configLanguage;
    return sDialogBuf;
}
