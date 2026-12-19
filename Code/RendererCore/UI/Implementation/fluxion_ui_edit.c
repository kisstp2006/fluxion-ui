/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A text field's state: its text, caret, selection, undo and redo, and the
 * walking a caret does a character - an emoji's whole cluster - at a time. */

#include "fluxion_ui_internal.h"
#include "fluxion_font.h"

#define UI_MAX_UNDO 200

static size_t ui_next(const char *text, size_t len, size_t at) {
    return at >= len ? len : fx_font_cluster_end((const uint8_t *)text, len, at);
}

static size_t ui_previous(const char *text, size_t len, size_t at) {
    return at == 0 ? 0 : fx_font_cluster_start((const uint8_t *)text, len, at < len ? at : len);
}

static size_t ui_characters(const char *text, size_t len) {
    size_t count = 0;
    for (size_t i = 0; i < len; count++) i = ui_next(text, len, i);
    return count;
}

static size_t ui_offset_of_character(const char *text, size_t len, size_t count) {
    size_t i = 0;
    for (size_t seen = 0; seen < count && i < len; seen++) i = ui_next(text, len, i);
    return i;
}

/* The code point at `offset`, or its byte where it is not one. */
static uint32_t ui_codepoint_at(const char *text, size_t len, size_t offset) {
    const uint8_t *s = (const uint8_t *)text + offset;
    uint8_t lead = s[0];
    size_t n = lead < 0x80 ? 1 : lead >= 0xC0 && lead < 0xE0 ? 2 : lead >= 0xE0 && lead < 0xF0 ? 3 : lead >= 0xF0 && lead < 0xF8 ? 4 : 0;
    if (n <= 1 || offset + n > len) return lead;
    uint32_t cp = lead & (0x7F >> n);
    for (size_t k = 1; k < n; k++) {
        if ((s[k] & 0xC0) != 0x80) return lead;
        cp = cp << 6 | (s[k] & 0x3F);
    }
    static const uint32_t least[5] = { 0, 0, 0x80, 0x800, 0x10000 };
    if (cp < least[n] || (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) return lead;
    return cp;
}

static bool ui_is_space(uint32_t c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0B || c == 0x0C || c == 0x85 || c == 0xA0 || c == 0x1680 ||
           (c >= 0x2000 && c <= 0x200A) || c == 0x2028 || c == 0x2029 || c == 0x202F || c == 0x205F || c == 0x3000;
}

static bool ui_space_at(const char *t, size_t len, size_t at) { return at < len && ui_is_space(ui_codepoint_at(t, len, at)); }

static size_t ui_line_start(const char *t, size_t len, size_t offset) {
    for (size_t i = offset < len ? offset : len; i > 0;) {
        size_t before = ui_previous(t, len, i);
        if (t[before] == '\n') return i;
        i = before;
    }
    return 0;
}

static size_t ui_line_end(const char *t, size_t len, size_t offset) {
    size_t i = offset < len ? offset : len;
    while (i < len && t[i] != '\n') i = ui_next(t, len, i);
    return i;
}

static void ui_line_and_column(const char *t, size_t len, size_t offset, size_t *line, size_t *column) {
    *line = *column = 0;
    for (size_t i = 0, stop = offset < len ? offset : len; i < stop; i = ui_next(t, len, i)) {
        if (t[i] == '\n') ++*line, *column = 0;
        else ++*column;
    }
}

static size_t ui_offset_of_line_column(const char *t, size_t len, size_t line, size_t column) {
    size_t current = 0, i = 0;
    for (; current < line && i < len; i = ui_next(t, len, i))
        if (t[i] == '\n') current++;
    if (current < line) return len;
    for (size_t c = 0; c < column && i < len && t[i] != '\n'; c++) i = ui_next(t, len, i);
    return i;
}

static size_t ui_line_count(const char *t, size_t len) {
    size_t lines = 1;
    for (size_t i = 0; i < len; i++) lines += t[i] == '\n';
    return lines;
}

static size_t ui_word_left(const char *t, size_t len, size_t offset) {
    size_t i = offset < len ? offset : len;
    while (i > 0 && ui_space_at(t, len, ui_previous(t, len, i))) i = ui_previous(t, len, i);
    while (i > 0 && !ui_space_at(t, len, ui_previous(t, len, i))) i = ui_previous(t, len, i);
    return i;
}

static size_t ui_word_right(const char *t, size_t len, size_t offset) {
    size_t i = offset < len ? offset : len;
    while (i < len && ui_space_at(t, len, i)) i = ui_next(t, len, i);
    while (i < len && !ui_space_at(t, len, i)) i = ui_next(t, len, i);
    return i;
}

static size_t ui_word_delete_right(const char *t, size_t len, size_t offset) {
    size_t i = offset < len ? offset : len;
    while (i < len && !ui_space_at(t, len, i)) i = ui_next(t, len, i);
    while (i < len && ui_space_at(t, len, i)) i = ui_next(t, len, i);
    return i;
}

static size_t ui_nearest_boundary(float x, const float *positions, size_t count) {
    size_t best = 0;
    float best_distance = UI_FLOAT_MAX;
    for (size_t i = 0; i < count; i++) {
        float d = ui_abs(x - positions[i]);
        if (d < best_distance) best_distance = d, best = i;
    }
    return best;
}

static bool ui_wrap_field(ui_visual_lines *out, const char *run, size_t len, float width, bool multiline, const ui_style *style,
                   const ui_measurer *m) {
    ui_visual_line *line;
#define UI_LINE(s, e, n) do { if (!(line = ui_more(*out))) return false; *line = (ui_visual_line){ (s), (e), (n) }; } while (0)
    if (!multiline) {
        UI_LINE(0, len, len);
        return true;
    }
    size_t start = 0, end = 0;
    float x = 0;
    ui_words words = { run, len, style, m, 0 };
    for (ui_word w; ui_next_word(&words, &w);) {
        if (w.newline) {
            UI_LINE(start, end, w.start + 1);
            start = end = w.start + 1;
            x = 0;
            continue;
        }
        if (width > 0 && x > 0 && x + w.width > width) {
            UI_LINE(start, end, w.start);
            start = w.start;
            x = 0;
        }
        end = w.start + w.len;
        x += w.width + w.space;
    }
    UI_LINE(start, len, len);
    return true;
#undef UI_LINE
}

static ui_spot ui_locate(const ui_visual_line *lines, size_t count, size_t offset) {
    if (count == 0) return (ui_spot){ 0, 0 };
    for (size_t i = 0; i < count; i++)
        if (offset < lines[i].next || i + 1 == count) {
            size_t at = offset < lines[i].start ? lines[i].start : offset > lines[i].end ? lines[i].end : offset;
            return (ui_spot){ i, at };
        }
    return (ui_spot){ count - 1, lines[count - 1].end };
}

/* ---- The state ------------------------------------------------------------ */

static void ui_undone_clear(ui_edit *e, bool redo) {
    ui_undones *stack = redo ? &e->redo : &e->undo;
    for (uint32_t i = 0; i < stack->len; i++) free(stack->items[i].text);
    stack->len = 0;
}

static void ui_edit_free(ui_edit *e) {
    ui_undone_clear(e, false);
    ui_undone_clear(e, true);
    ui_free(e->undo);
    ui_free(e->redo);
    ui_free(e->text);
    ui_free(e->visible);
    ui_free(e->marks);
    ui_free(e->spans);
    ui_free(e->effects);
}

static bool ui_set_bytes(ui_bytes *b, const char *run, size_t len) {
    b->len = 0;
    if (len && !ui_reserve(*b, len)) return false;
    if (len) memcpy(b->items, run, len);
    b->len = (uint32_t)len;
    return true;
}

/* The markup tidied and parsed again, after any change to the raw text. */
static bool ui_edit_settle(ui_edit *e) {
    if (!e->markup) return true;
    e->visible.len = 0;
    if (!ui_compact_markup(&e->visible, e->text.items, e->text.len)) return false;
    if (e->visible.len != e->text.len && !ui_set_bytes(&e->text, e->visible.items, e->visible.len)) return false;
    e->visible.len = e->marks.len = e->spans.len = e->effects.len = 0;
    return ui_parse_markup(&e->visible, &e->spans, &e->marks, &e->effects, e->text.items, e->text.len, NULL);
}

/* Where in the raw text a character inserted at visible `at` goes. */
static size_t ui_raw_insert_at(const ui_edit *e, size_t at) {
    if (!e->markup) return at;
    if (e->marks.len == 0) return e->text.len;
    if (at == 0) return e->marks.items[0].start;
    return e->marks.items[(at < e->marks.len ? at : e->marks.len) - 1].end;
}

static bool ui_remove_visible(ui_edit *e, size_t from, size_t to) {
    if (from >= to) return true;
    size_t start = from, end = to;
    if (e->markup) {
        if (from >= e->marks.len) return true;
        start = e->marks.items[from].start;
        end = e->marks.items[(to < e->marks.len ? to : e->marks.len) - 1].end;
    }
    if (end <= start) return true;
    memmove(e->text.items + start, e->text.items + end, e->text.len - end);
    e->text.len -= (uint32_t)(end - start);
    e->revision++;
    return ui_edit_settle(e);
}

static bool ui_insert_visible(ui_edit *e, size_t at, const char *run, size_t len) {
    if (len == 0) return true;
    size_t where = ui_raw_insert_at(e, at);
    if (e->markup) {
        e->visible.len = 0;
        if (!ui_escape_markup(&e->visible, run, len)) return false;
        run = e->visible.items, len = e->visible.len;
    }
    if (!ui_reserve(e->text, len)) return false;
    memmove(e->text.items + where + len, e->text.items + where, e->text.len - where);
    memcpy(e->text.items + where, run, len);
    e->text.len += (uint32_t)len;
    e->revision++;
    return ui_edit_settle(e);
}

static bool ui_edit_selection(const ui_edit *e, size_t *start, size_t *end) {
    if (e->anchor == SIZE_MAX) return false;
    *start = e->anchor < e->cursor ? e->anchor : e->cursor;
    *end = e->anchor > e->cursor ? e->anchor : e->cursor;
    return true;
}

static bool ui_edit_delete_selection(ui_edit *e, bool *deleted) {
    size_t start, end;
    *deleted = false;
    if (!ui_edit_selection(e, &start, &end)) return true;
    if (start >= end) {
        e->anchor = SIZE_MAX;
        return true;
    }
    if (!ui_remove_visible(e, start, end)) return false;
    e->cursor = start;
    e->anchor = SIZE_MAX;
    *deleted = true;
    return true;
}

static bool ui_edit_insert(ui_edit *e, const char *run, size_t len, size_t max_length) {
    bool deleted;
    if (!ui_edit_delete_selection(e, &deleted)) return false;
    if (max_length) {
        size_t shown_len;
        const char *shown = ui_edit_shown(e, &shown_len);
        size_t have = ui_characters(shown, shown_len);
        if (have >= max_length) return true;
        size_t i = 0;
        for (size_t count = 0; i < len && count < max_length - have; count++) i = ui_next(run, len, i);
        len = i;
    }
    if (len == 0) return true;
    if (!ui_insert_visible(e, e->cursor, run, len)) return false;
    e->cursor += len;
    e->blink = 0;
    return true;
}

/* Delete what `reach` finds from the caret, backwards or forwards, or the
 * selection when there is one. */
static bool ui_edit_delete(ui_edit *e, bool backwards, bool word) {
    e->blink = 0;
    bool deleted;
    if (!ui_edit_delete_selection(e, &deleted)) return false;
    if (deleted) return true;
    size_t len;
    const char *shown = ui_edit_shown(e, &len);
    if (backwards) {
        if (!word && e->cursor == 0) return true;
        size_t from = word ? ui_word_left(shown, len, e->cursor) : ui_previous(shown, len, e->cursor);
        if (from == e->cursor) return true;
        size_t to = e->cursor;
        if (!ui_remove_visible(e, from, to)) return false;
        e->cursor = from;
        return true;
    }
    if (!word && e->cursor >= len) return true;
    size_t to = word ? ui_word_delete_right(shown, len, e->cursor) : ui_next(shown, len, e->cursor);
    if (to == e->cursor) return true;
    return ui_remove_visible(e, e->cursor, to);
}
bool ui_edit_backspace(ui_edit *e) { return ui_edit_delete(e, true, false); }
bool ui_edit_delete_forward(ui_edit *e) { return ui_edit_delete(e, false, false); }
bool ui_edit_backspace_word(ui_edit *e) { return ui_edit_delete(e, true, true); }
bool ui_edit_delete_word_forward(ui_edit *e) { return ui_edit_delete(e, false, true); }

static void ui_move_to(ui_edit *e, size_t target, bool select) {
    if (select && e->anchor == SIZE_MAX) e->anchor = e->cursor;
    e->cursor = target;
    if (!select || e->anchor == e->cursor) e->anchor = SIZE_MAX;
    e->blink = 0;
}

static void ui_edit_move(ui_edit *e, uint8_t to, bool select) {
    size_t len;
    const char *body = ui_edit_shown(e, &len);
    if (to != FX_UI_TO_UP && to != FX_UI_TO_DOWN) e->preferred_column = SIZE_MAX;
    size_t start, end;
    switch (to) {
    case FX_UI_TO_LEFT:
    case FX_UI_TO_RIGHT:
        if (!select && ui_edit_selection(e, &start, &end)) {
            e->cursor = to == FX_UI_TO_LEFT ? start : end;
            e->anchor = SIZE_MAX;
            e->blink = 0;
            return;
        }
        ui_move_to(e, to == FX_UI_TO_LEFT ? ui_previous(body, len, e->cursor) : ui_next(body, len, e->cursor), select);
        return;
    case FX_UI_TO_WORD_LEFT: ui_move_to(e, ui_word_left(body, len, e->cursor), select); return;
    case FX_UI_TO_WORD_RIGHT: ui_move_to(e, ui_word_right(body, len, e->cursor), select); return;
    case FX_UI_TO_START: ui_move_to(e, e->multiline ? ui_line_start(body, len, e->cursor) : 0, select); return;
    case FX_UI_TO_END: ui_move_to(e, e->multiline ? ui_line_end(body, len, e->cursor) : len, select); return;
    case FX_UI_TO_TEXT_START: ui_move_to(e, 0, select); return;
    case FX_UI_TO_TEXT_END: ui_move_to(e, len, select); return;
    case FX_UI_TO_UP:
    case FX_UI_TO_DOWN: {
        /* Over the raw text, as the Zig library walked it. */
        const char *raw = e->text.items;
        size_t raw_len = e->text.len, line, column;
        ui_line_and_column(raw, raw_len, e->cursor, &line, &column);
        if (e->preferred_column != SIZE_MAX) column = e->preferred_column;
        bool up = to == FX_UI_TO_UP;
        bool leaving = up ? line == 0 : line + 1 >= ui_line_count(raw, raw_len);
        size_t target = leaving ? (up ? 0 : raw_len) : ui_offset_of_line_column(raw, raw_len, up ? line - 1 : line + 1, column);
        e->preferred_column = leaving ? SIZE_MAX : column;
        ui_move_to(e, target, select);
        return;
    }
    default: return;
    }
}

static void ui_edit_select_all(ui_edit *e) {
    size_t len;
    ui_edit_shown(e, &len);
    if (len > 0) e->anchor = 0, e->cursor = len;
    e->blink = 0;
}

static void ui_edit_click_to(ui_edit *e, size_t offset, bool select) {
    size_t len;
    ui_edit_shown(e, &len);
    e->preferred_column = SIZE_MAX;
    ui_move_to(e, offset < len ? offset : len, select);
}

static void ui_edit_select_word_at(ui_edit *e, size_t offset) {
    size_t len;
    const char *t = ui_edit_shown(e, &len);
    size_t point = offset < len ? offset : len;
    if (len > 0 && point < len) {
        bool on_space = ui_space_at(t, len, point);
        size_t start = point, end = point;
        while (start > 0 && ui_space_at(t, len, ui_previous(t, len, start)) == on_space) start = ui_previous(t, len, start);
        while (end < len && ui_space_at(t, len, end) == on_space) end = ui_next(t, len, end);
        if (start < end) e->anchor = start, e->cursor = end;
    }
    e->preferred_column = SIZE_MAX;
    e->blink = 0;
}

static void ui_edit_reveal_x(ui_edit *e, float cursor_x, float width) {
    if (cursor_x - e->scroll.x > width) e->scroll.x = cursor_x - width;
    if (cursor_x - e->scroll.x < 0) e->scroll.x = cursor_x;
    if (e->scroll.x < 0) e->scroll.x = 0;
}

static void ui_edit_reveal_y(ui_edit *e, size_t line, float line_height, float height) {
    float top = (float)line * line_height, bottom = top + line_height;
    if (bottom - e->scroll.y > height) e->scroll.y = bottom - height;
    if (top - e->scroll.y < 0) e->scroll.y = top;
    if (e->scroll.y < 0) e->scroll.y = 0;
}

static bool ui_snapshot(ui_edit *e, ui_undone *out, uint8_t kind) {
    char *copy = malloc(e->text.len ? e->text.len : 1);
    if (!copy) return false;
    if (e->text.len) memcpy(copy, e->text.items, e->text.len);
    *out = (ui_undone){ copy, e->text.len, e->cursor, e->anchor, kind };
    return true;
}

/* A step back is kept before every change; typing, backspacing and deleting
 * run together into one until something else comes between. */
static bool ui_edit_push_undo(ui_edit *e, uint8_t kind) {
    bool groups = kind == UI_INSERT || kind == UI_BACKSPACE || kind == UI_DELETE;
    if (groups && e->undo.len > 0 && e->undo.items[e->undo.len - 1].kind == kind) {
        ui_undone_clear(e, true);
        return true;
    }
    ui_undone shot;
    if (!ui_reserve(e->undo, 1) || !ui_snapshot(e, &shot, kind)) return false;
    e->undo.items[e->undo.len++] = shot;
    if (e->undo.len > UI_MAX_UNDO) {
        free(e->undo.items[0].text);
        memmove(e->undo.items, e->undo.items + 1, --e->undo.len * sizeof(ui_undone));
    }
    ui_undone_clear(e, true);
    return true;
}

static bool ui_edit_step(ui_edit *e, bool undo, bool *stepped) {
    ui_undones *from = undo ? &e->undo : &e->redo, *onto = undo ? &e->redo : &e->undo;
    *stepped = false;
    if (from->len == 0) return true;
    ui_undone shot;
    if (!ui_reserve(*onto, 1) || !ui_snapshot(e, &shot, from->items[from->len - 1].kind)) return false;
    ui_undone entry = from->items[--from->len];
    onto->items[onto->len++] = shot;
    bool ok = ui_set_bytes(&e->text, entry.text, entry.len) && ui_edit_settle(e);
    free(entry.text);
    if (!ok) return false;
    e->revision++;
    size_t len;
    ui_edit_shown(e, &len);
    e->cursor = entry.cursor < len ? entry.cursor : len;
    e->anchor = entry.anchor == SIZE_MAX ? SIZE_MAX : entry.anchor < len ? entry.anchor : len;
    e->blink = 0;
    *stepped = true;
    return true;
}

static bool ui_edit_set_value(ui_edit *e, const char *run, size_t len) {
    if (!ui_set_bytes(&e->text, run, len) || !ui_edit_settle(e)) return false;
    e->revision++;
    size_t shown;
    ui_edit_shown(e, &shown);
    if (e->cursor > shown) e->cursor = shown;
    e->anchor = SIZE_MAX;
    e->preferred_column = SIZE_MAX;
    e->blink = 0;
    return true;
}
