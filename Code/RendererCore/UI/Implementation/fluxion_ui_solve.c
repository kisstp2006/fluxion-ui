/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* fx_ui_end: grow and shrink each axis from the root down, wrap the text,
 * place everything and draw it, then the floating elements, the scroll
 * extents, what the pointer can find, and the callbacks. */

#include "fluxion_ui_internal.h"

#define UI_TRY(x) do { if (!(x)) return false; } while (0)

static inline const uint32_t *ui_children(const fx_ui *ui, const ui_node *n) { return ui->children.items + n->children_start; }
static inline float ui_floor_of(const ui_node *n, bool x) { return ui_max(ui_sizing_on(n, x)->min, ui_min_on(n, x)); }
static inline bool ui_at_floor(const ui_node *n, bool x) { return ui_dim_on(n, x) <= ui_floor_of(n, x) + UI_EPSILON; }
static inline float ui_percent_of(const fx_ui_sizing *s, float inner) { return ui_max(0, inner * s->fraction + s->extra); }

/* ---- Growing and shrinking ------------------------------------------------ */

static bool ui_grow_run(fx_ui *ui, const uint32_t *children, uint32_t count, bool x, float spare) {
    ui_node *nodes = ui->nodes.items;
    ui->resizable.len = 0;
    UI_TRY(ui_reserve(ui->resizable, count));
    for (uint32_t k = 0; k < count; k++) {
        const ui_node *c = &nodes[children[k]];
        const fx_ui_sizing *s = ui_sizing_on(c, x);
        if (s->kind != FX_UI_GROW_KIND || s->weight <= 0 || ui_dim_on(c, x) >= s->max) continue;
        ui->resizable.items[ui->resizable.len++] = children[k];
    }
    for (uint32_t passes = 0; spare > UI_EPSILON && ui->resizable.len > 0 && passes <= count + 1; passes++) {
        float smallest = UI_FLOAT_MAX, next_smallest = UI_FLOAT_MAX, weight_at_smallest = 0;
        for (uint32_t k = 0; k < ui->resizable.len; k++) {
            const ui_node *c = &nodes[ui->resizable.items[k]];
            float weight = ui_sizing_on(c, x)->weight, claim = ui_dim_on(c, x) / weight;
            if (claim < smallest - UI_EPSILON) next_smallest = smallest, smallest = claim, weight_at_smallest = weight;
            else if (claim <= smallest + UI_EPSILON) weight_at_smallest += weight;
            else if (claim < next_smallest) next_smallest = claim;
        }
        if (weight_at_smallest <= 0) break;
        float to_next = next_smallest == UI_FLOAT_MAX ? UI_FLOAT_MAX : next_smallest - smallest;
        float step = ui_min(to_next, spare / weight_at_smallest);
        if (step <= 0) break;
        float given = 0;
        for (uint32_t k = 0; k < ui->resizable.len; k++) {
            ui_node *c = &nodes[ui->resizable.items[k]];
            const fx_ui_sizing *s = ui_sizing_on(c, x);
            float current = ui_dim_on(c, x);
            if (current / s->weight > smallest + UI_EPSILON) continue;
            float grown = ui_min(current + step * s->weight, s->max);
            given += grown - current;
            ui_set_dim(c, x, grown);
        }
        spare -= given;
        if (given <= UI_EPSILON) break;
        uint32_t kept = 0;
        for (uint32_t k = 0; k < ui->resizable.len; k++) {
            const ui_node *c = &nodes[ui->resizable.items[k]];
            if (ui_dim_on(c, x) < ui_sizing_on(c, x)->max) ui->resizable.items[kept++] = ui->resizable.items[k];
        }
        ui->resizable.len = kept;
    }
    return true;
}

static bool ui_shrink_run(fx_ui *ui, const uint32_t *children, uint32_t count, bool x, float excess) {
    ui_node *nodes = ui->nodes.items;
    ui->resizable.len = 0;
    UI_TRY(ui_reserve(ui->resizable, count));
    for (uint32_t k = 0; k < count; k++) {
        const ui_node *c = &nodes[children[k]];
        const fx_ui_sizing *s = ui_sizing_on(c, x);
        if ((s->kind == FX_UI_FIXED_KIND && s->min >= s->max) || s->kind == FX_UI_PERCENT_KIND || ui_at_floor(c, x)) continue;
        ui->resizable.items[ui->resizable.len++] = children[k];
    }
    for (uint32_t passes = 0; excess > UI_EPSILON && ui->resizable.len > 0 && passes <= count + 1; passes++) {
        float largest = 0, next_largest = 0, count_at_largest = 0;
        for (uint32_t k = 0; k < ui->resizable.len; k++) {
            float size = ui_dim_on(&nodes[ui->resizable.items[k]], x);
            if (size > largest + UI_EPSILON) next_largest = largest, largest = size, count_at_largest = 1;
            else if (size >= largest - UI_EPSILON) count_at_largest += 1;
            else if (size > next_largest) next_largest = size;
        }
        if (count_at_largest <= 0) break;
        float step = ui_min(largest - next_largest, excess / count_at_largest);
        if (step <= 0) break;
        float taken = 0;
        for (uint32_t k = 0; k < ui->resizable.len; k++) {
            ui_node *c = &nodes[ui->resizable.items[k]];
            float current = ui_dim_on(c, x);
            if (current < largest - UI_EPSILON) continue;
            float shrunk = ui_max(current - step, ui_floor_of(c, x));
            taken += current - shrunk;
            ui_set_dim(c, x, shrunk);
        }
        excess -= taken;
        if (taken <= UI_EPSILON) break;
        uint32_t kept = 0;
        for (uint32_t k = 0; k < ui->resizable.len; k++)
            if (!ui_at_floor(&nodes[ui->resizable.items[k]], x)) ui->resizable.items[kept++] = ui->resizable.items[k];
        ui->resizable.len = kept;
    }
    return true;
}

static bool ui_distribute_run(fx_ui *ui, const ui_node *parent, const uint32_t *children, uint32_t count, bool x, float inner) {
    if (count == 0) return true;
    float content = count > 1 ? (float)((count - 1) * (uint32_t)parent->gap) : 0;
    for (uint32_t k = 0; k < count; k++) content += ui_dim_on(&ui->nodes.items[children[k]], x);
    float spare = inner - content;
    if (ui_abs(spare) < UI_EPSILON) return true;
    return spare > 0 ? ui_grow_run(ui, children, count, x, spare) : ui_shrink_run(ui, children, count, x, -spare);
}

/* Where a wrapping element's line starting at child `from` ends: children
 * are broken on by their size, a growing one by its least. */
static ui_wrap_line ui_wrap_line_of(const fx_ui *ui, const ui_node *parent, uint32_t from, bool x, float inner) {
    const uint32_t *children = ui_children(ui, parent);
    float gap = (float)parent->gap, breaking = 0;
    ui_wrap_line line = { 0, 0, 0 };
    for (uint32_t k = from; k < parent->children_length; k++) {
        const ui_node *c = &ui->nodes.items[children[k]];
        float step = ui_sizing_on(c, x)->kind == FX_UI_GROW_KIND ? ui_floor_of(c, x) : ui_dim_on(c, x);
        float with_gap = line.count == 0 ? step : gap + step;
        if (line.count > 0 && breaking + with_gap > inner + UI_EPSILON) break;
        breaking += with_gap;
        line.main += line.count == 0 ? ui_dim_on(c, x) : gap + ui_dim_on(c, x);
        line.cross = ui_max(line.cross, ui_dim_on(c, !x));
        line.count++;
    }
    return line;
}

static float ui_wrap_cross(const fx_ui *ui, const ui_node *parent, bool x, float inner) {
    float total = 0;
    uint32_t lines = 0;
    for (uint32_t at = 0; at < parent->children_length; lines++) {
        ui_wrap_line line = ui_wrap_line_of(ui, parent, at, x, inner);
        if (line.count == 0) break;
        total += line.cross;
        at += line.count;
    }
    if (lines > 1) total += (float)(lines - 1) * (float)parent->wrap_gap;
    return total;
}

/* One axis, breadth first from `from`: each parent's children given their
 * shares of it. */
static bool ui_size_along(fx_ui *ui, bool x, uint32_t from) {
    ui->queue.len = 0;
    uint32_t *first = ui_more(ui->queue);
    UI_TRY(first);
    *first = from;
    for (uint32_t at = 0; at < ui->queue.len; at++) {
        uint32_t parent_index = ui->queue.items[at];
        const ui_node *parent = &ui->nodes.items[parent_index];
        float inner = ui_max(0, ui_dim_on(parent, x) - ui_pad_on(parent->padding, x));
        const uint32_t *children = ui_children(ui, parent);
        uint32_t count = parent->children_length;
        bool scrolls = x ? parent->scroll_x : parent->scroll_y;
        float widest = 0;
        if (scrolls)
            for (uint32_t k = 0; k < count; k++) widest = ui_max(widest, ui_dim_on(&ui->nodes.items[children[k]], x));
        for (uint32_t k = 0; k < count; k++) {
            ui_node *c = &ui->nodes.items[children[k]];
            const fx_ui_sizing *s = ui_sizing_on(c, x);
            if (s->kind == FX_UI_PERCENT_KIND) ui_set_dim(c, x, ui_sclamp(s, ui_percent_of(s, inner)));
        }
        if ((parent->direction == FX_UI_LEFT_TO_RIGHT) == x) {
            if (parent->wrap) {
                for (uint32_t k = 0; k < count;) {
                    ui_wrap_line line = ui_wrap_line_of(ui, parent, k, x, inner);
                    if (line.count == 0) break;
                    UI_TRY(ui_distribute_run(ui, parent, children + k, line.count, x, inner));
                    k += line.count;
                }
            } else {
                UI_TRY(ui_distribute_run(ui, parent, children, count, x, inner));
            }
        } else {
            float room = scrolls ? ui_max(inner, widest) : inner;
            for (uint32_t k = 0; k < count; k++) {
                ui_node *c = &ui->nodes.items[children[k]];
                const fx_ui_sizing *s = ui_sizing_on(c, x);
                if (s->kind == FX_UI_GROW_KIND) ui_set_dim(c, x, ui_min(inner, s->max));
                ui_set_dim(c, x, ui_max(ui_min_on(c, x), ui_min(ui_dim_on(c, x), room)));
            }
        }
        UI_TRY(ui_reserve(ui->queue, count));
        memcpy(ui->queue.items + ui->queue.len, children, count * sizeof(uint32_t));
        ui->queue.len += count;
    }
    return true;
}

static void ui_resolve_ratios(fx_ui *ui, bool x_settled) {
    for (uint32_t i = 0; i < ui->nodes.len; i++) {
        ui_node *n = &ui->nodes.items[i];
        const fx_ui_sizing *s = ui_sizing_on(n, !x_settled);
        if (s->kind != FX_UI_RATIO_KIND || s->fraction <= 0) continue;
        if (x_settled) n->dim.height = n->dim.width / s->fraction;
        else n->dim.width = n->dim.height * s->fraction;
    }
}

/* ---- Floating elements ---------------------------------------------------- */

/* The element a floating one hangs off, or UI_NONE for the surface. */
static uint32_t ui_float_target(fx_ui *ui, const ui_float *f) {
    const ui_floating *config = &ui->floatings.items[ui->looks.items[f->element].floating];
    switch (config->attach) {
    case FX_UI_ATTACH_PARENT: return f->element == 0 ? UI_NONE : f->declared_in;
    case FX_UI_ATTACH_ID:
        if (!f->has_target) return UI_NONE;
        if (ui->element_index.len == 0) {
            /* Built once a frame, the first element of each id: the Zig
             * library searched every element for every floating one. */
            for (uint32_t i = 0; i < ui->nodes.len; i++)
                if (ui_map_find(&ui->element_index, ui->nodes.items[i].id) == UI_NONE) ui_map_put(&ui->element_index, ui->nodes.items[i].id, i);
        }
        return ui_map_find(&ui->element_index, f->target);
    default: return UI_NONE;
    }
}

static bool ui_size_floats(fx_ui *ui, bool x) {
    fx_ui_box safe = ui_safe_box(ui);
    for (uint32_t k = 0; k < ui->floats.len; k++) {
        const ui_float *f = &ui->floats.items[k];
        uint32_t target = ui_float_target(ui, f);
        float room = target != UI_NONE ? ui_dim_on(&ui->nodes.items[target], x) : x ? safe.width : safe.height;
        ui_node *n = &ui->nodes.items[f->element];
        const fx_ui_sizing *s = ui_sizing_on(n, x);
        float size = s->kind == FX_UI_GROW_KIND ? room : s->kind == FX_UI_PERCENT_KIND ? ui_percent_of(s, room) : ui_dim_on(n, x);
        float held = ui_clamp(size, s->min, s->max > 0 ? s->max : size);
        if (ui->floatings.items[ui->looks.items[f->element].floating].keep_on_screen) held = ui_min(held, x ? safe.width : safe.height);
        ui_set_dim(n, x, held);
        UI_TRY(ui_size_along(ui, x, f->element));
    }
    return true;
}

/* ---- Text ----------------------------------------------------------------- */

static bool ui_add_line(fx_ui *ui, ui_run *run, ui_line line) {
    ui_line *slot = ui_more(ui->lines);
    UI_TRY(slot);
    *slot = line;
    run->lines_len++;
    return true;
}
#define UI_LINE(s, l, w) ((ui_line){ (s), (l), (w), false, 0 })

static bool ui_break_words(fx_ui *ui, ui_run *run, const char *content, size_t len, float width) {
    const ui_measurer *m = &ui->measurer;
    ui_words words = { content, len, &run->style, m, 0 };
    bool started = false;
    uint32_t start = 0, stop = 0;
    float line_width = 0, gap = 0;
    for (ui_word w; ui_next_word(&words, &w);) {
        if (w.newline) {
            UI_TRY(ui_add_line(ui, run, UI_LINE(started ? start : w.start, started ? stop - start : 0, line_width)));
            started = false, line_width = 0, gap = 0;
            continue;
        }
        if (started) {
            if (line_width + gap + w.width <= width + 0.001f) {
                line_width += gap + w.width;
                stop = w.start + w.len;
                gap = w.space;
                continue;
            }
            UI_TRY(ui_add_line(ui, run, UI_LINE(start, stop - start, line_width)));
        }
        uint32_t from = w.start, word_end = w.start + w.len;
        float left = w.width;
        while (left > width + 0.001f) {
            uint32_t taken = ui_fitting(content + from, word_end - from, width, &run->style, m, true);
            if (taken >= word_end - from) break;
            UI_TRY(ui_add_line(ui, run, UI_LINE(from, taken, ui_measure(m, content + from, taken, &run->style).width)));
            from += taken;
            left = ui_measure(m, content + from, word_end - from, &run->style).width;
        }
        started = true, start = from, stop = word_end, line_width = left, gap = w.space;
    }
    if (started) UI_TRY(ui_add_line(ui, run, UI_LINE(start, stop - start, line_width)));
    return true;
}

/* Lines as they come, each cut short with an ellipsis where it is too wide. */
static bool ui_cut_lines(fx_ui *ui, ui_run *run, const char *content, size_t len, float width) {
    const ui_measurer *m = &ui->measurer;
    for (uint32_t from = 0;;) {
        const char *nl = ui_find_byte(content + from, '\n', len - from);
        uint32_t line_end = nl ? (uint32_t)(nl - content) : (uint32_t)len, line_len = line_end - from;
        const char *line = content + from;
        while (line_len > 0 && line[line_len - 1] == ' ') line_len--;
        float whole = ui_measure(m, line, line_len, &run->style).width;
        if (whole <= width + 0.001f) {
            UI_TRY(ui_add_line(ui, run, UI_LINE(from, line_len, whole)));
        } else {
            float dots = ui_measure(m, UI_ELLIPSIS, 3, &run->style).width;
            uint32_t kept = ui_fitting(line, line_len, width - dots, &run->style, m, false);
            while (kept > 0 && line[kept - 1] == ' ') kept--;
            float shown = kept > 0 ? ui_measure(m, line, kept, &run->style).width : 0;
            UI_TRY(ui_add_line(ui, run, ((ui_line){ from, kept, shown + dots, true, shown })));
        }
        if (line_end + 1 >= len) break;
        from = line_end + 1;
    }
    return true;
}

static bool ui_wrap_text(fx_ui *ui) {
    if (!ui->has_measurer) return true;
    ui->lines.len = 0;
    for (uint32_t r = 0; r < ui->runs.len; r++) {
        ui_run *run = &ui->runs.items[r];
        ui_node *n = &ui->nodes.items[run->element];
        float line_height = ui_line_height(&ui->measurer, &run->style);
        run->lines_start = ui->lines.len;
        run->lines_len = 0;
        const char *content = ui->strings.items + run->start;
        size_t len = ui_shown_len(content, run->len, &run->style);
        if (run->style.wrap == FX_UI_WRAP_WORDS) UI_TRY(ui_break_words(ui, run, content, len, n->dim.width));
        else UI_TRY(ui_cut_lines(ui, run, content, len, n->dim.width));
        if (run->lines_len == 0) UI_TRY(ui_add_line(ui, run, UI_LINE(0, 0, 0)));
        n->dim.height = n->min.height = line_height * (float)run->lines_len;
    }
    return true;
}

/* Heights fitted again from the bottom up, now that text has wrapped. */
static void ui_propagate_heights(fx_ui *ui) {
    for (uint32_t i = ui->nodes.len; i-- > 0;) {
        ui_node *e = &ui->nodes.items[i];
        if (e->run != UI_NONE || e->children_length == 0) continue;
        uint8_t kind = e->height.kind;
        if (kind == FX_UI_PERCENT_KIND || kind == FX_UI_RATIO_KIND || kind == FX_UI_FIXED_KIND || (kind == FX_UI_GROW_KIND && i == 0)) continue;
        bool stacked = e->direction == FX_UI_TOP_TO_BOTTOM;
        float padding = ui_pad_y(e->padding);
        bool clips = e->clip_y;
        if (e->wrap && !stacked) {
            float inner = ui_max(0, e->dim.width - ui_pad_x(e->padding));
            float stack = ui_wrap_cross(ui, e, true, inner) + padding;
            e->dim.height = ui_sclamp(&e->height, stack);
            e->min.height = ui_sclamp(&e->height, clips ? padding : stack);
            continue;
        }
        float height = 0, smallest = 0;
        const uint32_t *children = ui_children(ui, e);
        for (uint32_t k = 0; k < e->children_length; k++) {
            const ui_node *c = &ui->nodes.items[children[k]];
            if (stacked) {
                height += c->dim.height;
                if (!clips) smallest += c->min.height;
            } else {
                height = ui_max(height, c->dim.height);
                if (!clips) smallest = ui_max(smallest, c->min.height);
            }
        }
        if (stacked && e->children_length > 1) {
            float gaps = (float)((e->children_length - 1) * (uint32_t)e->gap);
            height += gaps;
            if (!clips) smallest += gaps;
        }
        e->dim.height = ui_sclamp(&e->height, height + padding);
        e->min.height = ui_sclamp(&e->height, smallest + padding);
    }
}

static bool ui_apply_slot_fit(fx_ui *ui) {
    for (uint32_t i = 0; i < ui->nodes.len; i++) {
        const ui_look *l = &ui->looks.items[i];
        bool contain = l->contain != 0;
        float ratio = contain ? l->contain : l->cover;
        if (ratio == 0) continue;
        ui_node *n = &ui->nodes.items[i];
        fx_ui_size size = n->dim;
        if (size.width <= 0 || size.height <= 0 || ratio <= 0) continue;
        n->dim = contain ? (fx_ui_size){ ui_min(size.width, size.height * ratio), ui_min(size.height, size.width / ratio) }
                         : (fx_ui_size){ ui_max(size.width, size.height * ratio), ui_max(size.height, size.width / ratio) };
        if (n->children_length > 0) UI_TRY(ui_size_along(ui, true, i) && ui_size_along(ui, false, i));
    }
    return true;
}

/* ---- Emitting ------------------------------------------------------------- */

static inline fx_ui_color ui_inked(const fx_ui *ui, fx_ui_color c) {
    fx_ui_color t = ui->ink;
    if (t.r >= 1 && t.g >= 1 && t.b >= 1 && t.a >= 1) return c;
    fx_ui_color out = ui_times(c, t);
    out.a = ui_clamp(out.a, 0, 1);
    return out;
}

/* A command for element `index`, its kind and box set, the rest to fill. */
static inline fx_ui_command *ui_command_for(fx_ui *ui, uint32_t index, uint8_t kind, fx_ui_box box) {
    fx_ui_command *c = ui_more(ui->output);
    if (!c) return NULL;
    c->box = box;
    c->transform = ui->stamp;
    c->id = ui->nodes.items[index].id;
    c->z_index = ui->looks.items[index].z_index;
    c->kind = kind;
    return c;
}

static bool ui_emit_scissor(fx_ui *ui, uint8_t kind, fx_ui_box box) {
    fx_ui_command *c = ui_more(ui->output);
    UI_TRY(c);
    memset(c, 0, sizeof *c);
    c->box = box;
    c->transform = FX_UI_IDENTITY;
    c->kind = kind;
    return true;
}

static bool ui_emit_background(fx_ui *ui, uint32_t index, fx_ui_box box) {
    if (ui_box_empty(box)) return true;
    const ui_look *l = &ui->looks.items[index];
    if (l->shadow.color.a > 0) {
        const fx_ui_shadow *shade = &l->shadow;
        fx_ui_color colour = ui_inked(ui, shade->color);
        fx_ui_box grown = ui_box(box.x + shade->offset.x - shade->spread, box.y + shade->offset.y - shade->spread,
                                 box.width + 2 * shade->spread, box.height + 2 * shade->spread);
        if (!ui_invisible(colour) && !ui_box_empty(grown)) {
            fx_ui_corners own = ui_clamp_corners(l->corner_radius, box.width, box.height);
            float r[4] = { own.top_left, own.top_right, own.bottom_right, own.bottom_left };
            for (int k = 0; k < 4; k++) r[k] = r[k] > 0 ? ui_max(0, r[k] + shade->spread) : 0;
            fx_ui_command *c = ui_command_for(ui, index, FX_UI_COMMAND_SHADOW, grown);
            UI_TRY(c);
            c->as.shadow = (fx_ui_shadow_command){ colour, shade->blur, { r[0], r[1], r[2], r[3] }, box, own };
        }
    }
    if (l->has_image) {
        fx_ui_command *c = ui_command_for(ui, index, FX_UI_COMMAND_IMAGE, box);
        UI_TRY(c);
        c->as.image = (fx_ui_image_command){
            ui_inked(ui, ui_invisible(l->image.background_color) ? l->background : l->image.background_color),
            ui_clamp_corners(l->corner_radius, box.width, box.height), l->image.texture, l->image.source,
            ui_inked(ui, l->image.tint), l->has_nine, l->nine,
        };
    } else {
        fx_ui_color fill = ui_inked(ui, l->background);
        fx_ui_color to = l->has_gradient ? ui_inked(ui, l->gradient.to) : UI_CLEAR;
        if (!ui_invisible(fill) || (l->has_gradient && !ui_invisible(to))) {
            fx_ui_command *c = ui_command_for(ui, index, FX_UI_COMMAND_RECTANGLE, box);
            UI_TRY(c);
            c->as.rectangle = (fx_ui_rectangle_command){ fill, l->has_gradient, { to, l->gradient.toward },
                                                         ui_clamp_corners(l->corner_radius, box.width, box.height) };
        }
    }
    if (l->custom) {
        fx_ui_command *c = ui_command_for(ui, index, FX_UI_COMMAND_CUSTOM, box);
        UI_TRY(c);
        c->as.custom = (fx_ui_custom_command){ l->custom, ui_inked(ui, UI_WHITE) };
    }
    return true;
}

static bool ui_emit_border(fx_ui *ui, uint32_t index, fx_ui_box box) {
    const ui_look *l = &ui->looks.items[index];
    fx_ui_padding w = l->border.width;
    if (!(w.left | w.right | w.top | w.bottom) || ui_box_empty(box)) return true;
    fx_ui_color line = ui_inked(ui, l->border.color);
    if (ui_invisible(line)) return true;
    fx_ui_command *c = ui_command_for(ui, index, FX_UI_COMMAND_BORDER, box);
    UI_TRY(c);
    c->as.border = (fx_ui_border_command){ line, w, ui_clamp_corners(l->corner_radius, box.width, box.height), l->border.position };
    return true;
}

static bool ui_emit_piece(fx_ui *ui, uint32_t index, const ui_style *style, const char *piece, size_t len, fx_ui_box box, fx_ui_color ink,
                          const fx_ui_effect *effects, uint32_t effect_count, uint32_t first, bool silhouette) {
    fx_ui_color shown = ui_inked(ui, ink);
    if (len == 0 || ui_invisible(shown)) return true;
    fx_ui_command *c = ui_command_for(ui, index, FX_UI_COMMAND_TEXT, box);
    UI_TRY(c);
    float line_height = __builtin_roundf(box.height);
    fx_ui_outline outline = style->outline;
    if (outline.width) outline.color = ui_inked(ui, outline.color);
    c->as.text = (fx_ui_text_command){
        piece, (uint32_t)len, first, shown, style->font_size, style->letter_spacing,
        line_height <= 0 ? 0 : line_height >= 65535 ? 65535 : (uint16_t)line_height, style->font,
        outline.width != 0, silhouette, outline, effects, effect_count,
    };
    return true;
}

static bool ui_emit_spanned(fx_ui *ui, uint32_t index, const ui_style *style, const char *content, size_t from, size_t to,
                            const ui_span *spans, uint32_t span_count, float x, float y, float line_height, uint32_t along_from) {
    const ui_measurer *m = &ui->measurer;
    float pen = x;
    for (uint32_t k = 0; k < span_count; k++) {
        const ui_span *span = &spans[k];
        size_t first = span->start > from ? span->start : from, last = span->end < to ? span->end : to;
        if (first >= last) continue;
        const char *piece = content + first;
        size_t len = last - first;
        const fx_ui_effect *effects = ui->effects.items + span->effects_start;
        uint32_t along = along_from + (uint32_t)ui_characters(content, first);
        float width = ui_measure(m, piece, len, style).width;
        if (!span->hidden) {
            if (span->has_shadow) {
                float em = (float)style->font_size;
                fx_ui_color c = span->shadow_color;
                c.a = ui_clamp(c.a * span->opacity, 0, 1);
                UI_TRY(ui_emit_piece(ui, index, style, piece, len,
                                     ui_box(pen + span->shadow_offset.x * em, y + span->shadow_offset.y * em, width, line_height), c, effects,
                                     span->effects_len, along, true));
            }
            UI_TRY(ui_emit_piece(ui, index, style, piece, len, ui_box(pen, y, width, line_height), ui_span_color(span, style->color),
                                 effects, span->effects_len, along, false));
        }
        pen += width;
    }
    return true;
}

static bool ui_emit_text(fx_ui *ui, uint32_t index, fx_ui_box box) {
    uint32_t r = ui->nodes.items[index].run;
    if (r == UI_NONE || !ui->has_measurer) return true;
    const ui_run *run = &ui->runs.items[r];
    if (ui_invisible(run->style.color)) return true;
    float line_height = ui_line_height(&ui->measurer, &run->style);
    const char *content = ui->strings.items + run->start;
    const ui_span *spans = ui->spans.items + run->spans_start;
    for (uint32_t i = 0; i < run->lines_len; i++) {
        const ui_line *line = &ui->lines.items[run->lines_start + i];
        if (line->len == 0 && !line->has_ellipsis) continue;
        float x = box.x + ui_lead_x(box.width - line->width, run->style.alignment), y = box.y + line_height * (float)i;
        if (run->spans_len == 0)
            UI_TRY(ui_emit_piece(ui, index, &run->style, content + line->start, line->len,
                                 ui_box(x, y, line->has_ellipsis ? line->ellipsis_at : line->width, line_height), run->style.color, NULL, 0, 0,
                                 false));
        else
            UI_TRY(ui_emit_spanned(ui, index, &run->style, content, line->start, line->start + line->len, spans, run->spans_len, x, y,
                                   line_height, run->along));
        if (!line->has_ellipsis) continue;
        fx_ui_color ink = run->style.color;
        uint32_t left_out = line->start + line->len;
        for (uint32_t k = 0; k < run->spans_len; k++)
            if (spans[k].start <= left_out && left_out < spans[k].end) ink = ui_span_color(&spans[k], run->style.color);
        UI_TRY(ui_emit_piece(ui, index, &run->style, UI_ELLIPSIS, 3, ui_box(x + line->ellipsis_at, y, line->width - line->ellipsis_at, line_height),
                             ink, NULL, 0, 0, false));
    }
    return true;
}

/* ---- Scroll bars ---------------------------------------------------------- */

typedef struct ui_bar_shape { fx_ui_box track, thumb; float max_scroll, thumb_travel; } ui_bar_shape;

static bool ui_bar_shape_of(fx_ui_box box, float content, float scrolled, const ui_bar_config *config, bool vertical, ui_bar_shape *out) {
    float viewport = vertical ? box.height : box.width, max_scroll = ui_max(0, content - viewport);
    if (viewport <= 0 || max_scroll <= 0) return false;
    float thickness = ui_max(1, config->width), track = viewport;
    float share = track * (viewport / ui_max(content, viewport));
    float thumb = ui_min(track, ui_max(share, ui_max(1, config->min_thumb_size))), travel = ui_max(0, track - thumb);
    float offset = travel <= 0 ? 0 : (ui_clamp(scrolled, 0, max_scroll) / max_scroll) * travel;
    if (vertical) {
        *out = (ui_bar_shape){ ui_box(box.x + box.width - thickness, box.y, thickness, track),
                               ui_box(box.x + box.width - thickness, box.y + offset, thickness, thumb), max_scroll, travel };
    } else {
        *out = (ui_bar_shape){ ui_box(box.x, box.y + box.height - thickness, track, thickness),
                               ui_box(box.x + offset, box.y + box.height - thickness, thumb, thickness), max_scroll, travel };
    }
    return true;
}

static float ui_visibility(const ui_bar_config *config, float idle) {
    if (!config->hides) return 1;
    float hide = config->hide_after;
    if (idle <= hide) return 1;
    return ui_clamp(1 - (idle - hide) / (hide * 0.25f), 0, 1);
}

static fx_ui_color ui_faded(fx_ui_color base, float alpha) {
    base.a = ui_clamp(base.a * alpha, 0, 1);
    return base;
}

static bool ui_emit_bar(fx_ui *ui, uint32_t index, const ui_bar_config *config, float alpha, const ui_bar_shape *bar, bool vertical, bool field) {
    fx_ui_corners radius = FX_UI_RADIUS(config->corner_radius);
    if (config->has_track) {
        fx_ui_command *c = ui_command_for(ui, index, FX_UI_COMMAND_RECTANGLE, bar->track);
        UI_TRY(c);
        c->as.rectangle = (fx_ui_rectangle_command){ ui_inked(ui, ui_faded(config->track_color, alpha)), false, { UI_CLEAR, 0 },
                                                     ui_clamp_corners(radius, bar->track.width, bar->track.height) };
    }
    fx_ui_command *c = ui_command_for(ui, index, FX_UI_COMMAND_RECTANGLE, bar->thumb);
    UI_TRY(c);
    c->as.rectangle = (fx_ui_rectangle_command){ ui_inked(ui, ui_faded(config->thumb_color, alpha)), false, { UI_CLEAR, 0 },
                                                 ui_clamp_corners(radius, bar->thumb.width, bar->thumb.height) };
    ui_bar *kept = ui_more(ui->bars);
    UI_TRY(kept);
    *kept = (ui_bar){ ui->nodes.items[index].id, field, vertical, bar->thumb, bar->max_scroll, bar->thumb_travel };
    return true;
}

/* How far an element's children reach from its padded corner. */
static fx_ui_size ui_content_of(const fx_ui *ui, const ui_node *e) {
    float origin_x = e->box.x + (float)e->padding.left, origin_y = e->box.y + (float)e->padding.top;
    fx_ui_size content = { 0, 0 };
    const uint32_t *children = ui_children(ui, e);
    for (uint32_t k = 0; k < e->children_length; k++) {
        const ui_node *c = &ui->nodes.items[children[k]];
        content.width = ui_max(content.width, ui_right(c->box) + e->offset.x - origin_x);
        content.height = ui_max(content.height, ui_bottom(c->box) + e->offset.y - origin_y);
    }
    return content;
}

static bool ui_emit_scrollbars(fx_ui *ui, uint32_t index, fx_ui_box box) {
    const ui_look *l = &ui->looks.items[index];
    const ui_node *e = &ui->nodes.items[index];
    if (!l->has_bar || !ui_scrolls(e) || ui_box_empty(box)) return true;
    const ui_scroll_state *s = ui_scroll_find(ui, e->id);
    float alpha = ui_visibility(&l->bar, s ? s->idle : 0);
    if (alpha <= 0) return true;
    fx_ui_size content = ui_content_of(ui, e);
    ui_bar_shape bar;
    if (e->scroll_y && ui_bar_shape_of(box, content.height + ui_pad_y(e->padding), e->offset.y, &l->bar, true, &bar))
        UI_TRY(ui_emit_bar(ui, index, &l->bar, alpha, &bar, true, false));
    if (e->scroll_x && ui_bar_shape_of(box, content.width + ui_pad_x(e->padding), e->offset.x, &l->bar, false, &bar))
        UI_TRY(ui_emit_bar(ui, index, &l->bar, alpha, &bar, false, false));
    return true;
}

/* ---- A text field --------------------------------------------------------- */

static fx_ui_box ui_drawn_box(const fx_ui_transform *motion, fx_ui_box box) {
    if (ui_is_identity(motion)) return box;
    fx_math_vec2 corners[4] = { { box.x, box.y }, { ui_right(box), box.y }, { box.x, ui_bottom(box) }, { ui_right(box), ui_bottom(box) } };
    fx_math_vec2 low = ui_apply(motion, corners[0]), high = low;
    for (int k = 1; k < 4; k++) {
        fx_math_vec2 p = ui_apply(motion, corners[k]);
        low = (fx_math_vec2){ ui_min(low.x, p.x), ui_min(low.y, p.y) };
        high = (fx_math_vec2){ ui_max(high.x, p.x), ui_max(high.y, p.y) };
    }
    return ui_box(low.x, low.y, high.x - low.x, high.y - low.y);
}

static size_t ui_display_offset(const char *shown, size_t shown_len, const char *text, size_t upto) {
    return ui_offset_of_character(shown, shown_len, ui_characters(text, upto));
}

static bool ui_emit_field(fx_ui *ui, uint32_t index, fx_ui_box box) {
    const ui_look *l = &ui->looks.items[index];
    if (l->field == UI_NONE || !ui->has_measurer) return true;
    const ui_node *e = &ui->nodes.items[index];
    ui_edit *edit = ui_edit_find(ui, e->id);
    if (!edit || ui_box_empty(box)) return true;
    const ui_field_config *config = &ui->fields.items[l->field];
    const ui_measurer *m = &ui->measurer;
    fx_ui_padding padding = e->padding;
    fx_ui_box inner = ui_box(box.x + (float)padding.left, box.y + (float)padding.top, ui_max(0, box.width - ui_pad_x(padding)),
                             ui_max(0, box.height - ui_pad_y(padding)));
    size_t edit_len;
    const char *edit_text = ui_edit_shown(edit, &edit_len);
    bool blank = edit_len == 0;
    const char *shown = ui->strings.items + l->shown_start;
    size_t shown_len = l->shown_len;
    ui_style typed = ui_field_style(config), style = typed;
    if (blank) style.color = config->placeholder_color;
    float step = ui_line_height(m, &typed);
    ui->field_lines.len = 0;
    UI_TRY(ui_wrap_field(&ui->field_lines, shown, shown_len, inner.width, config->multiline, &style, m));
    const ui_visual_line *lines = ui->field_lines.items;
    size_t line_count = ui->field_lines.len;
    if (ui->has_pending_click && ui->pending_click.element == e->id) {
        ui_pending_click click = ui->pending_click;
        ui->has_pending_click = false;
        float down = click.at.y - inner.y + edit->scroll.y;
        size_t row = step > 0 ? (size_t)ui_max(0, floorf(down / step)) : 0;
        if (row >= line_count) row = line_count - 1;
        const ui_visual_line *line = &lines[row];
        ui->field_boundaries.len = 0;
        float *zero = ui_more(ui->field_boundaries);
        UI_TRY(zero);
        *zero = 0;
        const char *run = shown + line->start;
        size_t run_len = line->end - line->start;
        for (size_t i = 0; i < run_len;) {
            i = ui_next(run, run_len, i);
            float *x = ui_more(ui->field_boundaries);
            UI_TRY(x);
            *x = ui_measure(m, run, i, &style).width;
        }
        size_t column = ui_nearest_boundary(click.at.x - inner.x + edit->scroll.x, ui->field_boundaries.items, ui->field_boundaries.len);
        size_t offset = blank ? 0 : ui_offset_of_character(edit->text.items, edit->text.len, ui_characters(shown, line->start) + column);
        if (click.word) ui_edit_select_word_at(edit, offset);
        else ui_edit_click_to(edit, offset, click.select);
        edit_text = ui_edit_shown(edit, &edit_len);
    }
    size_t cursor_display = blank ? 0 : ui_display_offset(shown, shown_len, edit_text, edit->cursor);
    ui_spot spot = ui_locate(lines, line_count, cursor_display);
    float cursor_x = ui_measure(m, shown + lines[spot.line].start, spot.at - lines[spot.line].start, &style).width;
    bool has_keyboard = ui->focus != 0 && ui->focus == e->id;
    if (has_keyboard) {
        ui_edit_reveal_x(edit, cursor_x, inner.width);
        if (config->multiline) ui_edit_reveal_y(edit, spot.line, step, inner.height);
        else edit->scroll.y = 0;
    }
    UI_TRY(ui_emit_scissor(ui, FX_UI_COMMAND_SCISSOR_START, box));
    float origin_x = inner.x - edit->scroll.x, origin_y = inner.y - edit->scroll.y;
    size_t sel_start, sel_end;
    bool highlight = !blank && ui_edit_selection(edit, &sel_start, &sel_end);
    if (highlight) {
        sel_start = ui_display_offset(shown, shown_len, edit_text, sel_start);
        sel_end = ui_display_offset(shown, shown_len, edit_text, sel_end);
    }
    bool spanned = config->markup && !blank && !config->password && edit->spans.len > 0;
    float widest = 0;
    for (size_t row = 0; row < line_count; row++) {
        const ui_visual_line *line = &lines[row];
        float line_y = origin_y + step * (float)row;
        if (highlight) {
            size_t from = line->start > sel_start ? line->start : sel_start, to = line->end < sel_end ? line->end : sel_end;
            if (from < to) {
                float left = ui_measure(m, shown + line->start, from - line->start, &style).width;
                float right = ui_measure(m, shown + line->start, to - line->start, &style).width;
                fx_ui_command *c = ui_command_for(ui, index, FX_UI_COMMAND_RECTANGLE, ui_box(origin_x + left, line_y, right - left, step));
                UI_TRY(c);
                c->as.rectangle = (fx_ui_rectangle_command){ ui_inked(ui, config->selection_color), false, { UI_CLEAR, 0 }, { 0, 0, 0, 0 } };
            }
        }
        size_t run_len = line->end - line->start;
        if (run_len == 0) continue;
        float width = ui_measure(m, shown + line->start, run_len, &style).width;
        widest = ui_max(widest, width);
        if (!spanned)
            UI_TRY(ui_emit_piece(ui, index, &style, shown + line->start, run_len, ui_box(origin_x, line_y, width, step), style.color, NULL, 0, 0, false));
        else
            UI_TRY(ui_emit_spanned(ui, index, &style, shown, line->start, line->end, edit->spans.items, edit->spans.len, origin_x, line_y, step, 0));
    }
    fx_ui_box cursor_box = ui_box(origin_x + cursor_x, origin_y + step * (float)spot.line, 2, step);
    if (has_keyboard) ui->has_caret = true, ui->caret_id = e->id, ui->caret_box = ui_drawn_box(&ui->stamp, cursor_box);
    if (has_keyboard && ui_edit_cursor_visible(edit)) {
        fx_ui_command *c = ui_command_for(ui, index, FX_UI_COMMAND_RECTANGLE, cursor_box);
        UI_TRY(c);
        c->as.rectangle = (fx_ui_rectangle_command){ ui_inked(ui, config->cursor_color), false, { UI_CLEAR, 0 }, { 0, 0, 0, 0 } };
    }
    UI_TRY(ui_emit_scissor(ui, FX_UI_COMMAND_SCISSOR_END, box));
    if (config->has_scrollbar) {
        float alpha = ui_visibility(&config->scrollbar, edit->idle);
        if (alpha > 0) {
            ui_bar_shape bar;
            if (config->multiline && ui_bar_shape_of(box, step * (float)line_count + ui_pad_y(padding), edit->scroll.y, &config->scrollbar, true, &bar))
                UI_TRY(ui_emit_bar(ui, index, &config->scrollbar, alpha, &bar, true, true));
            if (ui_bar_shape_of(box, widest + ui_pad_x(padding), edit->scroll.x, &config->scrollbar, false, &bar))
                UI_TRY(ui_emit_bar(ui, index, &config->scrollbar, alpha, &bar, false, true));
        }
    }
    return true;
}

/* ---- Placing -------------------------------------------------------------- */

static fx_ui_transform ui_rotation_motion(const fx_ui_rotation *r, fx_ui_box box) {
    return ui_about((fx_math_vec2){ box.x + box.width * r->pivot.x, box.y + box.height * r->pivot.y }, r->radians, r->flip_x, r->flip_y);
}
static inline bool ui_rotation_none(const fx_ui_rotation *r) { return r->radians == 0 && !r->flip_x && !r->flip_y; }

/* The motion an element and what is in it are drawn with. */
static fx_ui_transform ui_turn_of(const fx_ui *ui, uint32_t index, fx_ui_transform inherited) {
    const ui_look *l = &ui->looks.items[index];
    if (!l->has_scale && !l->has_rotate) return inherited;
    fx_ui_box box = ui->nodes.items[index].box;
    fx_ui_transform own = FX_UI_IDENTITY;
    if (l->has_scale && l->scale.factor != 1) {
        float f = l->scale.factor, px = box.x + box.width * l->scale.pivot.x, py = box.y + box.height * l->scale.pivot.y;
        own = (fx_ui_transform){ { f, 0 }, { 0, f }, { px - f * px, py - f * py } };
    }
    if (l->has_rotate && !ui_rotation_none(&l->rotate)) own = ui_then(own, ui_rotation_motion(&l->rotate, box));
    if (ui_is_identity(&own)) return inherited;
    return ui_then(own, inherited);
}

/* The motion its own box is drawn with. */
static fx_ui_transform ui_own_turn_of(const fx_ui *ui, uint32_t index, fx_ui_transform inherited) {
    const ui_look *l = &ui->looks.items[index];
    if (!l->has_rotate_shape || ui_rotation_none(&l->rotate_shape)) return inherited;
    return ui_then(ui_rotation_motion(&l->rotate_shape, ui->nodes.items[index].box), inherited);
}

static inline fx_ui_color ui_own_ink(const ui_look *l) {
    fx_ui_color own = l->tint;
    own.a *= l->opacity;
    return own;
}

static inline float ui_lead_of(const ui_node *e, bool x) {
    return x ? (float)e->padding.left - e->offset.x : (float)e->padding.top - e->offset.y;
}

static fx_math_vec2 ui_start_offset(const fx_ui *ui, const ui_node *e) {
    bool along_x = e->direction == FX_UI_LEFT_TO_RIGHT;
    fx_math_vec2 offset = { (float)e->padding.left - e->offset.x, (float)e->padding.top - e->offset.y };
    if (e->children_length == 0) return offset;
    float content = e->children_length > 1 ? (float)((e->children_length - 1) * (uint32_t)e->gap) : 0;
    const uint32_t *children = ui_children(ui, e);
    for (uint32_t k = 0; k < e->children_length; k++) content += ui_dim_on(&ui->nodes.items[children[k]], along_x);
    float room = ui_max(0, ui_dim_on(e, along_x) - ui_pad_on(e->padding, along_x) - content);
    if (along_x) offset.x += ui_lead_x(room, e->align_x);
    else offset.y += ui_lead_y(room, e->align_y);
    return offset;
}

/* An element placed, with its motion and ink, and its fill and text drawn. */
static bool ui_place(fx_ui *ui, uint32_t index, fx_math_vec2 at, fx_ui_transform motion_above, fx_ui_color ink_above, ui_frame *frame) {
    ui_node *n = &ui->nodes.items[index];
    ui_look *l = &ui->looks.items[index];
    n->box = ui_box(at.x, at.y, n->dim.width, n->dim.height);
    l->paint = ui->painted++;
    fx_ui_transform motion = ui_turn_of(ui, index, motion_above);
    l->motion = motion;
    ui->stamp = ui_own_turn_of(ui, index, motion);
    fx_ui_color ink = ui_times(ink_above, ui_own_ink(l));
    l->ink = ink;
    ui->ink = ink;
    *frame = (ui_frame){ index, 0, 0, at, ui_start_offset(ui, n), motion, ink, { 0, 0, 0 }, ui_lead_of(n, n->direction != FX_UI_LEFT_TO_RIGHT) };
    UI_TRY(ui_emit_background(ui, index, n->box));
    UI_TRY(ui_emit_text(ui, index, n->box));
    UI_TRY(ui_emit_field(ui, index, n->box));
    if (ui_clips(n)) UI_TRY(ui_emit_scissor(ui, FX_UI_COMMAND_SCISSOR_START, n->box));
    return true;
}

static bool ui_position_and_emit(fx_ui *ui, uint32_t root, fx_math_vec2 at, fx_ui_transform motion, fx_ui_color ink) {
    ui->walk.len = 0;
    UI_TRY(ui_reserve(ui->walk, 1));
    UI_TRY(ui_place(ui, root, at, motion, ink, &ui->walk.items[ui->walk.len++]));
    while (ui->walk.len > 0) {
        ui_frame *frame = &ui->walk.items[ui->walk.len - 1];
        const ui_node *e = &ui->nodes.items[frame->element];
        const uint32_t *children = ui_children(ui, e);
        if (frame->placed >= e->children_length) {
            uint32_t done = frame->element;
            if (ui_clips(e)) UI_TRY(ui_emit_scissor(ui, FX_UI_COMMAND_SCISSOR_END, e->box));
            ui->stamp = ui_own_turn_of(ui, done, frame->motion);
            ui->ink = frame->ink;
            ui->walk.len--;
            UI_TRY(ui_emit_border(ui, done, ui->nodes.items[done].box));
            UI_TRY(ui_emit_scrollbars(ui, done, ui->nodes.items[done].box));
            continue;
        }
        bool along_x = e->direction == FX_UI_LEFT_TO_RIGHT;
        float inner = ui_max(0, ui_dim_on(e, along_x) - ui_pad_on(e->padding, along_x));
        if (e->wrap && frame->line_placed >= frame->line.count) {
            bool started = frame->placed > 0;
            ui_wrap_line line = ui_wrap_line_of(ui, e, frame->placed, along_x, inner);
            float across = frame->line_cross_at;
            if (started) across += frame->line.cross + (float)e->wrap_gap;
            float lead = ui_lead_of(e, along_x) + (along_x ? ui_lead_x(inner - line.main, e->align_x) : ui_lead_y(inner - line.main, e->align_y));
            frame->line = line;
            frame->line_placed = 0;
            frame->line_cross_at = across;
            frame->next_child = along_x ? (fx_math_vec2){ lead, across } : (fx_math_vec2){ across, lead };
        }
        uint32_t child_index = children[frame->placed];
        const ui_node *child = &ui->nodes.items[child_index];
        float cross_room = ui_max(0, (e->wrap ? frame->line.cross : ui_dim_on(e, !along_x) - ui_pad_on(e->padding, !along_x)) - ui_dim_on(child, !along_x));
        float cross = along_x ? ui_lead_y(cross_room, e->align_y) : ui_lead_x(cross_room, e->align_x);
        float x = frame->position.x + frame->next_child.x + (along_x ? 0 : cross);
        float y = frame->position.y + frame->next_child.y + (along_x ? cross : 0);
        bool last_here = e->wrap ? frame->line_placed + 1 >= frame->line.count : frame->placed + 1 >= e->children_length;
        float step = ui_dim_on(child, along_x) + (last_here ? 0 : (float)e->gap);
        if (along_x) frame->next_child.x += step;
        else frame->next_child.y += step;
        frame->placed++;
        frame->line_placed++;
        if (ui->walk.len >= FX_UI_MAX_DEPTH) {
            ui_remember(ui, FX_UI_TOO_DEEP);
            return false;
        }
        fx_ui_transform motion_here = frame->motion;
        fx_ui_color ink_here = frame->ink;
        UI_TRY(ui_reserve(ui->walk, 1));
        UI_TRY(ui_place(ui, child_index, (fx_math_vec2){ x, y }, motion_here, ink_here, &ui->walk.items[ui->walk.len++]));
    }
    return true;
}

/* ---- Floating elements placed --------------------------------------------- */

static fx_ui_box ui_surface_box(const fx_ui *ui) { return ui_box(0, 0, ui->surface.width, ui->surface.height); }

/* What of an element shows through every clip and float above it. */
static fx_ui_box ui_shown_inside(const fx_ui *ui, uint32_t index) {
    fx_ui_box shown = ui_surface_box(ui);
    for (uint32_t at = index;;) {
        const ui_node *n = &ui->nodes.items[at];
        const ui_look *l = &ui->looks.items[at];
        if (ui_clips(n)) shown = ui_intersect(shown, n->box);
        if (l->floating != UI_NONE) {
            if (l->has_float_visible) shown = ui_intersect(shown, l->float_visible);
            return shown;
        }
        if (at == 0) return shown;
        at = n->parent;
    }
}

static uint32_t ui_carrying_float(const fx_ui *ui, uint32_t element) {
    for (uint32_t at = element;;) {
        if (ui->looks.items[at].floating != UI_NONE) return at;
        if (at == 0) return UI_NONE;
        at = ui->nodes.items[at].parent;
    }
}

static bool ui_place_floats(fx_ui *ui) {
    for (uint32_t at = 0; at < ui->floats.len; at++) {
        ui_float *f = &ui->floats.items[at];
        int16_t own = ui->floatings.items[ui->looks.items[f->element].floating].z_index;
        f->order = own;
        uint32_t target = ui_float_target(ui, f);
        if (target == UI_NONE) continue;
        uint32_t carrier = ui_carrying_float(ui, target);
        if (carrier == UI_NONE) continue;
        for (uint32_t k = 0; k < at; k++)
            if (ui->floats.items[k].element == carrier) {
                f->order = own > ui->floats.items[k].order ? own : ui->floats.items[k].order;
                break;
            }
    }
    /* A stable insertion sort by order, as the Zig library's. */
    for (uint32_t i = 1; i < ui->floats.len; i++) {
        ui_float moving = ui->floats.items[i];
        uint32_t j = i;
        for (; j > 0 && moving.order < ui->floats.items[j - 1].order; j--) ui->floats.items[j] = ui->floats.items[j - 1];
        ui->floats.items[j] = moving;
    }
    for (uint32_t k = 0; k < ui->floats.len; k++) {
        ui_float f = ui->floats.items[k];
        ui_look *l = &ui->looks.items[f.element];
        const ui_floating *config = &ui->floatings.items[l->floating];
        uint32_t target = ui_float_target(ui, &f);
        fx_ui_box against = target != UI_NONE ? ui->nodes.items[target].box : ui_safe_box(ui);
        fx_ui_size size = ui->nodes.items[f.element].dim;
        fx_math_vec2 at;
        if (config->has_fractions) {
            const fx_ui_fractions *fr = &config->fractions;
            at = (fx_math_vec2){ against.x + against.width * fr->target_x - size.width * fr->element_x + config->offset.x,
                                 against.y + against.height * fr->target_y - size.height * fr->element_y + config->offset.y };
        } else {
            at = (fx_math_vec2){ against.x + ui_lead_x(against.width, config->anchor.parent_x) - ui_lead_x(size.width, config->anchor.element_x) + config->offset.x,
                                 against.y + ui_lead_y(against.height, config->anchor.parent_y) - ui_lead_y(size.height, config->anchor.element_y) + config->offset.y };
        }
        if (config->keep_on_screen) {
            fx_ui_box safe = ui_safe_box(ui);
            at.x = ui_clamp(at.x, safe.x, ui_max(safe.x, safe.x + safe.width - size.width));
            at.y = ui_clamp(at.y, safe.y, ui_max(safe.y, safe.y + safe.height - size.height));
        }
        bool cut = config->clip != FX_UI_CUT_NONE;
        fx_ui_box box = { 0 };
        if (config->clip == FX_UI_CUT_TARGET) box = target != UI_NONE ? ui_intersect(against, ui_shown_inside(ui, target)) : against;
        else if (config->clip == FX_UI_CUT_LIKE_CHILDREN) box = target != UI_NONE ? ui_shown_inside(ui, target) : ui_surface_box(ui);
        l->has_float_visible = cut;
        l->float_visible = box;
        if (cut) UI_TRY(ui_emit_scissor(ui, FX_UI_COMMAND_SCISSOR_START, box));
        bool inherit = config->attach == FX_UI_ATTACH_PARENT && target != UI_NONE;
        UI_TRY(ui_position_and_emit(ui, f.element, at, inherit ? ui->looks.items[target].motion : FX_UI_IDENTITY,
                                    inherit ? ui->looks.items[target].ink : UI_WHITE));
        if (cut) UI_TRY(ui_emit_scissor(ui, FX_UI_COMMAND_SCISSOR_END, box));
    }
    return true;
}

/* ---- After placing -------------------------------------------------------- */

static void ui_rebuild_index(ui_map *map, uint32_t count, const void *items, size_t stride) {
    ui_map_clear(map);
    for (uint32_t i = 0; i < count; i++) ui_map_put(map, *(const uint32_t *)((const char *)items + i * stride), i);
}

static bool ui_measure_scroll(fx_ui *ui) {
    for (uint32_t i = 0; i < ui->nodes.len; i++) {
        const ui_node *e = &ui->nodes.items[i];
        if (!ui_scrolls(e)) continue;
        ui_scroll_state *s = ui_scroll_find(ui, e->id);
        if (!s) {
            UI_TRY(ui_reserve(ui->scrolls, 1) && ui_map_put(&ui->scroll_index, e->id, ui->scrolls.len));
            s = &ui->scrolls.items[ui->scrolls.len++];
            *s = (ui_scroll_state){ .id = e->id };
        }
        s->content = ui_content_of(ui, e);
        s->viewport = (fx_ui_size){ ui_max(0, e->box.width - ui_pad_x(e->padding)), ui_max(0, e->box.height - ui_pad_y(e->padding)) };
        s->scroll_x = e->scroll_x, s->scroll_y = e->scroll_y;
        s->no_drag_scroll = ui->looks.items[i].no_drag_scroll;
        s->live = true;
        s->position = ui_scroll_clamped(s);
    }
    /* Every element gone this frame forgotten, where the Zig library let go
     * of at most 64 a frame. */
    uint32_t kept = 0;
    for (uint32_t i = 0; i < ui->scrolls.len; i++)
        if (ui->scrolls.items[i].live) ui->scrolls.items[kept++] = ui->scrolls.items[i];
    if (kept != ui->scrolls.len) {
        ui->scrolls.len = kept;
        ui_rebuild_index(&ui->scroll_index, kept, ui->scrolls.items, sizeof(ui_scroll_state));
    }
    return true;
}

static void ui_sweep_fields(fx_ui *ui) {
    uint32_t kept = 0;
    for (uint32_t i = 0; i < ui->edits.len; i++) {
        ui_edit *e = ui->edits.items[i];
        if (e->active) e->idle = 0;
        e->active = false;
        if (e->live) ui->edits.items[kept++] = e;
        else ui_edit_free(e), free(e);
    }
    if (kept != ui->edits.len) {
        ui->edits.len = kept;
        ui_map_clear(&ui->edit_index);
        for (uint32_t i = 0; i < kept; i++) ui_map_put(&ui->edit_index, ui->edits.items[i]->id, i);
    }
}

static ui_reach ui_reach_of(fx_ui_box b) { return (ui_reach){ b.x, b.y, ui_right(b), ui_bottom(b) }; }

static bool ui_meets(ui_reach r, fx_ui_box b) { return b.x < r.right && r.left < ui_right(b) && b.y < r.bottom && r.top < ui_bottom(b); }

static ui_reach ui_through(ui_reach self, const ui_node *n) {
    if (!ui_clips(n)) return self;
    ui_reach out = self;
    if (n->clip_x) out.left = ui_max(out.left, n->box.x), out.right = ui_min(out.right, ui_right(n->box));
    if (n->clip_y) out.top = ui_max(out.top, n->box.y), out.bottom = ui_min(out.bottom, ui_bottom(n->box));
    if (ui_scrolls(n)) {
        if (!ui_meets(self, n->box)) return (ui_reach){ UI_INF, UI_INF, -UI_INF, -UI_INF };
        if (n->scroll_x) out.left = -UI_INF, out.right = UI_INF;
        if (n->scroll_y) out.top = -UI_INF, out.bottom = UI_INF;
    }
    return out;
}

static bool ui_record_hits(fx_ui *ui) {
    uint32_t count = ui->nodes.len;
    ui->hits.len = ui->hit_visible.len = 0;
    UI_TRY(ui_reserve(ui->hits, count) && ui_reserve(ui->hit_visible, count));
    ui_map_clear(&ui->hit_index);
    ui_map_clear(&ui->listener_index);
    ui_map_clear(&ui->pointer_listeners);
    for (uint32_t k = 0; k < ui->listeners.len; k++) {
        const ui_listener *listener = &ui->listeners.items[k];
        if (ui_map_find(&ui->listener_index, listener->id) == UI_NONE) UI_TRY(ui_map_put(&ui->listener_index, listener->id, k));
        if (listener->on[0].call || listener->on[1].call || listener->on[2].call) UI_TRY(ui_map_put(&ui->pointer_listeners, listener->id, k));
    }
    fx_ui_box surface = ui_surface_box(ui);
    for (uint32_t i = 0; i < count; i++) {
        const ui_node *n = &ui->nodes.items[i];
        const ui_look *l = &ui->looks.items[i];
        uint32_t parent = n->parent;
        fx_ui_box visible;
        ui_reach reach;
        if (i == 0) visible = n->box, reach = ui_reach_of(n->box);
        else if (l->has_float_visible) visible = l->float_visible, reach = ui_reach_of(l->float_visible);
        else if (l->floating != UI_NONE) visible = surface, reach = ui_reach_of(surface);
        else {
            const ui_node *p = &ui->nodes.items[parent];
            visible = ui_clips(p) ? ui_intersect(ui->hits.items[parent].visible, p->box) : ui->hits.items[parent].visible;
            reach = ui_through(ui->hits.items[parent].reach, p);
        }
        const ui_field_config *field = l->field != UI_NONE ? &ui->fields.items[l->field] : NULL;
        bool solid = ui_map_find(&ui->pointer_listeners, n->id) != UI_NONE || !ui_invisible(l->background) || l->has_image ||
                     (!ui_invisible(l->border.color) && (l->border.width.left | l->border.width.right | l->border.width.top | l->border.width.bottom)) ||
                     field || l->capture || ui_scrolls(n);
        ui_hit *h = &ui->hits.items[ui->hits.len++];
        *h = (ui_hit){ n->id, l->paint, parent, n->box, visible, l->motion, l->floating != UI_NONE, l->capture, l->passthrough,
                       l->preserve_focus, field != NULL, field && field->drag_select, solid, l->has_focus, ui_is_identity(&l->motion),
                       l->cursor, l->focus, reach };
        /* The pointer's search reads this alone; a pass-through element
         * shows it nowhere. */
        ui->hit_visible.items[ui->hit_visible.len++] = l->passthrough ? ui_box(UI_INF, UI_INF, 0, 0) : visible;
        if (ui_map_find(&ui->hit_index, n->id) == UI_NONE) UI_TRY(ui_map_put(&ui->hit_index, n->id, i));
    }
    return true;
}

static void ui_tell(fx_ui *ui, uint32_t id, int what, bool on_target) {
    uint32_t at = ui_map_find(&ui->listener_index, id);
    if (at == UI_NONE) return;
    fx_ui_callback callback = ui->listeners.items[at].on[what];
    if (!callback.call) return;
    fx_ui_event event = { id, ui->pointer, on_target };
    callback.call(callback.context, &event);
}

enum { UI_HOVER, UI_PRESS, UI_RELEASE, UI_FOCUS, UI_UNFOCUS };

static bool ui_is_over(const fx_ui *ui, uint32_t id) {
    for (uint32_t k = 0; k < ui->over.len; k++)
        if (ui->over.items[k] == id) return true;
    return false;
}

static void ui_notify(fx_ui *ui) {
    if (ui->listeners.len == 0) {
        ui->focus_reported = ui->focus;
        return;
    }
    if (ui->focus != ui->focus_reported) {
        uint32_t left = ui->focus_reported, taken = ui->focus;
        ui->focus_reported = taken;
        if (left) ui_tell(ui, left, UI_UNFOCUS, false);
        if (taken) ui_tell(ui, taken, UI_FOCUS, false);
    }
    for (uint32_t k = 0; k < ui->over.len; k++) ui_tell(ui, ui->over.items[k], UI_HOVER, false);
    if (ui->pointer.state == FX_UI_PRESSED_THIS_FRAME)
        for (uint32_t k = 0; k < ui->held.len; k++) ui_tell(ui, ui->held.items[k], UI_PRESS, false);
    if (ui->pointer.state == FX_UI_RELEASED_THIS_FRAME)
        for (uint32_t k = 0; k < ui->held.len; k++) ui_tell(ui, ui->held.items[k], UI_RELEASE, ui_is_over(ui, ui->held.items[k]));
    if (ui->activated) {
        if (ui->activation == FX_UI_PRESSED_THIS_FRAME) ui_tell(ui, ui->activated, UI_PRESS, false);
        if (ui->activation == FX_UI_RELEASED_THIS_FRAME) ui_tell(ui, ui->activated, UI_RELEASE, ui->focus == ui->activated);
    }
}

static bool ui_solve(fx_ui *ui) {
    for (uint32_t i = 0; i < ui->nodes.len; i++)
        if (ui->nodes.items[i].width.kind == FX_UI_RATIO_KIND && ui->nodes.items[i].height.kind == FX_UI_RATIO_KIND) {
            ui_remember(ui, FX_UI_RATIO_ON_BOTH_AXES);
            return false;
        }
    ui_map_clear(&ui->element_index);
    fx_ui_box safe = ui_safe_box(ui);
    ui->nodes.items[0].dim = (fx_ui_size){ safe.width, safe.height };
    UI_TRY(ui_size_along(ui, true, 0) && ui_size_floats(ui, true));
    ui_resolve_ratios(ui, true);
    UI_TRY(ui_wrap_text(ui));
    ui_propagate_heights(ui);
    UI_TRY(ui_size_along(ui, false, 0) && ui_size_floats(ui, false));
    ui_resolve_ratios(ui, false);
    UI_TRY(ui_apply_slot_fit(ui));
    ui->painted = 0;
    ui->bars.len = 0;
    UI_TRY(ui_position_and_emit(ui, 0, (fx_math_vec2){ safe.x, safe.y }, FX_UI_IDENTITY, UI_WHITE));
    UI_TRY(ui_place_floats(ui) && ui_measure_scroll(ui) && ui_record_hits(ui));
    ui_sweep_fields(ui);
    ui_notify(ui);
    return true;
}

FX_UI_API int fx_ui_end(fx_ui *ui, const fx_ui_command **commands, size_t *count) {
    ui->has_caret = false;
    ui->escape = false;
    *commands = ui->output.items;
    *count = 0;
    int status = ui->deferred;
    ui->deferred = FX_UI_OK;
    if (status != FX_UI_OK) return status;
    if (ui->open.len != 0) return FX_UI_ELEMENT_LEFT_OPEN;
    if (ui->nodes.len > 0 && !ui_solve(ui)) {
        status = ui->deferred != FX_UI_OK ? ui->deferred : FX_UI_OUT_OF_MEMORY;
        ui->deferred = FX_UI_OK;
        return status;
    }
    *commands = ui->output.items;
    *count = ui->output.len;
    return FX_UI_OK;
}
