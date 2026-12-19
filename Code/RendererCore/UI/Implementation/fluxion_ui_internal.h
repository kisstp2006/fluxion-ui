/* SPDX-License-Identifier: MIT OR Apache-2.0 */
#ifndef FLUXION_UI_INTERNAL_H
#define FLUXION_UI_INTERNAL_H

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "fluxion_ui.h"

/* min and max as the comparison they are: no NaN comes this far, and the
 * library's answers are the same bits either way. */
static inline float ui_min(float a, float b) { return a < b ? a : b; }
static inline float ui_max(float a, float b) { return a > b ? a : b; }
/* std.math.clamp's order, which gives the floor when the bounds cross. */
static inline float ui_clamp(float v, float lo, float hi) { return ui_max(lo, ui_min(v, hi)); }
static inline float ui_abs(float v) { return __builtin_fabsf(v); }
#define UI_FLOAT_MAX 3.40282347e+38f
#define UI_INF __builtin_inff()
#define UI_NONE UINT32_MAX
#define UI_EPSILON 0.001f

/* ---- Growable arrays ------------------------------------------------------ */

#define UI_VEC(T) struct { T *items; uint32_t len, cap; }

/* Room for `need` items of `size` bytes. */
static inline bool ui_grow(void **items, uint32_t *cap, size_t need, size_t size) {
    if (need <= *cap) return true;
    size_t next = *cap ? (size_t)*cap * 2 : 16;
    while (next < need) next *= 2;
    if (next > UINT32_MAX) return false;
    void *moved = realloc(*items, next * size);
    if (!moved) return false;
    *items = moved;
    *cap = (uint32_t)next;
    return true;
}
#define ui_reserve(v, n) ui_grow((void **)&(v).items, &(v).cap, (size_t)(v).len + (n), sizeof *(v).items)
/* A pointer to one more item, or null when there is no memory for it. */
#define ui_more(v) (((v).len < (v).cap || ui_reserve(v, 1)) ? &(v).items[(v).len++] : NULL)
#define ui_free(v) (free((v).items), (v).items = NULL, (v).len = (v).cap = 0)

/* ---- A map from an id to a slot ------------------------------------------- */

/* Open addressing on the id, which is a hash already; the value is a slot in
 * whatever array the map belongs to. */
typedef struct ui_map {
    uint32_t *keys;
    uint32_t *slots;
    uint32_t cap, len;
} ui_map;

static uint32_t ui_map_find(const ui_map *map, uint32_t key) {
    if (!map->cap) return UI_NONE;
    uint32_t mask = map->cap - 1;
    for (uint32_t at = (key * 0x9E3779B1u) >> 7 & mask;; at = (at + 1) & mask) {
        uint32_t slot = map->slots[at];
        if (slot == UI_NONE) return UI_NONE;
        if (map->keys[at] == key) return slot;
    }
}

static inline bool ui_map_put(ui_map *map, uint32_t key, uint32_t slot);

static inline bool ui_map_resize(ui_map *map, uint32_t cap) {
    ui_map grown = { malloc(cap * sizeof(uint32_t)), malloc(cap * sizeof(uint32_t)), cap, 0 };
    if (!grown.keys || !grown.slots) return free(grown.keys), free(grown.slots), false;
    memset(grown.slots, 0xFF, cap * sizeof(uint32_t));
    for (uint32_t i = 0; i < map->cap; i++)
        if (map->slots[i] != UI_NONE) ui_map_put(&grown, map->keys[i], map->slots[i]);
    free(map->keys);
    free(map->slots);
    *map = grown;
    return true;
}

static inline bool ui_map_put(ui_map *map, uint32_t key, uint32_t slot) {
    if ((map->len + 1) * 4 > map->cap * 3 && !ui_map_resize(map, map->cap ? map->cap * 2 : 64)) return false;
    uint32_t mask = map->cap - 1;
    for (uint32_t at = (key * 0x9E3779B1u) >> 7 & mask;; at = (at + 1) & mask) {
        if (map->slots[at] == UI_NONE) {
            map->keys[at] = key;
            map->slots[at] = slot;
            map->len++;
            return true;
        }
        if (map->keys[at] == key) {
            map->slots[at] = slot;
            return true;
        }
    }
}

static inline void ui_map_clear(ui_map *map) {
    if (map->cap) memset(map->slots, 0xFF, map->cap * sizeof(uint32_t));
    map->len = 0;
}

static inline void ui_map_free(ui_map *map) {
    free(map->keys);
    free(map->slots);
    *map = (ui_map){ 0 };
}

/* ---- Geometry ------------------------------------------------------------- */

static inline fx_ui_box ui_box(float x, float y, float w, float h) { return (fx_ui_box){ x, y, w, h }; }
static inline float ui_right(fx_ui_box b) { return b.x + b.width; }
static inline float ui_bottom(fx_ui_box b) { return b.y + b.height; }
static inline bool ui_box_empty(fx_ui_box b) { return b.width <= 0 || b.height <= 0; }
static inline bool ui_contains(fx_ui_box b, fx_math_vec2 p) { return p.x >= b.x && p.y >= b.y && p.x < b.x + b.width && p.y < b.y + b.height; }
static inline fx_ui_box ui_intersect(fx_ui_box a, fx_ui_box c) {
    float x = ui_max(a.x, c.x), y = ui_max(a.y, c.y);
    return ui_box(x, y, ui_max(0, ui_min(ui_right(a), ui_right(c)) - x), ui_max(0, ui_min(ui_bottom(a), ui_bottom(c)) - y));
}
/* Summed as floats: the Zig library summed sixteen-bit sides and overflowed
 * past 65535 between them. */
static inline float ui_pad_x(fx_ui_padding p) { return (float)p.left + (float)p.right; }
static inline float ui_pad_y(fx_ui_padding p) { return (float)p.top + (float)p.bottom; }
static inline float ui_pad_on(fx_ui_padding p, bool x) { return x ? ui_pad_x(p) : ui_pad_y(p); }
static inline float ui_lead_x(float extra, uint8_t align) { return align == FX_UI_LEFT ? 0 : align == FX_UI_CENTER_X ? extra / 2 : extra; }
#define ui_lead_y ui_lead_x

static inline bool ui_is_identity(const fx_ui_transform *t) {
    return t->x_axis.x == 1 && t->x_axis.y == 0 && t->y_axis.x == 0 && t->y_axis.y == 1 && t->origin.x == 0 && t->origin.y == 0;
}
static inline fx_math_vec2 ui_apply(const fx_ui_transform *t, fx_math_vec2 p) {
    return (fx_math_vec2){ t->x_axis.x * p.x + t->y_axis.x * p.y + t->origin.x, t->x_axis.y * p.x + t->y_axis.y * p.y + t->origin.y };
}
static fx_math_vec2 ui_unapply(const fx_ui_transform *t, fx_math_vec2 p);
static fx_ui_transform ui_then(fx_ui_transform inner, fx_ui_transform outer);
static fx_ui_transform ui_about(fx_math_vec2 pivot, float radians, bool flip_x, bool flip_y);
static fx_ui_corners ui_clamp_corners(fx_ui_corners r, float w, float h);

static inline uint16_t ui_scale_whole(uint16_t v, float by) {
    float s = __builtin_roundf((float)v * by);
    return s <= 0 ? 0 : s >= 65535 ? 65535 : (uint16_t)s;
}
static inline float ui_scale_length(float v, float by) { return __builtin_isfinite(v) ? v * by : v; }
static inline fx_ui_padding ui_scale_padding(fx_ui_padding p, float by) {
    return (fx_ui_padding){ ui_scale_whole(p.left, by), ui_scale_whole(p.right, by), ui_scale_whole(p.top, by), ui_scale_whole(p.bottom, by) };
}

static inline fx_ui_color ui_times(fx_ui_color a, fx_ui_color b) { return (fx_ui_color){ a.r * b.r, a.g * b.g, a.b * b.b, a.a * b.a }; }
static inline bool ui_invisible(fx_ui_color c) { return c.a <= 0; }
/* The first `byte` in `len` bytes, or null: a browser build has no memchr. */
static inline const char *ui_find_byte(const char *s, char byte, size_t len) {
    for (size_t i = 0; i < len; i++)
        if (s[i] == byte) return s + i;
    return NULL;
}
static inline bool ui_zero_color(fx_ui_color c) { return c.r == 0 && c.g == 0 && c.b == 0 && c.a == 0; }
#define UI_WHITE ((fx_ui_color){ 1, 1, 1, 1 })
#define UI_CLEAR ((fx_ui_color){ 0, 0, 0, 0 })

static uint64_t ui_wyhash(uint64_t seed, const void *bytes, size_t len);

/* ---- Text ----------------------------------------------------------------- */

typedef struct ui_measurer {
    fx_ui_measure_fn measure;
    fx_ui_line_height_fn line_height;
    void *context;
    /* The built-in monospace one, measured without a call. */
    bool mono;
    float advance, spacing;
} ui_measurer;

/* The style as the core keeps it: defaults filled in. */
typedef fx_ui_text_style ui_style;
static inline ui_style ui_style_of(const fx_ui_text_style *in) {
    ui_style s = in ? *in : (ui_style){ 0 };
    if (ui_zero_color(s.color)) s.color = UI_WHITE;
    if (!s.font_size) s.font_size = 16;
    return s;
}

static inline size_t ui_utf8_length(uint8_t lead) {
    return lead < 0x80 ? 1 : (lead & 0xE0) == 0xC0 ? 2 : (lead & 0xF0) == 0xE0 ? 3 : (lead & 0xF8) == 0xF0 ? 4 : 1;
}
/* A size held inside its min and max: Sizing.clamp's order. */
static inline float ui_sclamp(const fx_ui_sizing *s, float v) { return ui_min(ui_max(v, s->min), s->max); }

static inline fx_ui_size ui_measure(const ui_measurer *m, const char *text, size_t len, const ui_style *style) {
    if (m->mono) {
        size_t characters = 0;
        for (size_t i = 0; i < len; characters++) {
            size_t n = ui_utf8_length((uint8_t)text[i]);
            i += n < len - i ? n : len - i;
        }
        float size = (float)style->font_size;
        return (fx_ui_size){ (float)characters * (m->advance * size + (float)style->letter_spacing), m->spacing * size };
    }
    return m->measure(m->context, text, len, style);
}
static inline float ui_line_height(const ui_measurer *m, const ui_style *style) {
    if (style->line_height > 0) return (float)style->line_height;
    return m->mono ? m->spacing * (float)style->font_size : m->line_height(m->context, style);
}

typedef struct ui_word {
    uint32_t start, len;
    float width, space;
    bool newline;
} ui_word;

typedef struct ui_words {
    const char *run;
    size_t len;
    const ui_style *style;
    const ui_measurer *measurer;
    uint32_t at;
} ui_words;

static bool ui_next_word(ui_words *words, ui_word *out);
static float ui_narrowest(const char *run, size_t len, const ui_style *style, const ui_measurer *m);
static float ui_unwrapped_width(const char *run, size_t len, const ui_style *style, const ui_measurer *m);
static size_t ui_shown_len(const char *run, size_t len, const ui_style *style);
static uint32_t ui_fitting(const char *piece, size_t len, float room, const ui_style *style, const ui_measurer *m, bool one_at_least);
static uint32_t ui_hard_lines(const char *run, size_t len);
#define UI_ELLIPSIS "\xE2\x80\xA6"

/* ---- Markup --------------------------------------------------------------- */

typedef struct ui_span {
    uint32_t start, end;
    bool has_color, hidden, has_shadow, bold, has_size;
    fx_ui_color color;
    float opacity;
    fx_ui_color shadow_color;
    fx_math_vec2 shadow_offset;
    float size;
    uint32_t effects_start, effects_len;
} ui_span;

static inline fx_ui_color ui_span_color(const ui_span *s, fx_ui_color base) {
    fx_ui_color out = s->has_color ? s->color : base;
    out.a = ui_clamp(out.a * s->opacity, 0, 1);
    return out;
}

typedef struct ui_inline { uint32_t at, name_start, name_end; bool has_size; float size; } ui_inline;
typedef struct ui_mark { uint32_t start, end; } ui_mark;

typedef UI_VEC(char) ui_bytes;
typedef UI_VEC(ui_span) ui_spans;
typedef UI_VEC(ui_mark) ui_marks;
typedef UI_VEC(fx_ui_effect) ui_effects;
typedef UI_VEC(ui_inline) ui_inlines;

/* The markup's text into `text`, its spans into `spans`; where each byte of
 * text came from into `marks`, its effects into `effects` and its pictures
 * into `inlines`, each when given. False when out of memory. */
static bool ui_parse_markup(ui_bytes *text, ui_spans *spans, ui_marks *marks, ui_effects *effects, const char *raw, size_t len,
                     ui_inlines *inlines);
/* `raw` without the tags that hold nothing, appended to `out`. */
static bool ui_compact_markup(ui_bytes *out, const char *raw, size_t len);
/* `raw` with its markup characters escaped, appended to `out`. */
static bool ui_escape_markup(ui_bytes *out, const char *raw, size_t len);
static float ui_parse_number(const char *text, size_t len);
static bool ui_read_number(const char *text, size_t len, float *out);
static bool ui_parse_hex_digits(const char *text, size_t len, uint32_t *out);

/* ---- Text fields ---------------------------------------------------------- */

/* Bit for bit what the Zig library ran, on every C library and freestanding. */
static float ui_sin(float x);
static float ui_cos(float x);
static float ui_atan2(float y, float x);
static float ui_exp(float x);
static float ui_log(float x);
static float ui_pow(float x, float y);

static size_t ui_next(const char *text, size_t len, size_t at);
static size_t ui_previous(const char *text, size_t len, size_t at);
static size_t ui_characters(const char *text, size_t len);
static size_t ui_offset_of_character(const char *text, size_t len, size_t count);

typedef struct ui_undone {
    char *text;
    size_t len, cursor, anchor;
    uint8_t kind;
} ui_undone;

typedef UI_VEC(ui_undone) ui_undones;

enum { UI_INSERT, UI_PASTE, UI_BACKSPACE, UI_DELETE, UI_DELETE_WORD, UI_CUT, UI_OTHER };

typedef struct ui_edit {
    uint32_t id;
    ui_bytes text;
    size_t cursor;
    /* The selection's other end, or SIZE_MAX. */
    size_t anchor;
    fx_math_vec2 scroll;
    double blink;
    /* SIZE_MAX for none. */
    size_t preferred_column;
    double last_click;
    size_t last_click_at;
    ui_undones undo, redo;
    bool markup;
    ui_bytes visible;
    ui_marks marks;
    ui_spans spans;
    ui_effects effects;
    bool multiline, password;
    size_t max_length;
    uint32_t revision;
    bool changed, submitted, changed_this_frame, submitted_this_frame, live, active;
    float idle;
} ui_edit;

static inline const char *ui_edit_shown(const ui_edit *e, size_t *len) {
    const ui_bytes *b = e->markup ? &e->visible : &e->text;
    *len = b->len;
    return b->items;
}

static void ui_edit_free(ui_edit *e);
static bool ui_edit_settle(ui_edit *e);
static bool ui_edit_push_undo(ui_edit *e, uint8_t kind);
static bool ui_edit_insert(ui_edit *e, const char *run, size_t len, size_t max_length);
static bool ui_edit_backspace(ui_edit *e);
static bool ui_edit_delete_forward(ui_edit *e);
static bool ui_edit_backspace_word(ui_edit *e);
static bool ui_edit_delete_word_forward(ui_edit *e);
static bool ui_edit_delete_selection(ui_edit *e, bool *deleted);
static void ui_edit_move(ui_edit *e, uint8_t to, bool select);
static void ui_edit_select_all(ui_edit *e);
static void ui_edit_click_to(ui_edit *e, size_t offset, bool select);
static void ui_edit_select_word_at(ui_edit *e, size_t offset);
static bool ui_edit_step(ui_edit *e, bool undo, bool *stepped);
static bool ui_edit_set_value(ui_edit *e, const char *run, size_t len);
static bool ui_edit_selection(const ui_edit *e, size_t *start, size_t *end);
static inline bool ui_edit_cursor_visible(const ui_edit *e) { return __builtin_fmod(e->blink, 1.06) < 0.53; }
static void ui_edit_reveal_x(ui_edit *e, float cursor_x, float width);
static void ui_edit_reveal_y(ui_edit *e, size_t line, float line_height, float height);

typedef struct ui_visual_line { size_t start, end, next; } ui_visual_line;
typedef UI_VEC(ui_visual_line) ui_visual_lines;
static bool ui_wrap_field(ui_visual_lines *out, const char *run, size_t len, float width, bool multiline, const ui_style *style,
                   const ui_measurer *m);
typedef struct ui_spot { size_t line, at; } ui_spot;
static ui_spot ui_locate(const ui_visual_line *lines, size_t count, size_t offset);
static size_t ui_nearest_boundary(float x, const float *positions, size_t count);
#define UI_BULLET "\xE2\x80\xA2"

/* ---- The interface's state ------------------------------------------------ */

/* What the layout passes read and write of an element, kept apart from how it
 * looks so that a pass over ten thousand of them stays in the cache. */
typedef struct ui_node {
    fx_ui_size dim, min;
    fx_ui_box box;
    uint32_t children_start, children_length, parent;
    /* Its text run, or UI_NONE. */
    uint32_t run;
    uint32_t id;
    /* Defaults filled in: a max, a weight. */
    fx_ui_sizing width, height;
    fx_ui_padding padding;
    uint16_t gap, wrap_gap;
    uint8_t align_x, align_y, direction;
    bool wrap;
    bool clip_x, clip_y, scroll_x, scroll_y;
    /* Where it is scrolled to. */
    fx_math_vec2 offset;
} ui_node;

static inline bool ui_clips(const ui_node *n) { return n->clip_x || n->clip_y; }
static inline bool ui_scrolls(const ui_node *n) { return n->scroll_x || n->scroll_y; }
static inline const fx_ui_sizing *ui_sizing_on(const ui_node *n, bool x) { return x ? &n->width : &n->height; }
static inline float ui_dim_on(const ui_node *n, bool x) { return x ? n->dim.width : n->dim.height; }
static inline float ui_min_on(const ui_node *n, bool x) { return x ? n->min.width : n->min.height; }
static inline void ui_set_dim(ui_node *n, bool x, float v) { *(x ? &n->dim.width : &n->dim.height) = v; }

typedef struct ui_focusing {
    bool numbered;
    int16_t tab_index;
    /* Names hashed, nought for none: up, down, left, right, next, previous. */
    uint32_t toward[6];
    bool tab_stop;
    uint8_t keys;
} ui_focusing;

typedef struct ui_floating {
    uint8_t attach, clip;
    bool has_to, has_fractions, keep_on_screen;
    uint32_t to;
    fx_ui_anchor anchor;
    fx_ui_fractions fractions;
    fx_math_vec2 offset;
    int16_t z_index;
} ui_floating;

typedef struct ui_bar_config {
    float width, corner_radius, min_thumb_size;
    fx_ui_color thumb_color, track_color;
    bool has_track, hides;
    float hide_after;
} ui_bar_config;

typedef struct ui_field_config {
    size_t max_length;
    bool password, multiline, drag_select, markup, has_scrollbar;
    uint16_t font_size, line_height;
    fx_ui_color text_color, placeholder_color, cursor_color, selection_color;
    ui_bar_config scrollbar;
} ui_field_config;

/* How an element looks and answers the pointer: read by the emit pass and
 * the hits. */
typedef struct ui_look {
    fx_ui_color background;
    fx_ui_corners corner_radius;
    fx_ui_border border;
    fx_ui_shadow shadow;
    fx_ui_gradient gradient;
    bool has_gradient, has_image, has_nine, has_rotate, has_rotate_shape, has_scale, has_focus, has_bar;
    bool capture, passthrough, preserve_focus, no_drag_scroll, has_float_visible;
    uint8_t cursor;
    int16_t z_index;
    float contain, cover;
    uint32_t custom;
    /* Indexes, or UI_NONE: its field's config, its floating config. */
    uint32_t field, floating;
    uint32_t shown_start, shown_len;
    fx_ui_image image;
    fx_ui_nine_slice nine;
    fx_ui_rotation rotate, rotate_shape;
    fx_ui_scale scale;
    float opacity;
    fx_ui_color tint, ink;
    fx_ui_transform motion;
    fx_ui_box float_visible;
    uint32_t paint;
    ui_focusing focus;
    ui_bar_config bar;
} ui_look;

typedef struct ui_counts { uint32_t element, run; } ui_counts;
typedef struct ui_open { uint32_t element, pending_at; ui_counts unnamed; } ui_open;

typedef struct ui_reach { float left, top, right, bottom; } ui_reach;

typedef struct ui_hit {
    uint32_t id, paint, parent;
    fx_ui_box box, visible;
    fx_ui_transform motion;
    bool floating, capture, passthrough, preserve_focus, field, drag_select, solid, has_focus, identity;
    uint8_t cursor;
    ui_focusing focus;
    ui_reach reach;
} ui_hit;

typedef struct ui_scroll_state {
    uint32_t id;
    fx_math_vec2 position;
    fx_ui_size content, viewport;
    bool scroll_x, scroll_y, no_drag_scroll, live, active;
    fx_math_vec2 momentum;
    float idle;
} ui_scroll_state;

typedef struct ui_bar { uint32_t element; bool field, vertical; fx_ui_box thumb; float max_scroll, thumb_travel; } ui_bar;
typedef struct ui_listener { uint32_t id; fx_ui_callback on[5]; } ui_listener;
typedef struct ui_float { uint32_t element, declared_in, target; bool has_target; int16_t order; } ui_float;
typedef struct ui_run {
    uint32_t start, len, element, lines_start, lines_len, spans_start, spans_len, along;
    ui_style style;
} ui_run;
typedef struct ui_line { uint32_t start, len; float width; bool has_ellipsis; float ellipsis_at; } ui_line;
typedef struct ui_wrap_line { uint32_t count; float main, cross; } ui_wrap_line;
typedef struct ui_frame {
    uint32_t element, placed, line_placed;
    fx_math_vec2 position, next_child;
    fx_ui_transform motion;
    fx_ui_color ink;
    ui_wrap_line line;
    float line_cross_at;
} ui_frame;

typedef struct ui_pending_click { uint32_t element; fx_math_vec2 at; bool select, word; } ui_pending_click;
typedef struct ui_content_drag { uint32_t element; fx_math_vec2 origin, scrolled, previous; bool scrolling; } ui_content_drag;
typedef struct ui_thumb_drag { uint32_t element; bool field, vertical; float origin, scrolled; } ui_thumb_drag;

struct fx_ui {
    UI_VEC(ui_node) nodes;
    UI_VEC(ui_look) looks;
    UI_VEC(uint32_t) children, pending, queue, resizable, over, within, held, paint_order;
    UI_VEC(ui_open) open;
    ui_counts top_unnamed;
    UI_VEC(fx_ui_command) output;
    UI_VEC(ui_hit) hits;
    /* The hits' visible boxes, apart, for the pointer's search. */
    UI_VEC(fx_ui_box) hit_visible;
    ui_map hit_index, listener_index, pointer_listeners, element_index;
    fx_ui_pointer pointer;
    uint32_t focus, activated, focus_reported, painted;
    uint8_t activation;
    uint8_t held_way, stepped_way;
    double hold_next_at;
    float repeat_delay, repeat_interval;
    UI_VEC(ui_float) floats;
    UI_VEC(ui_floating) floatings;
    UI_VEC(ui_field_config) fields;
    UI_VEC(ui_listener) listeners;
    fx_ui_transform stamp;
    fx_ui_color ink;
    UI_VEC(ui_edit *) edits;
    ui_map edit_index;
    bool has_pending_click, has_selecting, has_drag, has_content_drag, has_caret, shift, touch;
    ui_pending_click pending_click;
    uint32_t selecting;
    double now;
    ui_bytes clipboard;
    ui_visual_lines field_lines;
    UI_VEC(float) field_boundaries;
    uint32_t caret_id;
    fx_ui_box caret_box;
    UI_VEC(ui_bar) bars;
    ui_thumb_drag drag;
    ui_content_drag content_drag;
    float dt;
    uint8_t requested_cursor;
    UI_VEC(ui_scroll_state) scrolls;
    ui_map scroll_index;
    UI_VEC(ui_run) runs;
    UI_VEC(ui_line) lines;
    ui_spans spans;
    ui_effects effects;
    ui_bytes strings;
    bool has_measurer;
    ui_measurer measurer;
    UI_VEC(ui_frame) walk;
    fx_ui_size surface;
    float scale;
    fx_ui_padding safe_area;
    int deferred;
    /* Scratch for rich text. */
    ui_bytes rich_text;
    ui_spans rich_spans;
    ui_inlines rich_inlines;
    /* The kit's theme and what its controls keep, and the keys they read. */
    struct ui_kit *kit;
    bool control, escape;
};

static inline void ui_remember(fx_ui *ui, int status) {
    if (ui->deferred == FX_UI_OK) ui->deferred = status;
}
static inline uint32_t ui_hit_of(const fx_ui *ui, uint32_t id) { return ui_map_find(&ui->hit_index, id); }
static inline ui_scroll_state *ui_scroll_find(const fx_ui *ui, uint32_t id) {
    uint32_t at = ui_map_find(&ui->scroll_index, id);
    return at == UI_NONE ? NULL : &ui->scrolls.items[at];
}
static inline ui_edit *ui_edit_find(const fx_ui *ui, uint32_t id) {
    uint32_t at = ui_map_find(&ui->edit_index, id);
    return at == UI_NONE ? NULL : ui->edits.items[at];
}
static inline fx_math_vec2 ui_scroll_clamped(const ui_scroll_state *s) {
    float mx = ui_max(0, s->content.width - s->viewport.width), my = ui_max(0, s->content.height - s->viewport.height);
    return (fx_math_vec2){ s->scroll_x ? ui_clamp(s->position.x, 0, mx) : 0, s->scroll_y ? ui_clamp(s->position.y, 0, my) : 0 };
}
static inline bool ui_overflows_x(const ui_scroll_state *s) { return s->scroll_x && s->content.width > s->viewport.width; }
static inline bool ui_overflows_y(const ui_scroll_state *s) { return s->scroll_y && s->content.height > s->viewport.height; }
static inline ui_style ui_field_style(const ui_field_config *f) {
    return (ui_style){ .color = f->text_color, .font_size = f->font_size, .line_height = f->line_height,
                       .wrap = f->multiline ? FX_UI_WRAP_WORDS : FX_UI_WRAP_NONE };
}
static inline fx_ui_box ui_safe_box(const fx_ui *ui) {
    fx_ui_padding s = ui->safe_area;
    return ui_box((float)s.left, (float)s.top, ui_max(0, ui->surface.width - ui_pad_x(s)), ui_max(0, ui->surface.height - ui_pad_y(s)));
}
static fx_ui_box ui_drawn_box(const fx_ui_transform *motion, fx_ui_box box);
static void ui_take_focus(fx_ui *ui);
static bool ui_holds_every_key(const fx_ui *ui);
static uint32_t ui_focused_hit(const fx_ui *ui);
static void ui_open_checked(fx_ui *ui, const fx_ui_declaration *raw);
static void ui_close_checked(fx_ui *ui);
static struct ui_kit *kit_create(void);
static void kit_free(struct ui_kit *kit);
static void kit_frame(fx_ui *ui);

#endif
