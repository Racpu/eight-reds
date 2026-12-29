#ifndef I18N_H
#define I18N_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum GameLanguage {
    LANG_EN = 0,
    LANG_PT = 1, // Português (Portugal)
    LANG_ES = 2, // Español (España)
    LANG_FR = 3, // Français (France)
    LANG_IT = 4, // Italiano (Italia)
    LANG_DE = 5, // Deutsch (Deutschland)
    NUM_LANGUAGES = 6,
};

extern unsigned int configLanguage;

// Native names shown in the Language selector regardless of active language
const char *i18n_language_name(unsigned int lang);

// Translates a PC menu / Photo Mode / HUD English UI string into the active language (UTF-8)
const char *i18n_ui(const char *en);

// Translates an SM64 in-game menu / pause / file-select / star-select / cutscene English string into SM64-encoded bytes.
// Uses a rotating internal buffer (safe for multiple calls in the same frame).
const uint8_t *i18n_sm64_str(const char *en);

// Encodes any UTF-8 string into SM64 dialog/menu byte encoding (0xFF terminated).
// When is_dialog is true, '/' encodes SM64 double-space (0xD0) for choice alignment (e.g. //Yes////No).
// When is_dialog is false, '/' encodes a literal slash glyph (0xCF).
size_t i18n_encode_utf8(const char *utf8, uint8_t *out, size_t cap, bool is_dialog);

// Returns localized SM64-encoded course name (0..25), act name (0..89), extra text (0), or dialog (0..169).
// Returns NULL when configLanguage == LANG_EN (caller uses original ROM data).
const uint8_t *i18n_course_name(int index);
const uint8_t *i18n_act_name(int index);
const uint8_t *i18n_extra_text(int index);
const uint8_t *i18n_dialog_text(int dialogId);

// Extended European glyph support for VERSION_US font (byte codes 0x70..0x87 and 0xA0..0xBB):
// Populates gDialogCharWidths for all 52 extended European glyphs.
void i18n_init_char_widths(uint8_t widths[256]);

// One transform layer drawing a native main_font_lut glyph (automatically uses HD pack or Classic font!)
struct I18nGlyphLayer {
    uint8_t glyph;
    float tx, ty;
    float sx, sy;
    float rotDeg;
};

// Looks up an extended character (0x70..0x87, 0xA0..0xBB).
// Returns number of native font layers to draw (0 if not an extended character, 1..3 if handled).
int i18n_ext_char_layers(uint8_t c, struct I18nGlyphLayer out[3]);

// Safe fallback glyph in SM64's 8x8 uppercase menu_font_lut for extended byte codes
uint8_t i18n_menu_fallback_glyph(uint8_t c);

#endif
