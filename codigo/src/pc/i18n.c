#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "i18n.h"
#include "i18n_ui.h"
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

// Native VERSION_US main_font_lut indices
#define US_A     0x0A
#define US_B     0x0B
#define US_C     0x0C
#define US_E     0x0E
#define US_I     0x12
#define US_N     0x17
#define US_O     0x18
#define US_U     0x1E
#define US_a     0x24
#define US_c     0x26
#define US_e     0x28
#define US_i     0x2C
#define US_l     0x2F
#define US_n     0x31
#define US_o     0x32
#define US_u     0x38
#define US_APOS  0x3E // ' (slanted /, cx=1.73, cy=12.78)
#define US_DOT   0x3F // . (cx=2.14, cy=4.52)
#define US_COMMA 0x6F // , (cx=1.30, cy=3.18)
#define US_EXCL  0xF2 // ! (cx=2.52, cy=8.52)
#define US_QUEST 0xF4 // ? (cx=3.48, cy=8.53)
#define US_TILDE 0xF7 // ~ (cx=3.52, cy=7.98)

enum MarkKind {
    MARK_NONE = 0,
    MARK_ACUTE,
    MARK_GRAVE,
    MARK_CIRC,
    MARK_TILDE,
    MARK_UML,
    MARK_CEDILLA,
    MARK_DOTLESS_I_BASE, // Special flag: base uses scaled 'l' as smooth HD dotless i
    MARK_ESZETT,
    MARK_INV_Q,
    MARK_INV_EXCL,
    MARK_SLASH,
};

struct ExtGlyphDef {
    uint8_t code;
    uint32_t unicode;
    uint8_t baseGlyph; // US_* base letter (0xFF for standalone)
    uint8_t mark;      // MarkKind
    bool dotlessI;     // true for í ì î ï
    bool isUpper;      // true for uppercase accented letters
    float baseCx;      // Measured horizontal center of base glyph in 8x16 cell
    uint8_t fallbackWidth;
};

// Every extended glyph is built 100% from native main_font_lut glyphs so accents match
// the 512x256 HD handwritten font in Enhanced mode AND the original N64 font in Classic mode!
static const struct ExtGlyphDef sExtDefs[] = {
    // Lowercase (measured HD x-height: y = 3.18..9.58)
    { C_LA_ACUTE, 0x00E1, US_a, MARK_ACUTE,   false, false, 2.72f, 6 }, // á
    { C_LA_GRAVE, 0x00E0, US_a, MARK_GRAVE,   false, false, 2.72f, 6 }, // à
    { C_LA_CIRC,  0x00E2, US_a, MARK_CIRC,    false, false, 2.72f, 6 }, // â
    { C_LA_TILDE, 0x00E3, US_a, MARK_TILDE,   false, false, 2.72f, 6 }, // ã
    { C_LA_UML,   0x00E4, US_a, MARK_UML,     false, false, 2.72f, 6 }, // ä
    { C_LE_ACUTE, 0x00E9, US_e, MARK_ACUTE,   false, false, 2.17f, 5 }, // é
    { C_LE_GRAVE, 0x00E8, US_e, MARK_GRAVE,   false, false, 2.17f, 5 }, // è
    { C_LE_CIRC,  0x00EA, US_e, MARK_CIRC,    false, false, 2.17f, 5 }, // ê
    { C_LE_UML,   0x00EB, US_e, MARK_UML,     false, false, 2.17f, 5 }, // ë
    { C_LI_ACUTE, 0x00ED, US_i, MARK_ACUTE,   true,  false, 1.67f, 4 }, // í
    { C_LI_GRAVE, 0x00EC, US_i, MARK_GRAVE,   true,  false, 1.67f, 4 }, // ì
    { C_LI_CIRC,  0x00EE, US_i, MARK_CIRC,    true,  false, 1.67f, 4 }, // î
    { C_LI_UML,   0x00EF, US_i, MARK_UML,     true,  false, 1.67f, 4 }, // ï
    { C_LO_ACUTE, 0x00F3, US_o, MARK_ACUTE,   false, false, 2.38f, 5 }, // ó
    { C_LO_GRAVE, 0x00F2, US_o, MARK_GRAVE,   false, false, 2.38f, 5 }, // ò
    { C_LO_CIRC,  0x00F4, US_o, MARK_CIRC,    false, false, 2.38f, 5 }, // ô
    { C_LO_TILDE, 0x00F5, US_o, MARK_TILDE,   false, false, 2.38f, 5 }, // õ
    { C_LO_UML,   0x00F6, US_o, MARK_UML,     false, false, 2.38f, 5 }, // ö
    { C_LU_ACUTE, 0x00FA, US_u, MARK_ACUTE,   false, false, 1.97f, 5 }, // ú
    { C_LU_GRAVE, 0x00F9, US_u, MARK_GRAVE,   false, false, 1.97f, 5 }, // ù
    { C_LU_CIRC,  0x00FB, US_u, MARK_CIRC,    false, false, 1.97f, 5 }, // û
    { C_LU_UML,   0x00FC, US_u, MARK_UML,     false, false, 1.97f, 5 }, // ü
    { C_LC_CED,   0x00E7, US_c, MARK_CEDILLA, false, false, 2.17f, 5 }, // ç
    { C_LN_TILDE, 0x00F1, US_n, MARK_TILDE,   false, false, 1.88f, 5 }, // ñ
    { C_ESZETT,   0x00DF, 0xFF, MARK_ESZETT,  false, false, 2.60f, 7 }, // ß
    { C_INV_Q,    0x00BF, 0xFF, MARK_INV_Q,   false, false, 3.48f, 7 }, // ¿
    { C_INV_EXCL, 0x00A1, 0xFF, MARK_INV_EXCL,false, false, 2.52f, 5 }, // ¡
    { C_SLASH,    0x002F, 0xFF, MARK_SLASH,   false, false, 3.00f, 6 }, // /
    // Uppercase (measured HD cap height: y = 3.18..13.85)
    { C_UA_ACUTE, 0x00C1, US_A, MARK_ACUTE,   false, true,  2.69f, 6 }, // Á
    { C_UA_GRAVE, 0x00C0, US_A, MARK_GRAVE,   false, true,  2.69f, 6 }, // À
    { C_UA_CIRC,  0x00C2, US_A, MARK_CIRC,    false, true,  2.69f, 6 }, // Â
    { C_UA_TILDE, 0x00C3, US_A, MARK_TILDE,   false, true,  2.69f, 6 }, // Ã
    { C_UA_UML,   0x00C4, US_A, MARK_UML,     false, true,  2.69f, 6 }, // Ä
    { C_UE_ACUTE, 0x00C9, US_E, MARK_ACUTE,   false, true,  2.72f, 6 }, // É
    { C_UE_GRAVE, 0x00C8, US_E, MARK_GRAVE,   false, true,  2.72f, 6 }, // È
    { C_UE_CIRC,  0x00CA, US_E, MARK_CIRC,    false, true,  2.72f, 6 }, // Ê
    { C_UE_UML,   0x00CB, US_E, MARK_UML,     false, true,  2.72f, 6 }, // Ë
    { C_UI_ACUTE, 0x00CD, US_I, MARK_ACUTE,   false, true,  2.23f, 5 }, // Í
    { C_UI_GRAVE, 0x00CC, US_I, MARK_GRAVE,   false, true,  2.23f, 5 }, // Ì
    { C_UI_CIRC,  0x00CE, US_I, MARK_CIRC,    false, true,  2.23f, 5 }, // Î
    { C_UI_UML,   0x00CF, US_I, MARK_UML,     false, true,  2.23f, 5 }, // Ï
    { C_UO_ACUTE, 0x00D3, US_O, MARK_ACUTE,   false, true,  2.58f, 6 }, // Ó
    { C_UO_GRAVE, 0x00D2, US_O, MARK_GRAVE,   false, true,  2.58f, 6 }, // Ò
    { C_UO_CIRC,  0x00D4, US_O, MARK_CIRC,    false, true,  2.58f, 6 }, // Ô
    { C_UO_TILDE, 0x00D5, US_O, MARK_TILDE,   false, true,  2.58f, 6 }, // Õ
    { C_UO_UML,   0x00D6, US_O, MARK_UML,     false, true,  2.58f, 6 }, // Ö
    { C_UU_ACUTE, 0x00DA, US_U, MARK_ACUTE,   false, true,  2.72f, 6 }, // Ú
    { C_UU_GRAVE, 0x00D9, US_U, MARK_GRAVE,   false, true,  2.72f, 6 }, // Ù
    { C_UU_CIRC,  0x00DB, US_U, MARK_CIRC,    false, true,  2.72f, 6 }, // Û
    { C_UU_UML,   0x00DC, US_U, MARK_UML,     false, true,  2.72f, 6 }, // Ü
    { C_UC_CED,   0x00C7, US_C, MARK_CEDILLA, false, true,  2.64f, 6 }, // Ç
    { C_UN_TILDE, 0x00D1, US_N, MARK_TILDE,   false, true,  3.48f, 6 }, // Ñ
};

// Places a native glyph so its visual center (srcCx, srcCy) lands exactly at (dstCx, dstCy)
// after scaling by (sx, sy) and rotating CCW by rotDeg (all positive scale -> zero backface culling).
static struct I18nGlyphLayer make_placed_layer(uint8_t glyph, float srcCx, float srcCy,
                                               float dstCx, float dstCy,
                                               float sx, float sy, float rotDeg) {
    float rad = rotDeg * (3.14159265f / 180.0f);
    float c = cosf(rad), s = sinf(rad);
    float px = sx * srcCx;
    float py = sy * srcCy;
    return (struct I18nGlyphLayer) {
        .glyph = glyph,
        .tx = dstCx - (px * c - py * s),
        .ty = dstCy - (px * s + py * c),
        .sx = sx,
        .sy = sy,
        .rotDeg = rotDeg,
    };
}

void i18n_init_char_widths(uint8_t widths[256]) {
    for (size_t i = 0; i < ARRAY_LEN(sExtDefs); i++) {
        const struct ExtGlyphDef *d = &sExtDefs[i];
        uint8_t w = d->fallbackWidth;
        if (d->baseGlyph != 0xFF && widths[d->baseGlyph] > 0) {
            w = widths[d->baseGlyph];
        }
        widths[d->code] = w;
    }
}

int i18n_ext_char_layers(uint8_t c, struct I18nGlyphLayer out[3]) {
    if (!((c >= 0x70 && c <= 0x87) || (c >= 0xA0 && c <= 0xBB))) {
        return 0;
    }
    for (size_t i = 0; i < ARRAY_LEN(sExtDefs); i++) {
        const struct ExtGlyphDef *d = &sExtDefs[i];
        if (d->code != c) {
            continue;
        }
        int n = 0;

        // Standalone extended symbols (100% composed from native HD main_font_lut glyphs)
        if (d->mark == MARK_ESZETT) {
            // Smooth handwritten ß: left vertical stem with gentle descender + slightly narrow B loops
            out[n++] = make_placed_layer(US_l, 1.67f, 8.52f, 1.45f, 7.65f, 0.88f, 1.05f, 0.0f);
            out[n++] = make_placed_layer(US_B, 2.56f, 8.62f, 3.05f, 8.35f, 0.84f, 0.88f, 0.0f);
            return n;
        }
        if (d->mark == MARK_INV_Q) {
            out[n++] = make_placed_layer(US_QUEST, 3.48f, 8.53f, 3.20f, 6.95f, 1.0f, 1.0f, 180.0f);
            return n;
        }
        if (d->mark == MARK_INV_EXCL) {
            out[n++] = make_placed_layer(US_EXCL, 2.52f, 8.52f, 2.40f, 6.95f, 1.0f, 1.0f, 180.0f);
            return n;
        }
        if (d->mark == MARK_SLASH) {
            out[n++] = make_placed_layer(US_l, 1.67f, 8.52f, 3.00f, 8.50f, 0.95f, 0.96f, -22.0f);
            return n;
        }

        // Layer 0: Base letter (dotless 'ı' uses scaled smooth 'l' anchored at baseline y=3.18 -> y=3.18..9.58)
        if (d->dotlessI) {
            out[n++] = (struct I18nGlyphLayer) {
                .glyph = US_l,
                .tx = 0.0f,
                .ty = 3.18f * (1.0f - 0.60f),
                .sx = 1.0f,
                .sy = 0.60f,
                .rotDeg = 0.0f,
            };
        } else {
            out[n++] = (struct I18nGlyphLayer) {
                .glyph = d->baseGlyph,
                .tx = 0.0f, .ty = 0.0f,
                .sx = 1.0f, .sy = 1.0f,
                .rotDeg = 0.0f,
            };
        }

        // Layer 1 (and optional Layer 2): Native HD diacritic mark
        float markY = d->isUpper ? 15.05f : 11.40f;
        float cx = d->baseCx;
        switch (d->mark) {
            case MARK_ACUTE:
                out[n++] = make_placed_layer(US_APOS, 1.73f, 12.78f, cx + 0.35f, markY, 0.62f, 0.58f, 0.0f);
                break;
            case MARK_GRAVE:
                out[n++] = make_placed_layer(US_APOS, 1.73f, 12.78f, cx + 0.15f, markY, 0.62f, 0.58f, 64.0f);
                break;
            case MARK_CIRC:
                out[n++] = make_placed_layer(US_APOS, 1.73f, 12.78f, cx - 0.58f, markY - 0.08f, 0.50f, 0.48f, -14.0f);
                out[n++] = make_placed_layer(US_APOS, 1.73f, 12.78f, cx + 0.82f, markY - 0.08f, 0.50f, 0.48f, 78.0f);
                break;
            case MARK_TILDE:
                out[n++] = make_placed_layer(US_TILDE, 3.52f, 7.98f, cx + 0.25f, markY - 0.12f, 0.54f, 0.54f, 0.0f);
                break;
            case MARK_UML:
                out[n++] = make_placed_layer(US_DOT, 2.14f, 4.52f, cx - 1.00f, markY, 0.70f, 0.66f, 0.0f);
                out[n++] = make_placed_layer(US_DOT, 2.14f, 4.52f, cx + 1.20f, markY, 0.70f, 0.66f, 0.0f);
                break;
            case MARK_CEDILLA:
                out[n++] = make_placed_layer(US_COMMA, 1.30f, 3.18f, cx + 0.12f, 2.10f, 0.62f, 0.56f, 0.0f);
                break;
            default:
                break;
        }
        return n;
    }
    return 0;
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
                return (uint8_t) (b - 0x24 + 0x0A);
            }
            if (b != 0xFF) {
                return b;
            }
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
    if (cap == 0) {
        return 0;
    }
    if (utf8 == NULL) {
        out[0] = 0xFF;
        return 0;
    }
    size_t n = 0;
    const char *p = utf8;
    bool openQuote = true;

    while (*p != '\0' && n + 1 < cap) {
        // SM64 special dialog tokens: [%], [A], [B], [C], [Z], [R]
        if (p[0] == '[' && p[1] != '\0' && p[2] == ']') {
            uint8_t tok = 0xFF;
            switch (p[1]) {
                case '%': tok = 0xE0; break;
                case 'A': tok = 0x54; break;
                case 'B': tok = 0x55; break;
                case 'C': tok = 0x56; break;
                case 'Z': tok = 0x57; break;
                case 'R': tok = 0x58; break;
                default: break;
            }
            if (tok != 0xFF) {
                out[n++] = tok;
                p += 3;
                continue;
            }
        }
        // SM64 C-button directional arrows (^ | < >) in dialogs
        if (is_dialog) {
            if (*p == '^') { out[n++] = 0x50; p++; continue; }
            if (*p == '|') { out[n++] = 0x51; p++; continue; }
            if (*p == '<') { out[n++] = 0x52; p++; continue; }
            if (*p == '>') { out[n++] = 0x53; p++; continue; }
            if (*p == '/') { out[n++] = 0xD0; p++; continue; } // SM64 double-space for choice alignment
        }
        uint32_t cp = decode_utf8(&p);
        if (cp >= '0' && cp <= '9') {
            out[n++] = (uint8_t) (cp - '0');
        } else if (cp >= 'A' && cp <= 'Z') {
            out[n++] = (uint8_t) (cp - 'A' + 0x0A);
        } else if (cp >= 'a' && cp <= 'z') {
            out[n++] = (uint8_t) (cp - 'a' + 0x24);
        } else {
            uint8_t code = 0x9E; // Space fallback
            switch (cp) {
                case ' ':  code = 0x9E; break;
                case '\n': code = 0xFE; break;
                case '\'': case 0x2019: case 0x2018: code = 0x3E; break;
                case '.':  code = 0x3F; break;
                case ',':  code = 0x6F; break;
                case '-':  case 0x2013: case 0x2014: code = 0x9F; break;
                case '/':  code = C_SLASH; break;
                case '(':  code = 0xE1; break;
                case ')':  code = 0xE3; break;
                case '&':  code = 0xE5; break;
                case ':':  code = 0xE6; break;
                case '!':  code = 0xF2; break;
                case '%':  code = 0xF3; break;
                case '?':  code = 0xF4; break;
                case '"':
                    code = openQuote ? 0xF5 : 0xF6;
                    openQuote = !openQuote;
                    break;
                case 0x201C: case 0x00AB: case 0x201E: code = 0xF5; break;
                case 0x201D: case 0x00BB: code = 0xF6; break;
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

// Keep all iconic Mario Course names and Act/Star titles in original English across all languages
const uint8_t *i18n_course_name(int index) {
    (void) index;
    return NULL;
}

const uint8_t *i18n_act_name(int index) {
    (void) index;
    return NULL;
}

const uint8_t *i18n_extra_text(int index) {
    static const char *const sExtra0[5] = {
        "UMA DAS POWER STARS SECRETAS DO CASTELO!",
        "¡UNA DE LAS POWER STARS SECRETAS DEL CASTILLO!",
        "UNE DES POWER STARS SECRÈTES DU CHÂTEAU!",
        "UNA DELLE POWER STARS SEGRETE DEL CASTELLO!",
        "EINER DER GEHEIMEN POWER STARS DES SCHLOSSES!",
    };
    static uint8_t sBuf[96];
    if (configLanguage == LANG_EN || configLanguage >= NUM_LANGUAGES || index != 0) {
        return NULL;
    }
    i18n_encode_utf8(sExtra0[configLanguage - 1], sBuf, sizeof(sBuf), false);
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
