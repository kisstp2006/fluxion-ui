/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The pointer, scrolling, the focus and its navigation, typing into fields,
 * and what last frame's elements can be asked. */

#include "fluxion_ui_internal.h"

#define UI_SCROLL_DECELERATION 5.0f
#define UI_SCROLL_STOPS_BELOW 5.0f
#define UI_SCROLL_SMOOTHING 0.4f
#define UI_SCROLL_BECOMES_DRAG 6.0f

static inline uint32_t ui_id(fx_ui_str name) { return fx_ui_identify(name); }
static inline uint8_t ui_advance(uint8_t state, bool down) {
    bool was_down = state == FX_UI_PRESSED || state == FX_UI_PRESSED_THIS_FRAME;
    return down ? (was_down ? FX_UI_PRESSED : FX_UI_PRESSED_THIS_FRAME) : (was_down ? FX_UI_RELEASED_THIS_FRAME : FX_UI_IDLE);
}
static inline bool ui_is_down(uint8_t state) { return state == FX_UI_PRESSED || state == FX_UI_PRESSED_THIS_FRAME; }
static inline bool ui_found(const UI_VEC(uint32_t) *v, uint32_t id) {
    for (uint32_t k = 0; k < v->len; k++)
        if (v->items[k] == id) return true;
    return false;
}
#define UI_FOUND(v, id) ui_found((const void *)&(v), (id))
static inline const ui_hit *ui_hit_ptr(const fx_ui *ui, uint32_t id) {
    uint32_t at = ui_hit_of(ui, id);
    return at == UI_NONE ? NULL : &ui->hits.items[at];
}

/* ---- Time and scrolling --------------------------------------------------- */

static void ui_coast(fx_ui *ui, float dt) {
    if (dt <= 0) return;
    float decay = ui_exp(-UI_SCROLL_DECELERATION * dt);
    for (uint32_t k = 0; k < ui->scrolls.len; k++) {
        ui_scroll_state *s = &ui->scrolls.items[k];
        if (ui->has_content_drag && ui->content_drag.element == s->id) continue;
        if (ui_abs(s->momentum.x) <= UI_SCROLL_STOPS_BELOW && ui_abs(s->momentum.y) <= UI_SCROLL_STOPS_BELOW) continue;
        s->position.x += s->momentum.x * dt;
        s->position.y += s->momentum.y * dt;
        s->momentum.x *= decay;
        s->momentum.y *= decay;
        if (ui_abs(s->momentum.x) < UI_SCROLL_STOPS_BELOW) s->momentum.x = 0;
        if (ui_abs(s->momentum.y) < UI_SCROLL_STOPS_BELOW) s->momentum.y = 0;
        float mx = ui_max(0, s->content.width - s->viewport.width), my = ui_max(0, s->content.height - s->viewport.height);
        if (s->position.x <= 0 || s->position.x >= mx) s->momentum.x = 0;
        if (s->position.y <= 0 || s->position.y >= my) s->momentum.y = 0;
        s->position = ui_scroll_clamped(s);
        s->active = true;
    }
}

FX_UI_API void fx_ui_tick(fx_ui *ui, float dt) {
    ui->now += dt;
    ui->dt = dt;
    for (uint32_t k = 0; k < ui->edits.len; k++) ui->edits.items[k]->blink += dt, ui->edits.items[k]->idle += dt;
    for (uint32_t k = 0; k < ui->scrolls.len; k++) ui->scrolls.items[k].idle += dt;
    ui_coast(ui, dt);
}

FX_UI_API void fx_ui_set_touch(fx_ui *ui, bool touch) { ui->touch = touch; }
FX_UI_API void fx_ui_set_shift(fx_ui *ui, bool held) { ui->shift = held; }
FX_UI_API fx_ui_pointer fx_ui_pointer_state(const fx_ui *ui) { return ui->pointer; }

static void ui_nudge(ui_scroll_state *s, float dx, float dy) {
    s->position.x += dx;
    s->position.y += dy;
    s->position = ui_scroll_clamped(s);
    s->momentum = (fx_math_vec2){ 0, 0 };
    s->active = true;
}

static ui_scroll_state *ui_innermost_scrolling(fx_ui *ui, bool x) {
    for (uint32_t i = ui->over.len; i-- > 0;) {
        ui_scroll_state *s = ui_scroll_find(ui, ui->over.items[i]);
        if (s && (x ? ui_overflows_x(s) : ui_overflows_y(s))) return s;
    }
    return NULL;
}

FX_UI_API bool fx_ui_scroll_hovered(fx_ui *ui, float dx, float dy) {
    bool moved = false;
    ui_scroll_state *s;
    if (dx != 0 && (s = ui_innermost_scrolling(ui, true))) ui_nudge(s, dx, 0), moved = true;
    if (dy != 0 && (s = ui_innermost_scrolling(ui, false))) ui_nudge(s, 0, dy), moved = true;
    return moved;
}

FX_UI_API void fx_ui_scroll_by(fx_ui *ui, fx_ui_str name, float dx, float dy) {
    ui_scroll_state *s = ui_scroll_find(ui, ui_id(name));
    if (s) ui_nudge(s, dx, dy);
}

FX_UI_API void fx_ui_scroll_to(fx_ui *ui, fx_ui_str name, float x, float y) {
    ui_scroll_state *s = ui_scroll_find(ui, ui_id(name));
    if (!s) return;
    s->position = (fx_math_vec2){ x, y };
    s->position = ui_scroll_clamped(s);
    s->momentum = (fx_math_vec2){ 0, 0 };
    s->active = true;
}

FX_UI_API bool fx_ui_scroll_of(const fx_ui *ui, fx_ui_str name, fx_ui_scroll *out) {
    const ui_scroll_state *s = ui_scroll_find(ui, ui_id(name));
    if (!s) return false;
    *out = (fx_ui_scroll){ s->position, s->content, s->viewport, s->scroll_x, s->scroll_y };
    return true;
}

FX_UI_API bool fx_ui_dragging_content(const fx_ui *ui) { return ui->has_content_drag; }
FX_UI_API bool fx_ui_dragging_scrollbar(const fx_ui *ui) { return ui->has_drag; }

/* ---- The pointer ---------------------------------------------------------- */

/* The elements under a point, outermost first, into over and within. The
 * Zig library tested each element whole; here the visible boxes are swept
 * alone first, apart from the rest of the hit. */
static void ui_chain_under(fx_ui *ui, fx_math_vec2 point) {
    uint32_t count = ui->hits.len, found = UI_NONE, latest = 0;
    const fx_ui_box *visible = ui->hit_visible.items;
    for (uint32_t i = 0; i < count; i++) {
        fx_ui_box v = visible[i];
        if (!(point.x >= v.x && point.y >= v.y && point.x <= v.x + v.width && point.y <= v.y + v.height)) continue;
        const ui_hit *h = &ui->hits.items[i];
        if (!ui_contains(v, point)) continue;
        if (!(h->identity ? ui_contains(h->box, point) : ui_contains(h->box, ui_unapply(&h->motion, point)))) continue;
        if (found == UI_NONE || h->paint > latest) found = i, latest = h->paint;
    }
    if (found == UI_NONE) return;
    for (uint32_t inside = found;;) {
        uint32_t *slot = ui_more(ui->within);
        if (!slot) return ui_remember(ui, FX_UI_OUT_OF_MEMORY);
        *slot = ui->hits.items[inside].id;
        uint32_t parent = ui->hits.items[inside].parent;
        if (parent == inside) break;
        inside = parent;
    }
    uint32_t chain[FX_UI_MAX_DEPTH], depth = 0;
    for (uint32_t at = found; depth < FX_UI_MAX_DEPTH;) {
        chain[depth++] = at;
        const ui_hit *h = &ui->hits.items[at];
        if (h->capture || h->floating || h->parent == at) break;
        at = h->parent;
    }
    if (!ui_reserve(ui->over, depth)) return ui_remember(ui, FX_UI_OUT_OF_MEMORY);
    while (depth-- > 0)
        if (!ui->hits.items[chain[depth]].passthrough) ui->over.items[ui->over.len++] = ui->hits.items[chain[depth]].id;
}

static void ui_take_focus(fx_ui *ui) {
    if (ui->over.len == 0) {
        ui->focus = 0;
        return;
    }
    for (uint32_t i = ui->over.len; i-- > 0;) {
        const ui_hit *h = ui_hit_ptr(ui, ui->over.items[i]);
        if (!h || !h->has_focus) continue;
        for (uint32_t k = i; k < ui->over.len; k++) {
            const ui_hit *on_the_way = ui_hit_ptr(ui, ui->over.items[k]);
            if (on_the_way && on_the_way->preserve_focus) return;
        }
        ui->focus = h->id;
        return;
    }
    uint32_t innermost = ui->over.items[ui->over.len - 1];
    const ui_hit *h = ui_hit_ptr(ui, innermost);
    if (h && h->preserve_focus) return;
    ui->focus = innermost;
}

static void ui_press_field(fx_ui *ui) {
    if (ui->over.len == 0) return;
    uint32_t target = ui->over.items[ui->over.len - 1];
    const ui_hit *h = ui_hit_ptr(ui, target);
    if (!h || !h->field) return;
    ui_edit *edit = ui_edit_find(ui, target);
    if (!edit) return;
    bool twice = edit->last_click_at == target && (ui->now - edit->last_click) < 0.4;
    edit->last_click = ui->now;
    edit->last_click_at = target;
    ui->has_pending_click = true;
    ui->pending_click = (ui_pending_click){ target, ui->pointer.position, ui->shift, twice };
    if (h->drag_select) ui->has_selecting = true, ui->selecting = target;
}

static void ui_grab_content(fx_ui *ui) {
    if (ui->has_selecting || ui->has_drag) return;
    for (uint32_t i = ui->over.len; i-- > 0;) {
        uint32_t id = ui->over.items[i];
        const ui_scroll_state *s = ui_scroll_find(ui, id);
        if (!s || (s->no_drag_scroll && !ui->touch) || (!ui_overflows_x(s) && !ui_overflows_y(s))) continue;
        ui->has_content_drag = true;
        ui->content_drag = (ui_content_drag){ id, ui->pointer.position, s->position, { 0, 0 }, false };
        return;
    }
}

static void ui_drag_content(fx_ui *ui) {
    ui_content_drag *drag = &ui->content_drag;
    ui_scroll_state *s = ui_scroll_find(ui, drag->element);
    if (!s) return;
    fx_math_vec2 moved = { ui->pointer.position.x - drag->origin.x, ui->pointer.position.y - drag->origin.y };
    s->position = (fx_math_vec2){ s->scroll_x ? drag->scrolled.x - moved.x : s->position.x, s->scroll_y ? drag->scrolled.y - moved.y : s->position.y };
    s->position = ui_scroll_clamped(s);
    s->active = true;
    if (!drag->scrolling && (ui_abs(moved.x) > UI_SCROLL_BECOMES_DRAG || ui_abs(moved.y) > UI_SCROLL_BECOMES_DRAG)) {
        drag->scrolling = true;
        ui->held.len = 0;
    }
    fx_math_vec2 step = { moved.x - drag->previous.x, moved.y - drag->previous.y };
    drag->previous = moved;
    if (ui->dt <= 0 || (ui_abs(step.x) <= 0.5f && ui_abs(step.y) <= 0.5f)) return;
    s->momentum = (fx_math_vec2){ s->momentum.x * (1 - UI_SCROLL_SMOOTHING) - (step.x / ui->dt) * UI_SCROLL_SMOOTHING,
                                  s->momentum.y * (1 - UI_SCROLL_SMOOTHING) - (step.y / ui->dt) * UI_SCROLL_SMOOTHING };
}

static bool ui_scrolled_to(fx_ui *ui, uint32_t element, bool field, fx_math_vec2 *out) {
    if (field) {
        const ui_edit *e = ui_edit_find(ui, element);
        if (e) *out = e->scroll;
        return e != NULL;
    }
    const ui_scroll_state *s = ui_scroll_find(ui, element);
    if (s) *out = s->position;
    return s != NULL;
}

static bool ui_thumb_under(fx_ui *ui, fx_math_vec2 point) {
    for (uint32_t i = ui->bars.len; i-- > 0;) {
        ui_bar bar = ui->bars.items[i];
        if (!ui_contains(bar.thumb, point)) continue;
        if (!bar.vertical && i > 0) {
            const ui_bar *above = &ui->bars.items[i - 1];
            if (above->element == bar.element && above->vertical && ui_contains(above->thumb, point)) bar = *above;
        }
        fx_math_vec2 scrolled;
        if (!ui_scrolled_to(ui, bar.element, bar.field, &scrolled)) continue;
        ui->drag = (ui_thumb_drag){ bar.element, bar.field, bar.vertical, bar.vertical ? point.y : point.x, bar.vertical ? scrolled.y : scrolled.x };
        return true;
    }
    return false;
}

static void ui_drag_thumb(fx_ui *ui) {
    const ui_thumb_drag *grabbed = &ui->drag;
    const ui_bar *bar = NULL;
    for (uint32_t k = 0; k < ui->bars.len && !bar; k++)
        if (ui->bars.items[k].element == grabbed->element && ui->bars.items[k].vertical == grabbed->vertical) bar = &ui->bars.items[k];
    if (!bar) return;
    float pointer = grabbed->vertical ? ui->pointer.position.y : ui->pointer.position.x;
    float moved = bar->thumb_travel <= 0 ? 0 : grabbed->scrolled + (pointer - grabbed->origin) * (bar->max_scroll / bar->thumb_travel);
    float to = ui_clamp(moved, 0, bar->max_scroll);
    if (grabbed->field) {
        ui_edit *e = ui_edit_find(ui, grabbed->element);
        if (!e) return;
        if (grabbed->vertical) e->scroll.y = to;
        else e->scroll.x = to;
        e->active = true;
        return;
    }
    ui_scroll_state *s = ui_scroll_find(ui, grabbed->element);
    if (!s) return;
    if (grabbed->vertical) s->position.y = to;
    else s->position.x = to;
    s->position = ui_scroll_clamped(s);
    s->active = true;
}

FX_UI_API void fx_ui_set_pointer(fx_ui *ui, float x, float y, bool down) {
    ui->pointer.position = (fx_math_vec2){ x, y };
    ui->pointer.state = ui_advance(ui->pointer.state, down);
    ui->over.len = ui->within.len = 0;
    ui_chain_under(ui, ui->pointer.position);
    if (ui->pointer.state == FX_UI_PRESSED_THIS_FRAME) {
        if (ui_thumb_under(ui, ui->pointer.position)) {
            ui->has_drag = true;
            ui->over.len = ui->held.len = 0;
            return;
        }
        ui->held.len = 0;
        if (!ui_reserve(ui->held, ui->over.len)) ui_remember(ui, FX_UI_OUT_OF_MEMORY);
        else memcpy(ui->held.items, ui->over.items, ui->over.len * sizeof(uint32_t)), ui->held.len = ui->over.len;
        ui_take_focus(ui);
        ui_press_field(ui);
        ui_grab_content(ui);
    } else if (!ui_is_down(ui->pointer.state)) {
        ui->has_drag = ui->has_selecting = ui->has_content_drag = false;
        if (ui->pointer.state == FX_UI_IDLE) ui->held.len = 0;
    }
    if (ui->has_drag) ui_drag_thumb(ui);
    bool dragging = ui->pointer.state == FX_UI_PRESSED;
    if (ui->has_content_drag && dragging) ui_drag_content(ui);
    if (ui->has_selecting && dragging) {
        ui->has_pending_click = true;
        ui->pending_click = (ui_pending_click){ ui->selecting, ui->pointer.position, true, false };
    }
}

/* ---- What the elements are going through ---------------------------------- */

static inline bool ui_is_activated(const fx_ui *ui, uint32_t id) { return id != 0 && ui->activated == id; }
static bool ui_is_pressing(const fx_ui *ui, uint32_t id) {
    return (ui_is_down(ui->pointer.state) && UI_FOUND(ui->held, id)) || (ui_is_down(ui->activation) && ui_is_activated(ui, id));
}
static bool ui_went_down(const fx_ui *ui, uint32_t id) {
    return (ui->pointer.state == FX_UI_PRESSED_THIS_FRAME && UI_FOUND(ui->held, id)) ||
           (ui->activation == FX_UI_PRESSED_THIS_FRAME && ui_is_activated(ui, id));
}
static bool ui_came_up(const fx_ui *ui, uint32_t id) {
    return (ui->pointer.state == FX_UI_RELEASED_THIS_FRAME && UI_FOUND(ui->held, id) && UI_FOUND(ui->over, id)) ||
           (ui->activation == FX_UI_RELEASED_THIS_FRAME && ui_is_activated(ui, id) && ui->focus == id);
}
static inline uint32_t ui_open_id(const fx_ui *ui) {
    return ui->open.len ? ui->nodes.items[ui->open.items[ui->open.len - 1].element].id : 0;
}

FX_UI_API bool fx_ui_hovered(const fx_ui *ui) { return UI_FOUND(ui->over, ui_open_id(ui)); }
FX_UI_API bool fx_ui_pressed(const fx_ui *ui) { return ui_is_pressing(ui, ui_open_id(ui)); }
FX_UI_API bool fx_ui_just_pressed(const fx_ui *ui) { return ui_went_down(ui, ui_open_id(ui)); }
FX_UI_API bool fx_ui_just_released(const fx_ui *ui) { return ui_came_up(ui, ui_open_id(ui)); }
FX_UI_API bool fx_ui_focused(const fx_ui *ui) { return ui->focus != 0 && ui->focus == ui_open_id(ui); }
FX_UI_API bool fx_ui_is_pointer_over(const fx_ui *ui, fx_ui_str name) { return UI_FOUND(ui->over, ui_id(name)); }
FX_UI_API bool fx_ui_is_pointer_within(const fx_ui *ui, fx_ui_str name) { return UI_FOUND(ui->within, ui_id(name)); }
FX_UI_API bool fx_ui_is_element_pressed(const fx_ui *ui, fx_ui_str name) { return ui_is_pressing(ui, ui_id(name)); }
FX_UI_API bool fx_ui_is_element_released(const fx_ui *ui, fx_ui_str name) { return ui_came_up(ui, ui_id(name)); }
FX_UI_API bool fx_ui_is_focused(const fx_ui *ui, fx_ui_str name) { return ui->focus != 0 && ui->focus == ui_id(name); }

FX_UI_API bool fx_ui_box_of(const fx_ui *ui, fx_ui_str name, fx_ui_box *out) {
    const ui_hit *h = ui_hit_ptr(ui, ui_id(name));
    if (h) *out = h->box;
    return h != NULL;
}

FX_UI_API bool fx_ui_wants_pointer(const fx_ui *ui) {
    for (uint32_t k = 0; k < ui->over.len; k++) {
        const ui_hit *h = ui_hit_ptr(ui, ui->over.items[k]);
        if (h && h->solid) return true;
    }
    return false;
}

uint32_t ui_focused_hit(const fx_ui *ui) { return ui->focus == 0 ? UI_NONE : ui_hit_of(ui, ui->focus); }

static bool ui_holds_every_key(const fx_ui *ui) {
    uint32_t at = ui_focused_hit(ui);
    return at != UI_NONE && ui->hits.items[at].has_focus && ui->hits.items[at].focus.keys == FX_UI_KEYS_ALL;
}

FX_UI_API bool fx_ui_holds_every_key(const fx_ui *ui) { return ui_holds_every_key(ui); }
FX_UI_API bool fx_ui_wants_keyboard(const fx_ui *ui) {
    return ui->focus != 0 && (ui_edit_find(ui, ui->focus) != NULL || ui_holds_every_key(ui));
}
FX_UI_API const uint32_t *fx_ui_pointer_over(const fx_ui *ui, size_t *count) {
    *count = ui->over.len;
    return ui->over.items;
}

FX_UI_API uint8_t fx_ui_cursor(const fx_ui *ui) {
    if (ui->requested_cursor) return ui->requested_cursor;
    for (uint32_t i = ui->over.len; i-- > 0;) {
        const ui_hit *h = ui_hit_ptr(ui, ui->over.items[i]);
        if (h && h->cursor) return h->cursor;
    }
    return FX_UI_CURSOR_ARROW;
}
FX_UI_API void fx_ui_set_cursor(fx_ui *ui, uint8_t shape) { ui->requested_cursor = shape; }

FX_UI_API bool fx_ui_caret(const fx_ui *ui, fx_ui_box *out) {
    if (!ui->has_caret || ui->focus != ui->caret_id) return false;
    *out = ui->caret_box;
    return true;
}

/* ---- Focus ---------------------------------------------------------------- */

FX_UI_API void fx_ui_set_focus(fx_ui *ui, fx_ui_str name) { ui->focus = ui_id(name); }
FX_UI_API void fx_ui_clear_focus(fx_ui *ui) { ui->focus = 0; }
FX_UI_API uint32_t fx_ui_focus_id(const fx_ui *ui) { return ui->focus; }

static inline bool ui_walkable(const ui_hit *h) { return h->has_focus && h->focus.tab_stop; }

typedef struct ui_tab_place { uint8_t group; int16_t tab_index; uint32_t index; } ui_tab_place;

static ui_tab_place ui_place_of(const ui_hit *h, uint32_t index) {
    bool numbered = h->has_focus && h->focus.numbered;
    return (ui_tab_place){ numbered ? 0 : 1, numbered ? h->focus.tab_index : 0, index };
}
static bool ui_before(ui_tab_place a, ui_tab_place b) {
    if (a.group != b.group) return a.group < b.group;
    if (a.tab_index != b.tab_index) return a.tab_index < b.tab_index;
    return a.index < b.index;
}
static inline bool ui_ahead(ui_tab_place a, ui_tab_place b, bool forward) { return forward ? ui_before(a, b) : ui_before(b, a); }

/* The way's slot among a focus's named neighbours: up, down, left, right,
 * next, previous. */
static const uint8_t ui_toward_slot[6] = { 4, 5, 0, 1, 2, 3 };

static bool ui_named_step(fx_ui *ui, uint8_t way) {
    uint32_t at = ui_focused_hit(ui);
    if (at == UI_NONE || !ui->hits.items[at].has_focus) return false;
    uint32_t named = ui->hits.items[at].focus.toward[ui_toward_slot[way]];
    if (!named || ui_hit_of(ui, named) == UI_NONE) return false;
    ui->focus = named;
    return true;
}

static void ui_step_tab(fx_ui *ui, bool forward) {
    if (ui_named_step(ui, forward ? FX_UI_NEXT : FX_UI_PREVIOUS)) return;
    uint32_t at = ui_focused_hit(ui);
    bool has_here = at != UI_NONE, has_nearest = false, has_first = false;
    ui_tab_place here = has_here ? ui_place_of(&ui->hits.items[at], at) : (ui_tab_place){ 0 }, nearest = { 0 }, first = { 0 };
    for (uint32_t i = 0; i < ui->hits.len; i++) {
        const ui_hit *h = &ui->hits.items[i];
        if (!ui_walkable(h)) continue;
        ui_tab_place place = ui_place_of(h, i);
        if (!has_first || ui_ahead(place, first, forward)) first = place, has_first = true;
        if (!has_here || !ui_ahead(here, place, forward)) continue;
        if (!has_nearest || ui_ahead(place, nearest, forward)) nearest = place, has_nearest = true;
    }
    if (has_nearest) ui->focus = ui->hits.items[nearest.index].id;
    else if (has_first) ui->focus = ui->hits.items[first.index].id;
}

typedef struct ui_seen { float near, far, side_start, side_end; } ui_seen;

static ui_seen ui_seen_of(fx_ui_box b, uint8_t way) {
    switch (way) {
    case FX_UI_DOWN: return (ui_seen){ b.y, ui_bottom(b), b.x, ui_right(b) };
    case FX_UI_UP: return (ui_seen){ -ui_bottom(b), -b.y, b.x, ui_right(b) };
    case FX_UI_RIGHT_WAY: return (ui_seen){ b.x, ui_right(b), b.y, ui_bottom(b) };
    default: return (ui_seen){ -ui_right(b), -b.x, b.y, ui_bottom(b) };
    }
}

typedef struct ui_candidate { uint8_t tier; float distance, offset; uint32_t index; } ui_candidate;

static ui_candidate ui_candidate_of(ui_seen seen, ui_seen start, uint32_t index) {
    float overlap = ui_min(seen.side_end, start.side_end) - ui_max(seen.side_start, start.side_start);
    float gap = ui_max(0, seen.near - start.far);
    float across = overlap > 0 ? 0 : ui_max(seen.side_start - start.side_end, start.side_start - seen.side_end);
    return (ui_candidate){ overlap > 0 ? 0 : 1, gap + 2 * across,
                           ui_abs((seen.side_start + seen.side_end) / 2 - (start.side_start + start.side_end) / 2), index };
}

static bool ui_beats(ui_candidate a, ui_candidate b) {
    if (a.tier != b.tier) return a.tier < b.tier;
    if (a.distance != b.distance) return a.distance < b.distance;
    return a.offset < b.offset;
}

static void ui_step_toward(fx_ui *ui, uint8_t way) {
    uint32_t at = ui_focused_hit(ui);
    if (at == UI_NONE) return ui_step_tab(ui, true);
    if (ui_named_step(ui, way)) return;
    const ui_hit *from = &ui->hits.items[at];
    ui_seen start = ui_seen_of(ui_drawn_box(&from->motion, from->box), way);
    bool has_best = false;
    ui_candidate best = { 0 };
    for (uint32_t i = 0; i < ui->hits.len; i++) {
        const ui_hit *h = &ui->hits.items[i];
        if (!ui_walkable(h) || h->id == from->id) continue;
        fx_ui_box box = ui_drawn_box(&h->motion, h->box);
        if (!(box.x < h->reach.right && h->reach.left < ui_right(box) && box.y < h->reach.bottom && h->reach.top < ui_bottom(box))) continue;
        ui_seen seen = ui_seen_of(box, way);
        if (!((seen.near + seen.far) / 2 > (start.near + start.far) / 2 && seen.far > start.far)) continue;
        ui_candidate c = ui_candidate_of(seen, start, i);
        if (!has_best || ui_beats(c, best)) best = c, has_best = true;
    }
    if (has_best) ui->focus = ui->hits.items[best.index].id;
}

FX_UI_API bool fx_ui_navigate(fx_ui *ui, uint8_t way) {
    if (way > FX_UI_RIGHT_WAY || ui_holds_every_key(ui)) return false;
    uint32_t before = ui->focus;
    if (way == FX_UI_NEXT || way == FX_UI_PREVIOUS) ui_step_tab(ui, way == FX_UI_NEXT);
    else ui_step_toward(ui, way);
    return ui->focus != before;
}

FX_UI_API bool fx_ui_navigable(const fx_ui *ui) {
    uint32_t at = ui_focused_hit(ui);
    return at != UI_NONE && ui->hits.items[at].has_focus;
}

FX_UI_API void fx_ui_hold_navigation(fx_ui *ui, uint8_t way) {
    ui->stepped_way = FX_UI_NO_WAY;
    if (way == FX_UI_NO_WAY) {
        ui->held_way = FX_UI_NO_WAY;
        return;
    }
    if (ui->held_way != way) {
        ui->held_way = way;
        ui->hold_next_at = ui->now + (double)ui->repeat_delay;
        ui->stepped_way = way;
        fx_ui_navigate(ui, way);
        return;
    }
    if (ui->now < ui->hold_next_at) return;
    ui->stepped_way = way;
    fx_ui_navigate(ui, way);
    ui->hold_next_at += (double)ui->repeat_interval;
    if (ui->hold_next_at <= ui->now) ui->hold_next_at = ui->now + (double)ui->repeat_interval;
}

FX_UI_API uint8_t fx_ui_stepped(const fx_ui *ui) { return ui->stepped_way; }
FX_UI_API void fx_ui_set_repeat(fx_ui *ui, float delay, float interval) { ui->repeat_delay = delay, ui->repeat_interval = interval; }

FX_UI_API void fx_ui_set_activate(fx_ui *ui, bool down) {
    ui->activation = ui_advance(ui->activation, down && !ui_holds_every_key(ui));
    if (ui->activation == FX_UI_PRESSED_THIS_FRAME) ui->activated = ui->focus;
    else if (ui->activation == FX_UI_IDLE) ui->activated = 0;
}

/* ---- Typing --------------------------------------------------------------- */

static ui_edit *ui_focused(const fx_ui *ui) { return ui->focus ? ui_edit_find(ui, ui->focus) : NULL; }
static inline fx_ui_str ui_str(const char *p, size_t len) { return (fx_ui_str){ p, len }; }

static bool ui_take_clipboard(fx_ui *ui, const ui_edit *e, fx_ui_str *taken) {
    size_t start, end, len;
    const char *shown = ui_edit_shown(e, &len);
    if (!ui_edit_selection(e, &start, &end)) start = end = 0;
    ui->clipboard.len = 0;
    if (!ui_reserve(ui->clipboard, end - start + 1)) return false;
    memcpy(ui->clipboard.items, shown + start, end - start);
    ui->clipboard.len = end - start;
    *taken = ui_str(ui->clipboard.items, ui->clipboard.len);
    return true;
}

static bool ui_text_action(fx_ui *ui, ui_edit *e, fx_ui_action action, fx_ui_str *taken) {
    static const uint8_t undo_of[] = { [FX_UI_EDIT_BACKSPACE] = UI_BACKSPACE + 1, [FX_UI_EDIT_DELETE] = UI_DELETE + 1,
                                       [FX_UI_EDIT_BACKSPACE_WORD] = UI_DELETE_WORD + 1, [FX_UI_EDIT_DELETE_WORD] = UI_DELETE_WORD + 1,
                                       [FX_UI_EDIT_CUT] = UI_CUT + 1, [FX_UI_EDIT_PASTE] = UI_PASTE + 1, [FX_UI_EDIT_REDO] = 0 };
    uint8_t undo = undo_of[action.kind];
    if (action.kind == FX_UI_EDIT_SUBMIT && e->multiline) undo = UI_INSERT + 1;
    if (undo && !ui_edit_push_undo(e, undo - 1)) return false;
    uint32_t before = e->revision;
    bool ok = true, ignored;
    switch (action.kind) {
    case FX_UI_EDIT_MOVE: ui_edit_move(e, action.to, action.select); break;
    case FX_UI_EDIT_BACKSPACE: ok = ui_edit_backspace(e); break;
    case FX_UI_EDIT_DELETE: ok = ui_edit_delete_forward(e); break;
    case FX_UI_EDIT_BACKSPACE_WORD: ok = ui_edit_backspace_word(e); break;
    case FX_UI_EDIT_DELETE_WORD: ok = ui_edit_delete_word_forward(e); break;
    case FX_UI_EDIT_SELECT_ALL: ui_edit_select_all(e); break;
    case FX_UI_EDIT_COPY: ok = ui_take_clipboard(ui, e, taken); break;
    case FX_UI_EDIT_CUT:
        ok = ui_take_clipboard(ui, e, taken) && ui_edit_delete_selection(e, &ignored);
        e->blink = 0;
        break;
    case FX_UI_EDIT_PASTE: ok = ui_edit_insert(e, action.text.ptr, action.text.len, e->max_length); break;
    case FX_UI_EDIT_SUBMIT:
        e->submitted = true;
        if (e->multiline) ok = ui_edit_insert(e, "\n", 1, e->max_length);
        break;
    case FX_UI_EDIT_UNDO: ok = ui_edit_step(e, true, &ignored); break;
    case FX_UI_EDIT_REDO: ok = ui_edit_step(e, false, &ignored); break;
    default: break;
    }
    if (e->revision != before) e->changed = true;
    e->active = true;
    return ok;
}

FX_UI_API fx_ui_str fx_ui_text_action(fx_ui *ui, fx_ui_action action) {
    fx_ui_str taken = { 0 };
    ui_edit *e = ui_focused(ui);
    if (!e || action.kind > FX_UI_EDIT_REDO) return taken;
    if (!ui_text_action(ui, e, action, &taken)) {
        ui_remember(ui, FX_UI_OUT_OF_MEMORY);
        return (fx_ui_str){ 0 };
    }
    return taken;
}

FX_UI_API void fx_ui_type_text(fx_ui *ui, fx_ui_str text) {
    ui_edit *e = ui_focused(ui);
    if (!e) return;
    uint32_t before = e->revision;
    if (!ui_edit_push_undo(e, UI_INSERT) || !ui_edit_insert(e, text.ptr, text.len, e->max_length)) ui_remember(ui, FX_UI_OUT_OF_MEMORY);
    if (e->revision != before) e->changed = true;
    e->active = true;
}

FX_UI_API bool fx_ui_text_value_of(const fx_ui *ui, fx_ui_str name, fx_ui_str *out) {
    const ui_edit *e = ui_edit_find(ui, ui_id(name));
    if (e) *out = ui_str(e->text.items, e->text.len);
    return e != NULL;
}

FX_UI_API void fx_ui_set_text_value(fx_ui *ui, fx_ui_str name, fx_ui_str value) {
    ui_edit *e = ui_edit_find(ui, ui_id(name));
    if (!e) return;
    if (!ui_edit_set_value(e, value.ptr, value.len)) ui_remember(ui, FX_UI_OUT_OF_MEMORY);
    e->active = true;
}

FX_UI_API bool fx_ui_text_changed(const fx_ui *ui, fx_ui_str name) {
    const ui_edit *e = ui_edit_find(ui, ui_id(name));
    return e && e->changed_this_frame;
}
FX_UI_API bool fx_ui_text_submitted(const fx_ui *ui, fx_ui_str name) {
    const ui_edit *e = ui_edit_find(ui, ui_id(name));
    return e && e->submitted_this_frame;
}

static bool ui_view_of(const ui_edit *e, fx_ui_edit_view *out) {
    if (!e) return false;
    size_t len;
    const char *shown = ui_edit_shown(e, &len);
    *out = (fx_ui_edit_view){ ui_str(e->text.items, e->text.len), ui_str(shown, len), e->cursor, e->anchor };
    return true;
}
FX_UI_API bool fx_ui_edit_of(const fx_ui *ui, fx_ui_str name, fx_ui_edit_view *out) { return ui_view_of(ui_edit_find(ui, ui_id(name)), out); }
FX_UI_API bool fx_ui_focused_edit(const fx_ui *ui, fx_ui_edit_view *out) { return ui_view_of(ui_focused(ui), out); }

static size_t ui_start_before(const char *run, size_t len, size_t at) {
    return at < len && (run[at] & 0xC0) == 0x80 ? ui_previous(run, len, at) : at;
}

FX_UI_API void fx_ui_replace_focused_text(fx_ui *ui, fx_ui_str text, size_t selection_start, size_t selection_end) {
    ui_edit *e = ui_focused(ui);
    if (!e) return;
    size_t kept = text.len;
    if (e->max_length) {
        size_t count = 0, upto = 0;
        for (; upto < text.len && count < e->max_length; count++) upto = ui_next(text.ptr, text.len, upto);
        kept = upto;
    }
    if (e->text.len != kept || (kept && memcmp(e->text.items, text.ptr, kept) != 0)) {
        if (!ui_edit_push_undo(e, UI_INSERT) || !ui_edit_set_value(e, text.ptr, kept)) return ui_remember(ui, FX_UI_OUT_OF_MEMORY);
        e->changed = true;
    }
    size_t len;
    const char *shown = ui_edit_shown(e, &len);
    size_t at = ui_start_before(shown, len, selection_end < len ? selection_end : len);
    size_t anchor = ui_start_before(shown, len, selection_start < len ? selection_start : len);
    e->cursor = at;
    e->anchor = anchor == at ? SIZE_MAX : anchor;
    e->blink = 0;
    e->active = true;
}

FX_UI_API void fx_ui_submit_focused(fx_ui *ui) {
    ui_edit *e = ui_focused(ui);
    if (e) e->submitted = e->active = true;
}

/* ---- Layout's bugs -------------------------------------------------------- */

static fx_math_vec2 ui_beyond(fx_ui_box inner, fx_ui_box outer) {
    return (fx_math_vec2){ ui_max(ui_max(0, outer.x - inner.x), inner.x + inner.width - (outer.x + outer.width)),
                           ui_max(ui_max(0, outer.y - inner.y), inner.y + inner.height - (outer.y + outer.height)) };
}

static fx_ui_str ui_first_text_in(const fx_ui *ui, uint32_t index) {
    for (uint32_t i = index; i < ui->nodes.len; i++) {
        uint32_t r = ui->nodes.items[i].run;
        if (r == UI_NONE) continue;
        uint32_t up = i;
        while (up != index && up != 0) up = ui->nodes.items[up].parent;
        if (up != index) break;
        return ui_str(ui->strings.items + ui->runs.items[r].start, ui->runs.items[r].len);
    }
    return ui_str("", 0);
}

FX_UI_API size_t fx_ui_spills(const fx_ui *ui, fx_ui_spill *into, size_t capacity) {
    size_t found = 0;
    fx_ui_box safe = ui_safe_box(ui), surface = ui_box(0, 0, ui->surface.width, ui->surface.height);
    for (uint32_t i = 1; i < ui->nodes.len && found < capacity; i++) {
        const ui_node *e = &ui->nodes.items[i];
        const ui_look *l = &ui->looks.items[i];
        if (!ui_is_identity(&l->motion)) continue;
        fx_math_vec2 over = { 0, 0 };
        const ui_node *parent = &ui->nodes.items[e->parent];
        fx_ui_box within = parent->box;
        if (l->floating != UI_NONE) {
            const ui_floating *f = &ui->floatings.items[l->floating];
            within = f->keep_on_screen ? safe : surface;
            if (f->clip != FX_UI_CUT_TARGET) over = ui_beyond(e->box, within);
        } else {
            over = ui_beyond(e->box, parent->box);
            if (parent->scroll_x) over.x = 0;
            if (parent->scroll_y) over.y = 0;
        }
        if (e->run != UI_NONE) {
            const ui_run *run = &ui->runs.items[e->run];
            for (uint32_t k = 0; k < run->lines_len; k++) over.x = ui_max(over.x, ui->lines.items[run->lines_start + k].width - e->box.width);
        }
        if (over.x <= 0.5f && over.y <= 0.5f) continue;
        into[found++] = (fx_ui_spill){ e->id, ui_first_text_in(ui, i), over.x, over.y, e->box, within };
    }
    return found;
}
