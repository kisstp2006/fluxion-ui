/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The kit's theme - palettes, sizes, every look's recipe, a theme's text -
 * and what it keeps between frames: motions, and the controls' own state. */

#include "fluxion_ui_internal.h"
#include "fluxion_ui_kit.h"

/* ---- What the kit keeps --------------------------------------------------- */

typedef struct kit_track { uint32_t key, seen; float at; } kit_track;
typedef struct kit_glide { uint32_t key, seen; fx_ui_box from, to; float at; } kit_glide;
/* A control's state between frames, by its id. */
typedef struct kit_slot {
    uint32_t key, seen;
    uint8_t mode;
    bool first, open;
    double start, value;
    float start_x, start_y;
    float widths[16];
    fx_ui_picker_state picker;
} kit_slot;
typedef struct kit_toast { char words[160]; uint32_t len, serial; uint8_t tone; float left, whole; } kit_toast;
/* What a dressed declaration points at, kept until it is opened. */
typedef struct kit_held { fx_ui_ink ink; fx_ui_scale scale; fx_ui_floating floating; } kit_held;

typedef struct ui_kit {
    fx_ui_palette palette, blend_from, blend_to;
    float blend_t, blend_seconds;
    fx_ui_base base;
    fx_ui_metrics metrics;
    fx_ui_sizes sizes;
    fx_ui_recipe recipes[FX_UI_LOOK_MAX];
    fx_ui_motion motions[FX_UI_MOTIONS];
    float pace;
    fx_ui_dress_fn hook;
    void *hook_context;
    char glyphs[FX_UI_MAX_ICONS][8];
    UI_VEC(kit_track) tracks;
    UI_VEC(kit_glide) glides;
    UI_VEC(kit_slot) slots;
    ui_map track_index, glide_index, slot_index;
    uint32_t frame;
    double last_now;
    float delta;
    bool moving, moved;
    kit_held held[32];
    uint32_t held_next;
    char names[24][128];
    uint32_t names_next;
    /* The open submenu at each depth, and the depth being drawn. */
    struct { uint32_t line, resting; double left_at, resting_since; bool held; } submenus[4];
    uint32_t submenu_depth;
    uint32_t last_click;
    double last_click_at;
    /* The table being drawn. */
    uint32_t table, table_columns, table_cell;
    const fx_ui_column *columns;
    char table_id[128], tab_bar[128], tab_chosen[128];
    /* What is left under each long list being drawn. */
    float tail[4];
    uint32_t tails;
    float frame_delta;
    kit_toast toasts[6];
    uint32_t toast_count, toast_serial;
    uint8_t theme_user;
} ui_kit;

/* ---- Palettes ------------------------------------------------------------- */

static fx_ui_color kit_alpha(fx_ui_color c, float a) { return (fx_ui_color){ c.r, c.g, c.b, a }; }

/* ---- Words and numbers, with no C library to print them ------------------- */

/* Text written up to a capacity, its whole length counted past it. */
typedef struct kit_text { char *out; size_t len, cap; } kit_text;
static void kit_add(kit_text *t, const char *s, size_t n) {
    for (size_t i = 0; i < n; i++)
        if (t->len + i < t->cap) t->out[t->len + i] = s[i];
    t->len += n;
}
static void kit_adds(kit_text *t, const char *s) { kit_add(t, s, strlen(s)); }
static void kit_addi(kit_text *t, int64_t n, int width) {
    char digits[24];
    uint64_t u = n < 0 ? (uint64_t)0 - (uint64_t)n : (uint64_t)n;
    int k = 0;
    do digits[k++] = (char)('0' + u % 10);
    while ((u /= 10) != 0);
    while (k < width) digits[k++] = '0';
    if (n < 0) kit_add(t, "-", 1);
    while (k) kit_add(t, &digits[--k], 1);
}
/* Ended by a nought within the capacity. */
static size_t kit_end(kit_text *t) {
    if (t->cap) t->out[t->len < t->cap ? t->len : t->cap - 1] = 0;
    return t->len < t->cap ? t->len : t->cap ? t->cap - 1 : 0;
}

/* A decimal number, all of `s`: a sign, digits with a point among them, an
 * exponent. */
static bool kit_parse_number(fx_ui_str s, double *out) {
    size_t i = 0, n = s.len;
    const char *c = s.ptr;
    bool negative = false, any = false;
    if (i < n && (c[i] == '-' || c[i] == '+')) negative = c[i++] == '-';
    uint64_t mantissa = 0;
    int exponent = 0;
    for (; i < n && c[i] >= '0' && c[i] <= '9'; i++, any = true)
        if (mantissa < 100000000000000000ull) mantissa = mantissa * 10 + (uint64_t)(c[i] - '0');
        else exponent++;
    if (i < n && c[i] == '.')
        for (i++; i < n && c[i] >= '0' && c[i] <= '9'; i++, any = true)
            if (mantissa < 100000000000000000ull) mantissa = mantissa * 10 + (uint64_t)(c[i] - '0'), exponent--;
    if (!any) return false;
    if (i < n && (c[i] == 'e' || c[i] == 'E')) {
        int sign = 1, e = 0;
        if (++i < n && (c[i] == '-' || c[i] == '+')) sign = c[i++] == '-' ? -1 : 1;
        if (i >= n || c[i] < '0' || c[i] > '9') return false;
        for (; i < n && c[i] >= '0' && c[i] <= '9'; i++) e = e < 10000 ? e * 10 + (c[i] - '0') : e;
        exponent += sign * e;
    }
    if (i != n) return false;
    double v = (double)mantissa, power = 1, base = 10;
    for (unsigned e = (unsigned)(exponent < 0 ? -exponent : exponent); e; e >>= 1, base *= base)
        if (e & 1) power *= base;
    v = exponent < 0 ? v / power : v * power;
    *out = negative ? -v : v;
    return __builtin_isfinite(*out);
}

FX_UI_API fx_ui_palette fx_ui_palette_derive(const fx_ui_base *b) {
    fx_ui_palette p = { 0 };
    fx_ui_color *k = p.ink;
    k[FX_UI_INK_WINDOW] = k[FX_UI_INK_BAR] = k[FX_UI_INK_HEADER] = k[FX_UI_INK_STATUS] = b->ground;
    k[FX_UI_INK_PANEL] = k[FX_UI_INK_TAB] = b->panel;
    k[FX_UI_INK_SCENE] = k[FX_UI_INK_LIST] = k[FX_UI_INK_FIELD] = b->surface;
    k[FX_UI_INK_MENU] = b->raised;
    k[FX_UI_INK_HOVER] = fx_ui_lerp(b->raised, b->text, 0.04f);
    k[FX_UI_INK_ROW_HOVER] = kit_alpha(b->text, 0.05f);
    k[FX_UI_INK_BORDER] = k[FX_UI_INK_GUIDE] = b->line;
    k[FX_UI_INK_ACCENT] = b->accent;
    k[FX_UI_INK_SELECTED] = fx_ui_lerp(b->panel, b->accent, 0.35f);
    k[FX_UI_INK_LIST_ALT] = fx_ui_lerp(b->surface, b->panel, 0.25f);
    k[FX_UI_INK_CHIP] = fx_ui_lerp(b->raised, b->text, 0.08f);
    k[FX_UI_INK_TEXT] = b->text, k[FX_UI_INK_DIM_TEXT] = b->dim_text, k[FX_UI_INK_DISABLED_TEXT] = b->faint_text;
    k[FX_UI_INK_GOOD] = b->good, k[FX_UI_INK_WARNING] = b->warning, k[FX_UI_INK_BAD] = b->bad;
    k[FX_UI_INK_FIELD_HOVER] = fx_ui_lerp(b->surface, b->raised, 0.5f);
    k[FX_UI_INK_FIELD_ACTIVE] = fx_ui_lerp(b->surface, b->ground, 0.5f);
    k[FX_UI_INK_BUTTON] = fx_ui_lerp(b->panel, b->text, 0.08f);
    k[FX_UI_INK_BUTTON_HOVER] = fx_ui_lerp(b->panel, b->text, 0.13f);
    k[FX_UI_INK_BUTTON_PRESSED] = fx_ui_lerp(b->panel, b->text, 0.04f);
    k[FX_UI_INK_BUTTON_EDGE] = fx_ui_lerp(b->panel, b->text, 0.14f);
    k[FX_UI_INK_HANDLE_HOVER] = fx_ui_lerp(b->accent, b->text, 0.25f);
    k[FX_UI_INK_SCROLLBAR] = fx_ui_lerp(b->panel, b->text, 0.12f);
    k[FX_UI_INK_COMPONENT_BAR] = fx_ui_lerp(b->panel, b->ground, 0.35f);
    k[FX_UI_INK_COMPONENT_BAR_HOVER] = fx_ui_lerp(b->panel, b->text, 0.02f);
    k[FX_UI_INK_X_AXIS] = b->x_axis, k[FX_UI_INK_Y_AXIS] = b->y_axis, k[FX_UI_INK_Z_AXIS] = b->z_axis, k[FX_UI_INK_W_AXIS] = b->w_axis;
    k[FX_UI_INK_BACKDROP] = fx_ui_hexa(0x000000A0);
    k[FX_UI_INK_DROP] = kit_alpha(b->accent, 0.25f);
    return p;
}

static const uint32_t kit_layers[16] = { 0x0C0D0F, 0x131417, 0x1D1F25, 0x1A1C21, 0x26282E, 0xFFFFFF, 0x8A8F98, 0x6E737C,
                                         0x3273EB, 0x3DBE64, 0xE6B450, 0xE2314A, 0xE25243, 0x58BC61, 0x4285F4, 0xE6B450 };
static const uint32_t kit_light[16] = { 0xE6E8EC, 0xFFFFFF, 0xF4F5F7, 0xFFFFFF, 0xD3D6DC, 0x1B1D22, 0x5B606B, 0x9AA0AA,
                                        0x2F6FE4, 0x2E9E55, 0xB7801A, 0xD2334A, 0xD0453A, 0x3E9E48, 0x2F6FE4, 0xB7801A };
/* grey and classic, in the order of the inks from WINDOW to GUIDE; classic's
 * accent is Oklab's, put in after. */
static const uint32_t kit_grey[] = { 0x181818, 0x181818, 0x343434, 0x181818, 0x343434, 0x141414, 0x2A2A2A, 0x404040, 0xFFFFFF12,
                                     0x464646, 0x2E70EA, 0x4B4B4B, 0x1D1D1D, 0x1A1A1A, 0x484848, 0x292929, 0xFFFFFF, 0x9E9E9E,
                                     0x6A6A6A, 0xB0E24D, 0xE6DB74, 0xFB5A5A, 0x181818, 0x131313, 0x101010, 0x48494C, 0x5A5B5F,
                                     0x3E3F42, 0x57585C, 0x77BBFF, 0x484848, 0x2A2A2A, 0x383838, 0xFB5A5A, 0xB0E24D, 0x4A82EE,
                                     0xE6DB74, 0x3A3A3A };
static const uint32_t kit_classic[] = { 0x1B1E23, 0x16191D, 0x22262C, 0x2A2F36, 0x22262C, 0x131518, 0x2B3038, 0x363C46, 0x2A2F36,
                                        0x3A4049, 0, 0x2F4A6E, 0x1C1F24, 0x1F2228, 0x2A2F36, 0x16191D, 0xD7DAE0, 0x8B929C,
                                        0x5C636D, 0x8CC56B, 0xE5B454, 0xE0736B, 0x1A1D21, 0x202328, 0x202328, 0x2A2F36, 0x363C46,
                                        0, 0, 0, 0x3A4049, 0x1D2126, 0x262A31, 0xE0736B, 0x8CC56B, 0x6B9AE0, 0xE5B454, 0x323841 };

static fx_ui_base kit_base_of(const uint32_t *c) {
    fx_ui_color k[16];
    for (int i = 0; i < 16; i++) k[i] = fx_ui_hex(c[i]);
    return (fx_ui_base){ k[0], k[1], k[2], k[3], k[4], k[5], k[6], k[7], k[8], k[9], k[10], k[11], k[12], k[13], k[14], k[15] };
}

FX_UI_API fx_ui_palette fx_ui_palette_preset(uint8_t which) {
    fx_ui_base layers = kit_base_of(which == FX_UI_PALETTE_LIGHT ? kit_light : kit_layers);
    fx_ui_palette p = fx_ui_palette_derive(&layers);
    if (which != FX_UI_PALETTE_GREY && which != FX_UI_PALETTE_CLASSIC) return p;
    const uint32_t *c = which == FX_UI_PALETTE_GREY ? kit_grey : kit_classic;
    for (uint8_t i = FX_UI_INK_WINDOW; i <= FX_UI_INK_GUIDE; i++) {
        uint32_t v = c[i - FX_UI_INK_WINDOW];
        p.ink[i] = v > 0xFFFFFF ? fx_ui_hexa(v) : fx_ui_hex(v);
    }
    if (which == FX_UI_PALETTE_CLASSIC) {
        fx_ui_color accent = fx_ui_oklch(0.68f, 0.14f, 250);
        p.ink[FX_UI_INK_ACCENT] = p.ink[FX_UI_INK_BUTTON_PRESSED] = p.ink[FX_UI_INK_HANDLE_HOVER] = accent;
        p.ink[FX_UI_INK_BUTTON_EDGE] = (fx_ui_color){ 0 };
    }
    p.ink[FX_UI_INK_DROP] = kit_alpha(p.ink[FX_UI_INK_ACCENT], 0.25f);
    return p;
}

static const char *const kit_ink_names[] = {
    "none", "window", "bar", "panel", "header", "tab", "scene", "menu", "hover", "row_hover", "border", "accent", "selected", "list",
    "list_alt", "chip", "status", "text", "dim_text", "disabled_text", "good", "warning", "bad", "field", "field_hover", "field_active",
    "button", "button_hover", "button_pressed", "button_edge", "handle_hover", "scrollbar", "component_bar", "component_bar_hover",
    "x_axis", "y_axis", "z_axis", "w_axis", "guide", "backdrop", "drop",
};

static bool kit_is(fx_ui_str s, const char *word) {
    size_t n = strlen(word);
    return s.len == n && memcmp(s.ptr, word, n) == 0;
}

static int kit_index_of(fx_ui_str name, const char *const *names, int count) {
    for (int i = 0; i < count; i++)
        if (kit_is(name, names[i])) return i;
    return -1;
}

FX_UI_API uint8_t fx_ui_ink_named(fx_ui_str name) {
    int at = kit_index_of(name, kit_ink_names, (int)(sizeof kit_ink_names / sizeof *kit_ink_names));
    if (at >= 0) return (uint8_t)at;
    if (name.len >= 5 && memcmp(name.ptr, "user", 4) == 0) {
        int n = 0;
        for (size_t i = 4; i < name.len; i++) {
            if (name.ptr[i] < '0' || name.ptr[i] > '9') return FX_UI_INK_NONE;
            n = n * 10 + name.ptr[i] - '0';
        }
        if (n < 16) return (uint8_t)(FX_UI_INK_USER0 + n);
    }
    return FX_UI_INK_NONE;
}

FX_UI_API const char *fx_ui_ink_name(uint8_t ink) {
    static const char *const users[16] = { "user0", "user1", "user2", "user3", "user4", "user5", "user6", "user7",
                                           "user8", "user9", "user10", "user11", "user12", "user13", "user14", "user15" };
    if (ink < FX_UI_INK_USER0) return kit_ink_names[ink];
    return ink < FX_UI_INK_COUNT ? users[ink - FX_UI_INK_USER0] : "none";
}

/* ---- Sizes ---------------------------------------------------------------- */

FX_UI_API fx_ui_metrics fx_ui_metrics_preset(uint8_t which) {
    switch (which) {
    case FX_UI_METRICS_COMPACT: return (fx_ui_metrics){ 12, 20, 20, 3, 0.75f };
    case FX_UI_METRICS_ROOMY: return (fx_ui_metrics){ 14, 28, 28, 5, 1.25f };
    case FX_UI_METRICS_CLASSIC: return (fx_ui_metrics){ 14, 20, 22, 3, 1 };
    default: return (fx_ui_metrics){ 13, 24, 24, 4, 1 };
    }
}

static uint16_t kit_clamp16(uint16_t v, uint16_t lo, uint16_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static uint16_t kit_step(float size, float by) { return (uint16_t)ui_max(1, __builtin_roundf(size * by)); }

static void kit_work_out(ui_kit *k, fx_ui_metrics given) {
    fx_ui_metrics m = { kit_clamp16(given.font_size, 9, 24), kit_clamp16(given.control_height, 16, 40),
                        kit_clamp16(given.row_height, 16, 40), given.corner_radius > 10 ? 10 : given.corner_radius,
                        __builtin_isfinite(given.spacing) ? ui_clamp(given.spacing, 0.5f, 2) : 1 };
    k->metrics = m;
    fx_ui_sizes *s = &k->sizes;
    s->font_size = m.font_size, s->small_size = m.font_size - 1, s->smaller_size = m.font_size - 2, s->smallest_size = m.font_size - 3;
    s->name_size = m.font_size + 1, s->title_size = (uint16_t)__builtin_roundf(m.font_size * 1.45f);
    float control = m.control_height, row = m.row_height;
    s->field_height = control, s->row_height = control + 4, s->header_height = control + 6, s->menubar_height = control + 8;
    s->tree_row = row;
    s->radius = m.corner_radius, s->radius_small = ui_max(s->radius - 1, 0);
    float by = m.spacing;
    s->hair = kit_step(2, by), s->tight = kit_step(4, by), s->normal = kit_step(6, by), s->loose = kit_step(8, by);
    s->wide = kit_step(12, by), s->section = kit_step(16, by);
}

/* ---- Looks ---------------------------------------------------------------- */

FX_UI_API uint8_t fx_ui_state_of(bool enabled, bool hover, bool active, bool selected, bool target) {
    return !enabled ? FX_UI_STATE_DISABLED : active ? FX_UI_STATE_ACTIVE : selected ? FX_UI_STATE_SELECTED : target ? FX_UI_STATE_TARGET
         : hover ? FX_UI_STATE_HOVER : FX_UI_STATE_NORMAL;
}

#define P(i) { FX_UI_INK_##i, 0, 0, 1 }
#define TW(i, t, b) { FX_UI_INK_##i, FX_UI_INK_##t, b, 1 }
#define AL(i, a) { FX_UI_INK_##i, 0, 0, a }
#define NO { 0, 0, 0, 1 }
/* Normal, hover, active, selected, disabled; a drop's target as hover. */
#define TONES(n, h, a, s, d) { n, h, a, s, d, h }
#define ALL(t) { t, t, t, t, t, t }
#define WORDS TONES(P(TEXT), P(TEXT), P(TEXT), P(TEXT), P(DISABLED_TEXT))
#define QUIET TONES(P(DIM_TEXT), P(TEXT), P(TEXT), P(TEXT), P(DISABLED_TEXT))
#define TARGETED { NO, NO, NO, NO, NO, P(ACCENT) }

static const fx_ui_recipe kit_recipes[FX_UI_LOOK_COUNT] = {
    [FX_UI_LOOK_PANEL] = { .fill = ALL(P(PANEL)), .text = WORDS, .corners = FX_UI_CORNERS_SHARP },
    [FX_UI_LOOK_BAR] = { .fill = ALL(P(BAR)), .text = QUIET, .corners = FX_UI_CORNERS_SHARP },
    [FX_UI_LOOK_HEADER] = { .fill = ALL(P(HEADER)), .text = QUIET, .corners = FX_UI_CORNERS_SHARP },
    [FX_UI_LOOK_SCENE] = { .fill = ALL(P(SCENE)), .text = WORDS, .corners = FX_UI_CORNERS_SHARP },
    [FX_UI_LOOK_WELL] = { .fill = TONES(P(FIELD), P(FIELD_HOVER), P(FIELD_ACTIVE), TW(FIELD, ACCENT, 0.22f), AL(FIELD, 0.5f)),
                          .edge = { NO, NO, AL(ACCENT, 0.75f), AL(ACCENT, 0.35f), NO, P(ACCENT) }, .text = WORDS,
                          .corners = FX_UI_CORNERS_NORMAL, .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_BUTTON] = { .fill = TONES(P(BUTTON), P(BUTTON_HOVER), P(BUTTON_PRESSED), P(SELECTED), AL(BUTTON, 0.35f)),
                            .edge = TONES(P(BUTTON_EDGE), P(BUTTON_EDGE), P(BUTTON_EDGE), P(BUTTON_EDGE), NO), .text = WORDS,
                            .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_PRIMARY] = { .fill = TONES(P(ACCENT), TW(ACCENT, TEXT, 0.12f), TW(ACCENT, WINDOW, 0.18f), P(ACCENT), AL(BUTTON, 0.35f)),
                             .edge = TONES(TW(ACCENT, TEXT, 0.22f), TW(ACCENT, TEXT, 0.22f), TW(ACCENT, TEXT, 0.22f), TW(ACCENT, TEXT, 0.22f), NO),
                             .text = WORDS, .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_DANGER] = { .fill = TONES(TW(BUTTON, BAD, 0.55f), TW(BUTTON, BAD, 0.7f), TW(BUTTON, BAD, 0.45f), P(BAD), AL(BUTTON, 0.35f)),
                            .edge = TONES(AL(BAD, 0.6f), AL(BAD, 0.8f), AL(BAD, 0.8f), AL(BAD, 0.8f), NO), .text = WORDS,
                            .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_GHOST] = { .fill = TONES(NO, P(HOVER), P(BUTTON_PRESSED), P(SELECTED), NO), .text = QUIET, .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_RAIL] = { .fill = TONES(NO, P(HOVER), P(BUTTON_PRESSED), P(MENU), NO), .text = QUIET, .corners = FX_UI_CORNERS_NORMAL,
                          .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_ROW] = { .fill = TONES(NO, P(ROW_HOVER), P(ROW_HOVER), P(SELECTED), NO), .edge = TARGETED, .text = WORDS, .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_LISTING] = { .fill = TONES(P(PANEL), TW(PANEL, TEXT, 0.05f), TW(PANEL, TEXT, 0.05f), P(SELECTED), AL(PANEL, 0.5f)),
                             .edge = TONES(P(BORDER), P(BORDER), P(BORDER), AL(ACCENT, 0.6f), P(BORDER)), .text = WORDS,
                             .corners = FX_UI_CORNERS_LARGE, .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_TILE] = { .fill = TONES(P(PANEL), TW(PANEL, TEXT, 0.06f), TW(PANEL, TEXT, 0.06f), P(SELECTED), AL(PANEL, 0.5f)),
                          .edge = { P(BORDER), P(BORDER), P(BORDER), AL(ACCENT, 0.6f), P(BORDER), P(ACCENT) }, .text = WORDS,
                          .corners = FX_UI_CORNERS_NORMAL, .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_ITEM] = { .fill = TONES(NO, P(HOVER), P(HOVER), P(SELECTED), NO), .edge = TARGETED, .text = WORDS, .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_TAB] = { .fill = TONES(NO, P(HOVER), P(HOVER), P(TAB), NO), .text = QUIET, .corners = FX_UI_CORNERS_TOP, .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_CHIP] = { .fill = ALL(P(CHIP)), .text = ALL(P(DIM_TEXT)) },
    [FX_UI_LOOK_POPUP] = { .fill = ALL(P(MENU)), .edge = ALL(P(BORDER)), .text = WORDS, .corners = FX_UI_CORNERS_NORMAL,
                           .elevation = FX_UI_ELEVATION_RAISED, .moves = FX_UI_MOVES_DROPS },
    [FX_UI_LOOK_TOOLTIP] = { .fill = ALL(P(MENU)), .edge = ALL(P(BORDER)), .text = WORDS, .elevation = FX_UI_ELEVATION_RAISED, .moves = FX_UI_MOVES_SHOWS },
    [FX_UI_LOOK_DIALOG] = { .fill = ALL(P(PANEL)), .edge = ALL(P(BORDER)), .text = WORDS, .corners = FX_UI_CORNERS_LARGE,
                            .elevation = FX_UI_ELEVATION_FLOATING, .moves = FX_UI_MOVES_POPS },
    [FX_UI_LOOK_DIALOG_FOOT] = { .fill = ALL(TW(PANEL, WINDOW, 0.45f)), .edge = ALL(P(BORDER)), .sides = FX_UI_SIDES_HEAD, .text = WORDS,
                                 .corners = FX_UI_CORNERS_FOOT },
    [FX_UI_LOOK_SHEET] = { .fill = ALL(P(PANEL)), .edge = ALL(P(BORDER)), .text = WORDS, .corners = FX_UI_CORNERS_NORMAL },
    [FX_UI_LOOK_CARD] = { .fill = ALL(P(PANEL)), .edge = ALL(P(BORDER)), .text = WORDS, .corners = FX_UI_CORNERS_NORMAL, .elevation = FX_UI_ELEVATION_RAISED },
    [FX_UI_LOOK_CARD_HEADER] = { .fill = TONES(P(COMPONENT_BAR), P(COMPONENT_BAR_HOVER), P(COMPONENT_BAR_HOVER), P(COMPONENT_BAR), P(COMPONENT_BAR)),
                                 .text = WORDS, .corners = FX_UI_CORNERS_TOP, .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_SEGMENT] = { .fill = ALL(P(FIELD)), .edge = ALL(P(BORDER)), .text = WORDS, .corners = FX_UI_CORNERS_NORMAL },
    [FX_UI_LOOK_TOOLBAR] = { .fill = ALL(P(PANEL)), .edge = ALL(P(BORDER)), .sides = FX_UI_SIDES_FOOT, .text = QUIET, .corners = FX_UI_CORNERS_SHARP },
    [FX_UI_LOOK_RULE] = { .fill = ALL(P(BORDER)), .text = WORDS, .corners = FX_UI_CORNERS_SHARP },
    [FX_UI_LOOK_PLATE] = { .fill = ALL(P(CHIP)), .edge = ALL(P(BORDER)), .text = WORDS, .corners = FX_UI_CORNERS_LARGE },
    [FX_UI_LOOK_MARKER] = { .fill = ALL(P(ACCENT)), .text = WORDS },
    [FX_UI_LOOK_GROUND] = { .fill = ALL(P(WINDOW)), .text = WORDS, .corners = FX_UI_CORNERS_SHARP },
    [FX_UI_LOOK_INSET] = { .fill = ALL(P(WINDOW)), .text = WORDS, .corners = FX_UI_CORNERS_LARGE },
    [FX_UI_LOOK_SUNK] = { .fill = ALL(P(LIST)), .text = WORDS, .corners = FX_UI_CORNERS_SHARP },
    [FX_UI_LOOK_STRIPE] = { .fill = TONES(P(LIST_ALT), P(ROW_HOVER), P(ROW_HOVER), P(SELECTED), P(LIST_ALT)), .edge = TARGETED, .text = WORDS,
                            .moves = FX_UI_MOVES_FADES },
    [FX_UI_LOOK_GROOVE] = { .fill = ALL(P(WINDOW)), .edge = ALL(P(BORDER)), .sides = FX_UI_SIDES_FOOT, .text = WORDS, .corners = FX_UI_CORNERS_SHARP },
    [FX_UI_LOOK_HEAD_BLOCK] = { .fill = ALL(P(COMPONENT_BAR)), .edge = ALL(P(BORDER)), .text = WORDS, .corners = FX_UI_CORNERS_NORMAL },
    [FX_UI_LOOK_ICON_TILE] = { .fill = ALL(AL(ACCENT, 0.16f)), .edge = ALL(AL(ACCENT, 0.3f)), .text = ALL(TW(ACCENT, TEXT, 0.45f)),
                               .corners = FX_UI_CORNERS_LARGE },
};

static const char *const kit_look_names[FX_UI_LOOK_COUNT] = {
    "default", "panel", "bar", "header", "scene", "well", "button", "primary", "ghost", "rail", "row", "item", "tile", "listing",
    "tab", "chip", "popup", "tooltip", "dialog", "dialog_foot", "card", "sheet", "card_header", "segment", "toolbar", "rule",
    "icon_tile", "plate", "marker", "ground", "inset", "sunk", "stripe", "groove", "head_block", "danger",
};

/* ---- The kit -------------------------------------------------------------- */

static ui_kit *kit_create(void) {
    ui_kit *k = calloc(1, sizeof *k);
    if (!k) return NULL;
    k->palette = k->blend_to = fx_ui_palette_preset(FX_UI_PALETTE_DARK);
    k->base = kit_base_of(kit_layers);
    kit_work_out(k, fx_ui_metrics_preset(FX_UI_METRICS_STANDARD));
    memcpy(k->recipes, kit_recipes, sizeof kit_recipes);
    static const fx_ui_motion motions[FX_UI_MOTIONS] = { { 0.08f, FX_UI_CURVE_EASE_OUT }, { 0.12f, FX_UI_CURVE_EASE_OUT },
                                                         { 0.12f, FX_UI_CURVE_EASE_OUT }, { 0.12f, FX_UI_CURVE_EASE_IN_OUT },
                                                         { 0.14f, FX_UI_CURVE_EASE_IN_OUT }, { 0.16f, FX_UI_CURVE_EASE_IN_OUT },
                                                         { 0.2f, FX_UI_CURVE_EASE_IN_OUT } };
    memcpy(k->motions, motions, sizeof motions);
    k->pace = 1;
    k->table = UI_NONE;
    return k;
}

static void kit_free(ui_kit *k) {
    if (!k) return;
    ui_free(k->tracks), ui_free(k->glides), ui_free(k->slots);
    ui_map_free(&k->track_index), ui_map_free(&k->glide_index), ui_map_free(&k->slot_index);
    free(k);
}

/* Forget what was not asked for last frame: a vector compacted and its map
 * built again. */
#define KIT_SWEEP(v, index, frame)                                                                                      \
    do {                                                                                                                \
        uint32_t kept = 0;                                                                                              \
        for (uint32_t i = 0; i < (v).len; i++)                                                                          \
            if ((v).items[i].seen == (frame)) (v).items[kept++] = (v).items[i];                                         \
        if (kept != (v).len || (index).len != kept) {                                                                   \
            (v).len = kept;                                                                                             \
            ui_map_clear(&(index));                                                                                     \
            for (uint32_t i = 0; i < kept; i++) ui_map_put(&(index), (v).items[i].key, i);                              \
        }                                                                                                               \
    } while (0)

static void kit_frame(fx_ui *ui) {
    ui_kit *k = ui->kit;
    float delta = (float)(ui->now - k->last_now);
    k->last_now = ui->now;
    if (k->blend_seconds > 0 && k->blend_t < 1) {
        k->blend_t = ui_min(1, k->blend_t + ui_max(delta, 0) / k->blend_seconds);
        float t = fx_ui_ease(FX_UI_CURVE_EASE_IN_OUT, k->blend_t);
        for (int i = 0; i < FX_UI_INK_COUNT; i++) k->palette.ink[i] = fx_ui_lerp(k->blend_from.ink[i], k->blend_to.ink[i], t);
        k->moving = true;
    }
    KIT_SWEEP(k->tracks, k->track_index, k->frame);
    KIT_SWEEP(k->glides, k->glide_index, k->frame);
    KIT_SWEEP(k->slots, k->slot_index, k->frame);
    k->frame++;
    k->delta = ui_clamp(delta, 0, 1.0f / 30);
    k->frame_delta = ui_max(delta, 0);
    k->tails = 0;
    k->moved = k->moving;
    k->moving = false;
    k->submenu_depth = 0;
    k->table = UI_NONE;
}

/* `name`'s slot, made empty the first time and kept while asked for. */
static kit_slot *kit_slot_of(fx_ui *ui, uint32_t key) {
    ui_kit *k = ui->kit;
    uint32_t at = ui_map_find(&k->slot_index, key);
    if (at == UI_NONE) {
        kit_slot *made = ui_more(k->slots);
        if (!made || !ui_map_put(&k->slot_index, key, k->slots.len - 1)) {
            static kit_slot spare;
            if (made) k->slots.len--;
            spare = (kit_slot){ .key = key };
            return &spare;
        }
        *made = (kit_slot){ .key = key, .seen = k->frame };
        return made;
    }
    kit_slot *s = &k->slots.items[at];
    s->seen = k->frame;
    return s;
}

/* A slot kept without being drawn this frame: so that it lasts. */
static kit_slot *kit_slot_find(fx_ui *ui, uint32_t key) {
    uint32_t at = ui_map_find(&ui->kit->slot_index, key);
    return at == UI_NONE ? NULL : &ui->kit->slots.items[at];
}

/* "<id>-<part>", in a buffer of the kit's, several kept at once. An id that is
 * too long for it, as a path may be, is cut, and ends in the number of all of
 * it: others may begin the same. */
static fx_ui_str kit_part(fx_ui *ui, fx_ui_str id, const char *part) {
    enum { MOST = 96, DIGITS = 8 };
    ui_kit *k = ui->kit;
    char *into = k->names[k->names_next++ % 24];
    size_t base = id.len <= MOST ? id.len : MOST - DIGITS, len = base;
    if (base) memcpy(into, id.ptr, base);
    if (id.len > MOST)
        for (uint32_t number = fx_ui_identify(id), digit = 0; digit < DIGITS; digit++) into[len++] = "0123456789abcdef"[number >> (4 * digit) & 15];
    into[len++] = '-';
    while (*part && len < 127) into[len++] = *part++;
    return (fx_ui_str){ into, len };
}

static fx_ui_str kit_numbered(fx_ui *ui, fx_ui_str id, const char *part, uint32_t n) {
    char number[40];
    kit_text t = { number, 0, sizeof number };
    kit_adds(&t, part);
    kit_addi(&t, n, 0);
    kit_end(&t);
    return kit_part(ui, id, number);
}

/* ---- The theme in effect -------------------------------------------------- */

FX_UI_API void fx_ui_kit_set_palette(fx_ui *ui, const fx_ui_palette *palette) {
    ui->kit->palette = ui->kit->blend_to = *palette;
    ui->kit->blend_seconds = 0;
}

FX_UI_API void fx_ui_kit_blend_palette(fx_ui *ui, const fx_ui_palette *palette, float seconds) {
    ui_kit *k = ui->kit;
    if (!(seconds > 0) || k->pace <= 0) return fx_ui_kit_set_palette(ui, palette);
    k->blend_from = k->palette, k->blend_to = *palette;
    k->blend_t = 0, k->blend_seconds = seconds * k->pace;
}

FX_UI_API const fx_ui_palette *fx_ui_kit_palette(const fx_ui *ui) { return &ui->kit->palette; }

FX_UI_API void fx_ui_kit_set_ink(fx_ui *ui, uint8_t ink, fx_ui_color color) {
    if (ink == FX_UI_INK_NONE || ink >= FX_UI_INK_COUNT) return;
    ui->kit->palette.ink[ink] = ui->kit->blend_to.ink[ink] = ui->kit->blend_from.ink[ink] = color;
}

FX_UI_API fx_ui_color fx_ui_kit_ink(const fx_ui *ui, uint8_t ink) {
    return ink && ink < FX_UI_INK_COUNT ? ui->kit->palette.ink[ink] : (fx_ui_color){ 0 };
}

FX_UI_API void fx_ui_kit_set_metrics(fx_ui *ui, fx_ui_metrics metrics) { kit_work_out(ui->kit, metrics); }
FX_UI_API fx_ui_metrics fx_ui_kit_metrics(const fx_ui *ui) { return ui->kit->metrics; }
FX_UI_API const fx_ui_sizes *fx_ui_kit_sizes(const fx_ui *ui) { return &ui->kit->sizes; }

FX_UI_API void fx_ui_kit_set_fonts(fx_ui *ui, uint16_t strong, uint16_t icons) {
    ui->kit->sizes.strong_font = strong;
    ui->kit->sizes.icon_font = icons;
}

static const fx_ui_recipe *kit_recipe(const ui_kit *k, uint8_t look) {
    return &k->recipes[look < FX_UI_LOOK_MAX ? look : FX_UI_LOOK_PANEL];
}

FX_UI_API void fx_ui_kit_set_recipe(fx_ui *ui, uint8_t look, const fx_ui_recipe *recipe) {
    if (look != FX_UI_LOOK_DEFAULT && look < FX_UI_LOOK_MAX) ui->kit->recipes[look] = *recipe;
}
FX_UI_API fx_ui_recipe fx_ui_kit_recipe(const fx_ui *ui, uint8_t look) { return *kit_recipe(ui->kit, look); }
FX_UI_API void fx_ui_kit_reset_recipes(fx_ui *ui) {
    memset(ui->kit->recipes, 0, sizeof ui->kit->recipes);
    memcpy(ui->kit->recipes, kit_recipes, sizeof kit_recipes);
}

FX_UI_API void fx_ui_kit_set_dress_hook(fx_ui *ui, fx_ui_dress_fn hook, void *context) {
    ui->kit->hook = hook;
    ui->kit->hook_context = context;
}

static fx_ui_color kit_tone(const ui_kit *k, fx_ui_tone t) {
    if (t.ink == FX_UI_INK_NONE || t.ink >= FX_UI_INK_COUNT) return (fx_ui_color){ 0 };
    fx_ui_color c = k->palette.ink[t.ink];
    if (t.toward && t.toward < FX_UI_INK_COUNT) c = fx_ui_lerp(c, k->palette.ink[t.toward], t.by);
    float alpha = t.alpha > 0 ? t.alpha : 1;
    return alpha < 1 ? kit_alpha(c, c.a * alpha) : c;
}

static fx_ui_padding kit_sides(uint8_t sides, uint16_t w) {
    switch (sides) {
    case FX_UI_SIDES_FOOT: return (fx_ui_padding){ 0, 0, 0, w };
    case FX_UI_SIDES_HEAD: return (fx_ui_padding){ 0, 0, w, 0 };
    case FX_UI_SIDES_LEFT: return (fx_ui_padding){ w, 0, 0, 0 };
    case FX_UI_SIDES_RIGHT: return (fx_ui_padding){ 0, w, 0, 0 };
    default: return FX_UI_PAD_ALL(w);
    }
}

static fx_ui_corners kit_corners(const ui_kit *k, uint8_t corners) {
    float r = k->sizes.radius, small = k->sizes.radius_small;
    switch (corners) {
    case FX_UI_CORNERS_SHARP: return FX_UI_RADIUS(0);
    case FX_UI_CORNERS_NORMAL: return FX_UI_RADIUS(r);
    case FX_UI_CORNERS_LARGE: return FX_UI_RADIUS(r + 2);
    case FX_UI_CORNERS_TOP: return (fx_ui_corners){ small, small, 0, 0 };
    case FX_UI_CORNERS_FOOT: return (fx_ui_corners){ 0, 0, r + 2, r + 2 };
    case FX_UI_CORNERS_PILL: return FX_UI_RADIUS(9999);
    default: return FX_UI_RADIUS(small);
    }
}

static fx_ui_shadow kit_shadow(uint8_t elevation) {
    if (elevation == FX_UI_ELEVATION_RAISED) return (fx_ui_shadow){ { 0, 0, 0, 0.35f }, 10, { 0, 3 }, 0 };
    if (elevation == FX_UI_ELEVATION_FLOATING) return (fx_ui_shadow){ { 0, 0, 0, 0.5f }, 28, { 0, 10 }, 0 };
    return (fx_ui_shadow){ 0 };
}

FX_UI_API fx_ui_dressing fx_ui_kit_surface(const fx_ui *ui, uint8_t look, uint8_t state) {
    const ui_kit *k = ui->kit;
    const fx_ui_recipe *r = kit_recipe(k, look);
    uint8_t s = state < FX_UI_STATES ? state : FX_UI_STATE_NORMAL;
    return (fx_ui_dressing){ kit_tone(k, r->fill[s]), kit_tone(k, r->edge[s]), kit_tone(k, r->text[s]),
                             kit_sides(r->sides, r->edge_width ? r->edge_width : 1), kit_corners(k, r->corners), kit_shadow(r->elevation) };
}

FX_UI_API fx_ui_color fx_ui_look_text(const fx_ui *ui, uint8_t look, uint8_t state) { return fx_ui_kit_surface(ui, look, state).text; }

/* `t` of the way from `a` to `b`; from or to nothing in the other's own
 * colour rather than through black. */
static fx_ui_color kit_fade(fx_ui_color a, fx_ui_color b, float t) {
    if (t <= 0) return a;
    if (t >= 1) return b;
    return fx_ui_lerp(a.a <= 0 ? kit_alpha(b, 0) : a, b.a <= 0 ? kit_alpha(a, 0) : b, t);
}

static kit_held *kit_hold(ui_kit *k) { return &k->held[k->held_next++ % 32]; }

static fx_ui_declaration kit_moved(fx_ui *ui, fx_ui_declaration d, uint8_t moves) {
    if (!d.id.len || moves == FX_UI_MOVES_STILL || moves == FX_UI_MOVES_FADES) return d;
    ui_kit *k = ui->kit;
    float opacity = 1, scale = 1;
    if (moves == FX_UI_MOVES_LANDS) {
        float t = fx_ui_toward(ui, d.id, FX_UI_MOTION_REVEAL, 1);
        if (t >= 1) return d;
        opacity = t, scale = 0.97f + 0.03f * t;
    } else {
        float t = fx_ui_reveal(ui, d.id, FX_UI_MOTION_REVEAL);
        if (t >= 1) return d;
        if (moves == FX_UI_MOVES_POPS) scale = 0.97f + 0.03f * t;
        else opacity = t;
        if (moves == FX_UI_MOVES_DROPS && d.floating) {
            kit_held *h = kit_hold(k);
            h->floating = *d.floating;
            h->floating.offset.y += (h->floating.anchor.element_y == FX_UI_BOTTOM ? 1.0f : -1.0f) * 4 * (1 - t);
            d.floating = &h->floating;
        }
    }
    kit_held *h = kit_hold(k);
    if (opacity < 1) {
        h->ink = d.ink ? *d.ink : FX_UI_FADE(1);
        h->ink.opacity *= opacity;
        d.ink = &h->ink;
    }
    if (scale != 1) {
        h->scale = FX_UI_SCALE(scale);
        d.scale = &h->scale;
    }
    return d;
}

FX_UI_API fx_ui_declaration fx_ui_dress(fx_ui *ui, fx_ui_declaration d, uint8_t look, uint8_t state) {
    ui_kit *k = ui->kit;
    const fx_ui_recipe *r = kit_recipe(k, look);
    fx_ui_dressing s;
    if (r->moves == FX_UI_MOVES_FADES && d.id.len) {
        float lit = fx_ui_toward(ui, d.id, FX_UI_MOTION_HOVER,
                                 state == FX_UI_STATE_HOVER || state == FX_UI_STATE_TARGET || state == FX_UI_STATE_ACTIVE ? 1.0f : 0.0f);
        float picked = fx_ui_toward(ui, d.id, FX_UI_MOTION_SELECT, state == FX_UI_STATE_SELECTED ? 1.0f : 0.0f);
        if (state == FX_UI_STATE_ACTIVE || state == FX_UI_STATE_DISABLED) s = fx_ui_kit_surface(ui, look, state);
        else {
            s = fx_ui_kit_surface(ui, look, FX_UI_STATE_NORMAL);
            fx_ui_dressing over = fx_ui_kit_surface(ui, look, state == FX_UI_STATE_TARGET ? FX_UI_STATE_TARGET : FX_UI_STATE_HOVER);
            fx_ui_dressing chosen = fx_ui_kit_surface(ui, look, FX_UI_STATE_SELECTED);
            s.fill = kit_fade(kit_fade(s.fill, over.fill, lit), chosen.fill, picked);
            s.edge = kit_fade(kit_fade(s.edge, over.edge, lit), chosen.edge, picked);
        }
    } else {
        d = kit_moved(ui, d, r->moves);
        s = fx_ui_kit_surface(ui, look, state);
    }
    d.background_color = s.fill;
    d.border = s.edge.a <= 0 ? (fx_ui_border){ 0 } : (fx_ui_border){ s.edge, s.edge_width, FX_UI_BORDER_INSIDE };
    d.corner_radius = s.corners;
    d.shadow = s.shadow;
    if (k->hook) k->hook(k->hook_context, look, state, &d);
    return d;
}

/* A shape of colours of its own: a fill, an edge, corners, a motion. */
typedef struct kit_shape {
    fx_ui_color fill;
    bool has_edge;
    fx_ui_color edge;
    uint16_t edge_width;
    uint8_t sides, corners, moves;
    /* Round across this many units, in place of the corners. */
    float round;
} kit_shape;

static fx_ui_declaration kit_shaped(fx_ui *ui, fx_ui_declaration d, kit_shape s) {
    d = kit_moved(ui, d, s.moves);
    d.background_color = s.fill;
    d.border = s.has_edge ? (fx_ui_border){ s.edge, kit_sides(s.sides, s.edge_width ? s.edge_width : 1), FX_UI_BORDER_INSIDE } : (fx_ui_border){ 0 };
    d.corner_radius = s.round > 0 ? FX_UI_RADIUS(s.round / 2) : kit_corners(ui->kit, s.corners);
    return d;
}

/* ---- Motion --------------------------------------------------------------- */

FX_UI_API float fx_ui_ease(uint8_t curve, float t) {
    float x = ui_clamp(t, 0, 1);
    switch (curve) {
    case FX_UI_CURVE_EASE_OUT: return 1 - (1 - x) * (1 - x) * (1 - x);
    case FX_UI_CURVE_EASE_IN_OUT: return x * x * (3 - 2 * x);
    case FX_UI_CURVE_EASE_IN: return x * x * x;
    case FX_UI_CURVE_BACK_OUT: {
        float y = x - 1;
        return 1 + 2.70158f * y * y * y + 1.70158f * y * y;
    }
    default: return x;
    }
}

FX_UI_API void fx_ui_kit_set_motion(fx_ui *ui, uint8_t kind, fx_ui_motion motion) {
    if (kind < FX_UI_MOTIONS) ui->kit->motions[kind] = motion;
}
FX_UI_API void fx_ui_kit_set_pace(fx_ui *ui, float pace) { ui->kit->pace = __builtin_isfinite(pace) ? ui_max(pace, 0) : 1; }
FX_UI_API bool fx_ui_animating(const fx_ui *ui) { return ui->kit->moved || ui->kit->moving; }

static uint32_t kit_key(fx_ui_str name, uint8_t kind) { return fx_ui_identify(name) ^ ((uint32_t)kind + 1) * 0x9E3779B1u; }

static float kit_seconds(const ui_kit *k, uint8_t kind) {
    return ui_max(k->motions[kind < FX_UI_MOTIONS ? kind : 0].seconds * k->pace, 0.0001f);
}

static float kit_go(fx_ui *ui, fx_ui_str name, uint8_t kind, float target, float first) {
    ui_kit *k = ui->kit;
    if (k->pace <= 0 || kind >= FX_UI_MOTIONS) return target;
    uint32_t key = kit_key(name, kind), at = ui_map_find(&k->track_index, key);
    kit_track *track;
    if (at == UI_NONE) {
        track = ui_more(k->tracks);
        if (!track || !ui_map_put(&k->track_index, key, k->tracks.len - 1)) {
            if (track) k->tracks.len--;
            return target;
        }
        *track = (kit_track){ key, k->frame, first };
    } else {
        track = &k->tracks.items[at];
        if (track->seen != k->frame) {
            float step = k->delta / kit_seconds(k, kind);
            track->at = track->at < target ? ui_min(track->at + step, target) : ui_max(track->at - step, target);
            track->seen = k->frame;
        }
    }
    if (track->at != target) k->moving = true;
    uint8_t curve = k->motions[kind].curve;
    return target >= track->at ? fx_ui_ease(curve, track->at) : 1 - fx_ui_ease(curve, 1 - track->at);
}

FX_UI_API float fx_ui_toward(fx_ui *ui, fx_ui_str name, uint8_t kind, float target) { return kit_go(ui, name, kind, target, target); }
FX_UI_API float fx_ui_reveal(fx_ui *ui, fx_ui_str name, uint8_t kind) { return kit_go(ui, name, kind, 1, 0); }

FX_UI_API void fx_ui_replay(fx_ui *ui, fx_ui_str name, uint8_t kind, float wait) {
    ui_kit *k = ui->kit;
    if (k->pace <= 0 || kind >= FX_UI_MOTIONS) return;
    kit_go(ui, name, kind, 1, 1);
    uint32_t at = ui_map_find(&k->track_index, kit_key(name, kind));
    if (at == UI_NONE) return;
    /* Below nought for the wait: it moves up through it as through the rest. */
    k->tracks.items[at].at = -ui_max(wait, 0) / kit_seconds(k, kind);
    k->moving = true;
}

static fx_ui_box kit_between(fx_ui_box a, fx_ui_box b, float t) {
    return ui_box(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.width + (b.width - a.width) * t, a.height + (b.height - a.height) * t);
}

FX_UI_API fx_ui_box fx_ui_follow(fx_ui *ui, fx_ui_str name, uint8_t kind, fx_ui_box target) {
    ui_kit *k = ui->kit;
    if (k->pace <= 0 || kind >= FX_UI_MOTIONS) return target;
    uint32_t key = kit_key(name, kind), at = ui_map_find(&k->glide_index, key);
    kit_glide *g;
    if (at == UI_NONE) {
        g = ui_more(k->glides);
        if (!g || !ui_map_put(&k->glide_index, key, k->glides.len - 1)) {
            if (g) k->glides.len--;
            return target;
        }
        *g = (kit_glide){ key, k->frame, target, target, 1 };
    } else g = &k->glides.items[at];
    uint8_t curve = k->motions[kind].curve;
    if (g->seen != k->frame) {
        g->at = ui_min(1, g->at + k->delta / kit_seconds(k, kind));
        g->seen = k->frame;
    }
    if (memcmp(&g->to, &target, sizeof target) != 0) {
        g->from = kit_between(g->from, g->to, fx_ui_ease(curve, g->at));
        g->to = target;
        g->at = 0;
    }
    if (g->at < 1) k->moving = true;
    return kit_between(g->from, g->to, fx_ui_ease(curve, g->at));
}

/* ---- Keys ----------------------------------------------------------------- */

FX_UI_API void fx_ui_set_control(fx_ui *ui, bool held) { ui->control = held; }
FX_UI_API void fx_ui_press_escape(fx_ui *ui) { ui->escape = true; }
FX_UI_API bool fx_ui_escape_pressed(const fx_ui *ui) { return ui->escape; }

/* ---- A theme's text ------------------------------------------------------- */

static const char *kit_find(const char *s, size_t n, char c) {
    for (size_t i = 0; i < n; i++)
        if (s[i] == c) return s + i;
    return NULL;
}

static fx_ui_str kit_trim(fx_ui_str s) {
    while (s.len && (*s.ptr == ' ' || *s.ptr == '\t' || *s.ptr == '\r')) s.ptr++, s.len--;
    while (s.len && (s.ptr[s.len - 1] == ' ' || s.ptr[s.len - 1] == '\t' || s.ptr[s.len - 1] == '\r')) s.len--;
    return s;
}

/* `s` split at the first `c`: what is before it in `head`, after it in the
 * answer. False with no `c`. */
static bool kit_split(fx_ui_str s, char c, fx_ui_str *head, fx_ui_str *rest) {
    const char *at = kit_find(s.ptr, s.len, c);
    if (!at) return false;
    *head = kit_trim((fx_ui_str){ s.ptr, (size_t)(at - s.ptr) });
    *rest = kit_trim((fx_ui_str){ at + 1, s.len - (size_t)(at - s.ptr) - 1 });
    return true;
}

static bool kit_number(fx_ui_str s, double *out) { return kit_parse_number(s, out); }

static bool kit_parse_tone(ui_kit *k, fx_ui_str s, fx_ui_tone *out) {
    fx_ui_tone t = { 0, 0, 0, 1 };
    fx_ui_str head, rest;
    double v;
    if (kit_split(s, '@', &head, &rest)) {
        if (!kit_number(rest, &v)) return false;
        t.alpha = (float)v;
        s = head;
    }
    if (s.len && *s.ptr == '#') {
        fx_ui_color c;
        if (!fx_ui_parse_hex(s, &c) || k->theme_user == 0) return false;
        t.ink = (uint8_t)(FX_UI_INK_USER0 + --k->theme_user);
        k->palette.ink[t.ink] = k->blend_to.ink[t.ink] = c;
    } else {
        if (kit_split(s, '~', &head, &rest)) {
            fx_ui_str toward, by;
            if (!kit_split(rest, ':', &toward, &by) || !kit_number(by, &v) || !(t.toward = fx_ui_ink_named(toward))) return false;
            t.by = (float)v;
            s = head;
        }
        t.ink = fx_ui_ink_named(s);
        if (!t.ink && !kit_is(s, "none")) return false;
    }
    *out = t;
    return true;
}

static bool kit_look_line(fx_ui *ui, fx_ui_str key, fx_ui_str value) {
    ui_kit *k = ui->kit;
    fx_ui_str name, part, state = { 0 };
    if (!kit_split(key, '.', &name, &part)) return false;
    int look = kit_index_of(name, kit_look_names, FX_UI_LOOK_COUNT);
    if (look < 0 && name.len > 4 && memcmp(name.ptr, "look", 4) == 0) {
        double n;
        if (kit_number((fx_ui_str){ name.ptr + 4, name.len - 4 }, &n) && n >= FX_UI_LOOK_COUNT && n < FX_UI_LOOK_MAX) look = (int)n;
    }
    if (look <= 0) return false;
    fx_ui_recipe *r = &k->recipes[look];
    fx_ui_str which = part;
    kit_split(part, '.', &which, &state);
    static const char *const states[] = { "normal", "hover", "active", "selected", "disabled", "target" };
    fx_ui_tone *tones = kit_is(which, "fill") ? r->fill : kit_is(which, "edge") ? r->edge : kit_is(which, "text") ? r->text : NULL;
    if (tones) {
        fx_ui_tone t;
        if (!kit_parse_tone(k, value, &t)) return false;
        if (!state.len) {
            for (int s = 0; s < FX_UI_STATES; s++) tones[s] = t;
            return true;
        }
        int s = kit_index_of(state, states, FX_UI_STATES);
        if (s < 0) return false;
        tones[s] = t;
        return true;
    }
    static const char *const sides[] = { "all", "foot", "head", "left", "right" };
    static const char *const corners[] = { "small", "sharp", "normal", "large", "top", "foot", "pill" };
    static const char *const elevations[] = { "flat", "raised", "floating" };
    static const char *const moves[] = { "still", "fades", "drops", "pops", "shows", "lands" };
    int at;
    double n;
    if (kit_is(which, "sides") && (at = kit_index_of(value, sides, 5)) >= 0) return r->sides = (uint8_t)at, true;
    if (kit_is(which, "corners") && (at = kit_index_of(value, corners, 7)) >= 0) return r->corners = (uint8_t)at, true;
    if (kit_is(which, "elevation") && (at = kit_index_of(value, elevations, 3)) >= 0) return r->elevation = (uint8_t)at, true;
    if (kit_is(which, "moves") && (at = kit_index_of(value, moves, 6)) >= 0) return r->moves = (uint8_t)at, true;
    if (kit_is(which, "edge_width") && kit_number(value, &n) && n >= 0 && n < 64) return r->edge_width = (uint16_t)n, true;
    return false;
}

static const char *const kit_base_names[16] = { "ground", "surface", "panel", "raised", "line", "text", "dim_text", "faint_text",
                                                "accent", "good", "warning", "bad", "x_axis", "y_axis", "z_axis", "w_axis" };
static const char *const kit_palette_names[] = { "dark", "grey", "classic", "light" };
static const char *const kit_metric_presets[] = { "standard", "compact", "roomy", "classic" };

static bool kit_theme_line(fx_ui *ui, fx_ui_str key, fx_ui_str value) {
    ui_kit *k = ui->kit;
    fx_ui_str head, rest;
    int at;
    double n;
    if (kit_is(key, "palette") && (at = kit_index_of(value, kit_palette_names, 4)) >= 0) {
        fx_ui_palette p = fx_ui_palette_preset((uint8_t)at);
        memcpy(p.ink + FX_UI_INK_USER0, k->palette.ink + FX_UI_INK_USER0, 16 * sizeof(fx_ui_color));
        k->base = kit_base_of(at == FX_UI_PALETTE_LIGHT ? kit_light : kit_layers);
        fx_ui_kit_set_palette(ui, &p);
        return true;
    }
    if (kit_is(key, "metrics") && (at = kit_index_of(value, kit_metric_presets, 4)) >= 0) {
        kit_work_out(k, fx_ui_metrics_preset((uint8_t)at));
        return true;
    }
    if (!kit_split(key, '.', &head, &rest)) {
        uint8_t ink = fx_ui_ink_named(key);
        fx_ui_color c;
        if (!ink || !fx_ui_parse_hex(value, &c)) return false;
        fx_ui_kit_set_ink(ui, ink, c);
        return true;
    }
    if (kit_is(head, "look")) return kit_look_line(ui, rest, value);
    if (kit_is(head, "base") && (at = kit_index_of(rest, kit_base_names, 16)) >= 0) {
        fx_ui_color c;
        if (!fx_ui_parse_hex(value, &c)) return false;
        (&k->base.ground)[at] = c;
        fx_ui_palette p = fx_ui_palette_derive(&k->base);
        memcpy(p.ink + FX_UI_INK_USER0, k->palette.ink + FX_UI_INK_USER0, 16 * sizeof(fx_ui_color));
        fx_ui_kit_set_palette(ui, &p);
        return true;
    }
    if (kit_is(head, "metrics") && kit_number(value, &n) && n >= 0 && n <= 1000) {
        fx_ui_metrics m = k->metrics;
        if (kit_is(rest, "font_size")) m.font_size = (uint16_t)n;
        else if (kit_is(rest, "control_height")) m.control_height = (uint16_t)n;
        else if (kit_is(rest, "row_height")) m.row_height = (uint16_t)n;
        else if (kit_is(rest, "corner_radius")) m.corner_radius = (uint16_t)n;
        else if (kit_is(rest, "spacing")) m.spacing = (float)n;
        else return false;
        kit_work_out(k, m);
        return true;
    }
    if (kit_is(head, "motion") && kit_is(rest, "pace") && kit_number(value, &n)) return fx_ui_kit_set_pace(ui, (float)n), true;
    return false;
}

FX_UI_API int fx_ui_kit_apply_theme(fx_ui *ui, fx_ui_str text, char *problem, size_t capacity) {
    int bad = 0;
    uint32_t line_number = 0;
    ui->kit->theme_user = 16;
    if (problem && capacity) problem[0] = 0;
    for (size_t at = 0; text.ptr && at < text.len;) {
        const char *end = kit_find(text.ptr + at, text.len - at, '\n');
        size_t len = end ? (size_t)(end - (text.ptr + at)) : text.len - at;
        fx_ui_str line = kit_trim((fx_ui_str){ text.ptr + at, len }), key, value;
        at += len + 1;
        line_number++;
        if (!line.len || *line.ptr == '#' || (line.len > 1 && line.ptr[0] == '/' && line.ptr[1] == '/')) continue;
        if (kit_split(line, '=', &key, &value) && kit_theme_line(ui, key, value)) continue;
        if (!bad++ && problem && capacity) {
            kit_text t = { problem, 0, capacity };
            kit_adds(&t, "line ");
            kit_addi(&t, line_number, 0);
            kit_adds(&t, ": ");
            kit_add(&t, line.ptr, line.len < 200 ? line.len : 200);
            kit_end(&t);
        }
    }
    return bad;
}

FX_UI_API size_t fx_ui_kit_write_theme(const fx_ui *ui, char *out, size_t capacity) {
    const ui_kit *k = ui->kit;
    kit_text t = { out, 0, capacity };
    for (uint8_t i = FX_UI_INK_WINDOW; i < FX_UI_INK_COUNT; i++) {
        char hex[10];
        kit_adds(&t, fx_ui_ink_name(i));
        kit_adds(&t, " = ");
        kit_add(&t, hex, fx_ui_hex_of(hex, k->palette.ink[i]));
        kit_adds(&t, "\n");
    }
    const fx_ui_metrics *m = &k->metrics;
    const char *const names[] = { "font_size", "control_height", "row_height", "corner_radius" };
    const uint16_t values[] = { m->font_size, m->control_height, m->row_height, m->corner_radius };
    for (int i = 0; i < 4; i++) {
        kit_adds(&t, "metrics.");
        kit_adds(&t, names[i]);
        kit_adds(&t, " = ");
        kit_addi(&t, values[i], 0);
        kit_adds(&t, "\n");
    }
    char spacing[48];
    kit_adds(&t, "metrics.spacing = ");
    kit_add(&t, spacing, fx_ui_number_text(spacing, m->spacing, false, 4));
    kit_adds(&t, "\n");
    size_t whole = t.len;
    kit_end(&t);
    return whole;
}
