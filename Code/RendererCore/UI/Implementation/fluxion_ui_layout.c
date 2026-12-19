/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Declaring a frame and laying it out: open and close fit each element to
 * its children; at the end each axis is grown and shrunk from the root
 * down, text wrapped, and everything placed and drawn. */

#include "fluxion_ui_internal.h"

#define UI_ID_SEED 0xF1D00000001ull
#define UI_UNNAMED_SEED 0xF1D00000002ull

FX_UI_API fx_ui *fx_ui_create(void) {
    fx_ui *ui = calloc(1, sizeof *ui);
    if (!ui) return NULL;
    ui->repeat_delay = 0.35f;
    ui->repeat_interval = 0.08f;
    ui->held_way = ui->stepped_way = FX_UI_NO_WAY;
    ui->scale = 1;
    ui->stamp = FX_UI_IDENTITY;
    ui->ink = UI_WHITE;
    if (!(ui->kit = kit_create())) return free(ui), NULL;
    return ui;
}

FX_UI_API void fx_ui_destroy(fx_ui *ui) {
    if (!ui) return;
    for (uint32_t i = 0; i < ui->edits.len; i++) ui_edit_free(ui->edits.items[i]), free(ui->edits.items[i]);
    ui_free(ui->nodes), ui_free(ui->looks), ui_free(ui->children), ui_free(ui->pending), ui_free(ui->queue);
    ui_free(ui->resizable), ui_free(ui->over), ui_free(ui->within), ui_free(ui->held), ui_free(ui->paint_order);
    ui_free(ui->open), ui_free(ui->output), ui_free(ui->hits), ui_free(ui->hit_visible), ui_free(ui->floats);
    ui_free(ui->floatings), ui_free(ui->fields), ui_free(ui->listeners), ui_free(ui->edits), ui_free(ui->clipboard);
    ui_free(ui->field_lines), ui_free(ui->field_boundaries), ui_free(ui->bars), ui_free(ui->scrolls), ui_free(ui->runs);
    ui_free(ui->lines), ui_free(ui->spans), ui_free(ui->effects), ui_free(ui->strings), ui_free(ui->walk);
    ui_free(ui->rich_text), ui_free(ui->rich_spans), ui_free(ui->rich_inlines);
    ui_map_free(&ui->hit_index), ui_map_free(&ui->listener_index), ui_map_free(&ui->pointer_listeners);
    ui_map_free(&ui->element_index), ui_map_free(&ui->edit_index), ui_map_free(&ui->scroll_index);
    kit_free(ui->kit);
    free(ui);
}

FX_UI_API uint32_t fx_ui_abi_version(void) { return FX_UI_ABI_VERSION; }

FX_UI_API void fx_ui_set_measurer(fx_ui *ui, fx_ui_measure_fn measure, fx_ui_line_height_fn line_height, void *context) {
    ui->has_measurer = measure != NULL && line_height != NULL;
    ui->measurer = (ui_measurer){ measure, line_height, context, false, 0, 0 };
}

FX_UI_API void fx_ui_set_monospace(fx_ui *ui, float advance, float line_spacing) {
    ui->has_measurer = true;
    ui->measurer = (ui_measurer){ NULL, NULL, NULL, true, advance, line_spacing };
}

FX_UI_API void fx_ui_begin(fx_ui *ui, fx_ui_surface surface) {
    ui->surface = (fx_ui_size){ surface.width, surface.height };
    ui->scale = surface.scale > 0 ? surface.scale : 1;
    ui->safe_area = surface.safe_area;
    ui->deferred = FX_UI_OK;
    ui->requested_cursor = FX_UI_CURSOR_NONE;
    ui->top_unnamed = (ui_counts){ 0, 0 };
    ui->nodes.len = ui->looks.len = ui->floats.len = ui->floatings.len = ui->fields.len = ui->listeners.len = 0;
    ui->children.len = ui->pending.len = ui->open.len = ui->output.len = ui->runs.len = ui->lines.len = 0;
    ui->spans.len = ui->effects.len = ui->strings.len = 0;
    for (uint32_t i = 0; i < ui->scrolls.len; i++) {
        ui_scroll_state *s = &ui->scrolls.items[i];
        s->live = false;
        if (s->active) s->idle = 0;
        s->active = false;
    }
    for (uint32_t i = 0; i < ui->edits.len; i++) {
        ui_edit *e = ui->edits.items[i];
        e->live = false;
        e->changed_this_frame = e->changed;
        e->submitted_this_frame = e->submitted;
        e->changed = e->submitted = false;
    }
    kit_frame(ui);
}

static inline uint32_t ui_innermost(const fx_ui *ui) { return ui->open.len ? ui->open.items[ui->open.len - 1].element : 0; }

static uint32_t ui_identify_unnamed(uint32_t parent, uint8_t kind, uint32_t place) {
    uint8_t key[9];
    memcpy(key, &parent, 4);
    key[4] = kind;
    memcpy(key + 5, &place, 4);
    return (uint32_t)ui_wyhash(UI_UNNAMED_SEED, key, 9);
}

/* An unnamed element's id: its parent's and its place among the parent's
 * unnamed elements, or runs. */
static uint32_t ui_next_unnamed(fx_ui *ui, bool run) {
    if (ui->open.len == 0) return ui_identify_unnamed(0, run, run ? ui->top_unnamed.run++ : ui->top_unnamed.element++);
    ui_open *frame = &ui->open.items[ui->open.len - 1];
    return ui_identify_unnamed(ui->nodes.items[frame->element].id, run, run ? frame->unnamed.run++ : frame->unnamed.element++);
}

/* A sizing with its defaults filled in and its lengths scaled. */
static fx_ui_sizing ui_sizing_of(fx_ui_sizing s, float by) {
    if (s.kind != FX_UI_FIXED_KIND && s.max <= 0) s.max = UI_FLOAT_MAX;
    if (s.weight <= 0) s.weight = 1;
    if (by != 1) {
        s.min = ui_scale_length(s.min, by);
        s.max = ui_scale_length(s.max, by);
        s.extra *= by;
    }
    return s;
}

static ui_bar_config ui_bar_of(const fx_ui_scrollbar *b, float by) {
    ui_bar_config c = {
        b->width > 0 ? b->width : 6, b->corner_radius > 0 ? b->corner_radius : 3, b->min_thumb_size > 0 ? b->min_thumb_size : 20,
        ui_zero_color(b->thumb_color) ? fx_ui_bytes(128, 128, 128, 128) : b->thumb_color, b->track_color,
        !ui_zero_color(b->track_color), b->hide_after_seconds > 0, b->hide_after_seconds,
    };
    if (by != 1) c.width *= by, c.corner_radius *= by, c.min_thumb_size *= by;
    return c;
}

static uint32_t ui_name(fx_ui_str s) { return s.ptr ? fx_ui_identify(s) : 0; }

#define UI_OOM(ui) do { ui_remember(ui, FX_UI_OUT_OF_MEMORY); return; } while (0)

static void ui_open_checked(fx_ui *ui, const fx_ui_declaration *d) {
    if (ui->open.len >= FX_UI_MAX_DEPTH) {
        ui_remember(ui, FX_UI_TOO_DEEP);
        return;
    }
    float by = ui->scale;
    uint32_t index = ui->nodes.len, parent = ui_innermost(ui);
    uint32_t id = d->id.ptr ? fx_ui_identify(d->id) : ui_next_unnamed(ui, false);
    if (!ui_reserve(ui->nodes, 1) || !ui_reserve(ui->looks, 1) || !ui_reserve(ui->open, 1)) UI_OOM(ui);
    ui_node *n = &ui->nodes.items[ui->nodes.len++];
    ui_look *l = &ui->looks.items[ui->looks.len++];
    bool scaled = by != 1;
    *n = (ui_node){
        .parent = parent, .run = UI_NONE, .id = id,
        .width = ui_sizing_of(d->width, by), .height = ui_sizing_of(d->height, by),
        .padding = scaled ? ui_scale_padding(d->padding, by) : d->padding,
        .gap = scaled ? ui_scale_whole(d->gap, by) : d->gap, .wrap_gap = scaled ? ui_scale_whole(d->wrap_gap, by) : d->wrap_gap,
        .align_x = d->align_x, .align_y = d->align_y, .direction = d->direction, .wrap = d->wrap,
        .clip_x = d->clip.horizontal, .clip_y = d->clip.vertical, .scroll_x = d->clip.scroll_x, .scroll_y = d->clip.scroll_y,
    };
    if (ui_scrolls(n)) {
        ui_scroll_state *s = ui_scroll_find(ui, id);
        if (s) n->offset = ui_scroll_clamped(s);
    }
    memset(l, 0, sizeof *l);
    l->background = d->background_color;
    l->corner_radius = d->corner_radius;
    if (scaled) {
        fx_ui_corners *r = &l->corner_radius;
        r->top_left *= by, r->top_right *= by, r->bottom_right *= by, r->bottom_left *= by;
    }
    l->border = d->border;
    if (scaled) l->border.width = ui_scale_padding(d->border.width, by);
    l->shadow = d->shadow;
    if (scaled) l->shadow.blur *= by, l->shadow.offset.x *= by, l->shadow.offset.y *= by, l->shadow.spread *= by;
    if ((l->has_gradient = d->gradient != NULL)) l->gradient = *d->gradient;
    l->z_index = d->z_index;
    l->contain = d->contain, l->cover = d->cover;
    l->cursor = d->cursor;
    l->capture = d->capture, l->passthrough = d->passthrough, l->preserve_focus = d->preserve_focus;
    l->no_drag_scroll = d->clip.no_drag_scroll;
    if ((l->has_bar = d->clip.scrollbar != NULL)) l->bar = ui_bar_of(d->clip.scrollbar, by);
    l->field = UI_NONE;
    l->floating = UI_NONE;
    if (d->image) {
        l->has_image = true;
        l->image = *d->image;
        if (l->image.source.x == 0 && l->image.source.y == 0 && l->image.source.width == 0 && l->image.source.height == 0)
            l->image.source = ui_box(0, 0, 1, 1);
        if (ui_zero_color(l->image.tint)) l->image.tint = UI_WHITE;
        if ((l->has_nine = d->image->nine_slice != NULL)) {
            l->nine = *d->image->nine_slice;
            if (scaled) l->nine.border = ui_scale_padding(l->nine.border, by);
        }
        l->image.nine_slice = NULL;
    }
    l->custom = d->custom;
    if ((l->has_rotate = d->rotate != NULL)) l->rotate = *d->rotate;
    if ((l->has_rotate_shape = d->rotate_shape != NULL)) l->rotate_shape = *d->rotate_shape;
    if ((l->has_scale = d->scale != NULL)) l->scale = *d->scale;
    l->opacity = d->ink ? d->ink->opacity : 1;
    l->tint = d->ink && !ui_zero_color(d->ink->tint) ? d->ink->tint : UI_WHITE;
    l->ink = UI_WHITE;
    l->motion = FX_UI_IDENTITY;
    if ((l->has_focus = d->focus != NULL)) {
        const fx_ui_focus *f = d->focus;
        l->focus = (ui_focusing){ f->numbered, f->tab_index,
                                  { ui_name(f->up), ui_name(f->down), ui_name(f->left), ui_name(f->right), ui_name(f->next), ui_name(f->previous) },
                                  !f->not_a_tab_stop, f->keys };
    }
    if (d->on_hover.call || d->on_press.call || d->on_release.call || d->on_focus.call || d->on_unfocus.call) {
        ui_listener *listener = ui_more(ui->listeners);
        if (!listener) UI_OOM(ui);
        *listener = (ui_listener){ id, { d->on_hover, d->on_press, d->on_release, d->on_focus, d->on_unfocus } };
    }
    if (d->floating) {
        const fx_ui_floating *f = d->floating;
        ui_floating *config = ui_more(ui->floatings);
        ui_float *fl = ui_more(ui->floats);
        if (!config || !fl) UI_OOM(ui);
        *config = (ui_floating){ f->attach, f->clip, f->to.ptr != NULL, f->fractions != NULL, f->keep_on_screen, ui_name(f->to), f->anchor,
                                 f->fractions ? *f->fractions : (fx_ui_fractions){ 0 }, f->offset, f->z_index };
        if (scaled) config->offset.x *= by, config->offset.y *= by;
        l->floating = ui->floatings.len - 1;
        *fl = (ui_float){ index, parent, config->to, config->has_to, 0 };
    } else if (ui->open.len > 0) {
        uint32_t *slot = ui_more(ui->pending);
        if (!slot) UI_OOM(ui);
        *slot = index;
    }
    ui->open.items[ui->open.len++] = (ui_open){ index, ui->pending.len, { 0, 0 } };
}

FX_UI_API void fx_ui_open(fx_ui *ui, const fx_ui_declaration *declaration) { ui_open_checked(ui, declaration); }

/* An element fitted to its children, which are all closed by now. */
static void ui_close_checked(fx_ui *ui) {
    if (ui->open.len == 0) {
        ui_remember(ui, FX_UI_NOTHING_TO_CLOSE);
        return;
    }
    ui_open frame = ui->open.items[--ui->open.len];
    ui_node *e = &ui->nodes.items[frame.element];
    bool along_x = e->direction == FX_UI_LEFT_TO_RIGHT;
    const uint32_t *mine = ui->pending.items + frame.pending_at;
    uint32_t child_count = ui->pending.len - frame.pending_at;
    float padding_x = ui_pad_x(e->padding), padding_y = ui_pad_y(e->padding);
    float gaps = child_count > 1 ? (float)((child_count - 1) * (uint32_t)e->gap) : 0;
    float main = along_x ? padding_x : padding_y, main_min = main, cross = 0, cross_min = 0;
    bool clips_main = along_x ? e->clip_x : e->clip_y, clips_cross = along_x ? e->clip_y : e->clip_x;
    if (!ui_reserve(ui->children, child_count)) UI_OOM(ui);
    uint32_t children_start = ui->children.len;
    for (uint32_t k = 0; k < child_count; k++) {
        const ui_node *child = &ui->nodes.items[mine[k]];
        main += ui_dim_on(child, along_x);
        cross = ui_max(cross, ui_dim_on(child, !along_x));
        if (!clips_main) {
            if (e->wrap) main_min = ui_max(main_min, ui_min_on(child, along_x) + (along_x ? padding_x : padding_y));
            else main_min += ui_min_on(child, along_x);
        }
        if (!clips_cross) cross_min = ui_max(cross_min, ui_min_on(child, !along_x));
    }
    memcpy(ui->children.items + children_start, mine, child_count * sizeof(uint32_t));
    ui->children.len += child_count;
    main += gaps;
    if (!clips_main && !e->wrap) main_min += gaps;
    cross += along_x ? padding_y : padding_x;
    cross_min += along_x ? padding_y : padding_x;
    ui->pending.len = frame.pending_at;
    e->children_start = children_start;
    e->children_length = child_count;
    e->dim = along_x ? (fx_ui_size){ main, cross } : (fx_ui_size){ cross, main };
    e->min = along_x ? (fx_ui_size){ main_min, cross_min } : (fx_ui_size){ cross_min, main_min };
    /* Its own sizing over what the children asked. */
    for (int axis = 0; axis < 2; axis++) {
        const fx_ui_sizing *s = axis ? &e->height : &e->width;
        float *size = axis ? &e->dim.height : &e->dim.width, *smallest = axis ? &e->min.height : &e->min.width;
        switch (s->kind) {
        case FX_UI_PERCENT_KIND: *size = *smallest = 0; break;
        case FX_UI_RATIO_KIND: break;
        case FX_UI_FIXED_KIND: *size = s->max, *smallest = ui_sclamp(s, *smallest); break;
        default: *size = ui_sclamp(s, *size), *smallest = ui_sclamp(s, *smallest); break;
        }
    }
}

FX_UI_API void fx_ui_close(fx_ui *ui) { ui_close_checked(ui); }

FX_UI_API void fx_ui_empty(fx_ui *ui, const fx_ui_declaration *declaration) {
    ui_open_checked(ui, declaration);
    ui_close_checked(ui);
}

/* A run of text as an element: measured now, wrapped at the end. */
static bool ui_add_run(fx_ui *ui, uint32_t start, uint32_t len, const fx_ui_text_style *wanted, uint32_t spans_start, uint32_t spans_len) {
    ui_style style = ui_style_of(wanted);
    float by = ui->scale;
    if (by != 1) {
        style.font_size = ui_scale_whole(style.font_size, by);
        style.letter_spacing = ui_scale_whole(style.letter_spacing, by);
        style.line_height = ui_scale_whole(style.line_height, by);
        style.outline.width = ui_scale_whole(style.outline.width, by);
    }
    uint32_t index = ui->nodes.len;
    fx_ui_size measured = { 0, 0 }, smallest = { 0, 0 };
    if (ui->has_measurer) {
        const char *content = ui->strings.items + start;
        size_t shown = ui_shown_len(content, len, &style);
        float height = ui_line_height(&ui->measurer, &style) * (float)ui_hard_lines(content, shown);
        measured = (fx_ui_size){ ui_unwrapped_width(content, shown, &style, &ui->measurer), height };
        smallest = (fx_ui_size){ ui_narrowest(content, shown, &style, &ui->measurer), height };
    }
    uint32_t id = ui_next_unnamed(ui, true);
    if (!ui_reserve(ui->nodes, 1) || !ui_reserve(ui->looks, 1) || !ui_reserve(ui->runs, 1)) return false;
    ui->nodes.items[ui->nodes.len++] = (ui_node){
        .dim = measured, .min = smallest, .parent = ui_innermost(ui), .run = ui->runs.len, .id = id,
        .width = { .max = UI_FLOAT_MAX, .weight = 1 }, .height = { .max = UI_FLOAT_MAX, .weight = 1 },
    };
    ui_look *l = &ui->looks.items[ui->looks.len++];
    memset(l, 0, sizeof *l);
    l->field = l->floating = UI_NONE;
    l->opacity = 1;
    l->tint = l->ink = UI_WHITE;
    l->motion = FX_UI_IDENTITY;
    ui->runs.items[ui->runs.len++] = (ui_run){ start, len, index, 0, 0, spans_start, spans_len, 0, style };
    if (ui->open.len > 0) {
        uint32_t *slot = ui_more(ui->pending);
        if (!slot) return false;
        *slot = index;
    }
    return true;
}

static bool ui_keep_string(fx_ui *ui, const char *bytes, size_t len, uint32_t *start) {
    *start = ui->strings.len;
    if (len && !ui_reserve(ui->strings, len)) return false;
    if (len) memcpy(ui->strings.items + ui->strings.len, bytes, len);
    ui->strings.len += (uint32_t)len;
    return true;
}

FX_UI_API void fx_ui_text(fx_ui *ui, fx_ui_str text, const fx_ui_text_style *style) {
    uint32_t start;
    if (!ui_keep_string(ui, text.ptr, text.len, &start) || !ui_add_run(ui, start, (uint32_t)text.len, style, 0, 0))
        ui_remember(ui, FX_UI_OUT_OF_MEMORY);
}

FX_UI_API void fx_ui_markup(fx_ui *ui, fx_ui_str raw, const fx_ui_text_style *style) {
    uint32_t start = ui->strings.len, spans_start = ui->spans.len;
    if (!ui_parse_markup(&ui->strings, &ui->spans, NULL, &ui->effects, raw.ptr, raw.len, NULL) ||
        !ui_add_run(ui, start, ui->strings.len - start, style, spans_start, ui->spans.len - spans_start))
        ui_remember(ui, FX_UI_OUT_OF_MEMORY);
}

/* ---- Rich text: a row of pieces that wraps, pictures among them ----------- */

static const ui_span *ui_span_at(const ui_span *spans, size_t count, size_t *from, size_t at) {
    if (count == 0) return NULL;
    if (*from >= count || spans[*from].start > at) *from = 0;
    while (*from + 1 < count && spans[*from].end <= at) ++*from;
    return &spans[*from];
}

static bool ui_rich_piece(fx_ui *ui, const char *piece, size_t len, const fx_ui_text_style *base, const fx_ui_rich *options,
                          uint32_t spans_start, uint32_t spans_len, uint32_t along, bool blank) {
    fx_ui_text_style style = *base;
    style.wrap = FX_UI_WRAP_NONE;
    style.alignment = FX_UI_LEFT;
    if (spans_len > 0) {
        const ui_span *first = &ui->spans.items[spans_start];
        if (first->has_size) {
            float size = __builtin_roundf(ui_max(first->size, 1));
            style.font_size = size >= 65535 ? 65535 : (uint16_t)size;
        }
        if (first->bold) {
            if (options->has_bold_font) {
                style.font = options->bold_font;
            } else {
                uint16_t size = style.font_size ? style.font_size : 16;
                float em = (float)(size > 1 ? size : 1);
                fx_ui_color base_color = ui_zero_color(base->color) ? UI_WHITE : base->color;
                for (uint32_t k = 0; k < spans_len; k++) {
                    ui_span *span = &ui->spans.items[spans_start + k];
                    if (span->has_shadow) continue;
                    span->has_shadow = true;
                    span->shadow_color = ui_span_color(span, base_color);
                    span->shadow_offset = (fx_math_vec2){ ui_max(1 / em, 0.05f), 0 };
                }
            }
        }
    }
    uint32_t start;
    if (!ui_keep_string(ui, piece, len, &start) || !ui_add_run(ui, start, (uint32_t)len, &style, spans_start, spans_len)) return false;
    ui_run *run = &ui->runs.items[ui->runs.len - 1];
    run->along = along;
    if (blank) run->style.color = UI_CLEAR;
    return true;
}

FX_UI_API void fx_ui_rich_text(fx_ui *ui, fx_ui_str raw, const fx_ui_text_style *style, const fx_ui_rich *options) {
    static const fx_ui_rich none = { 0 };
    if (!options) options = &none;
    ui->rich_text.len = ui->rich_spans.len = ui->rich_inlines.len = 0;
    if (!ui_parse_markup(&ui->rich_text, &ui->rich_spans, NULL, &ui->effects, raw.ptr, raw.len, &ui->rich_inlines)) UI_OOM(ui);
    const char *content = ui->rich_text.items;
    size_t content_len = ui->rich_text.len;
    const ui_span *spans = ui->rich_spans.items;
    size_t span_count = ui->rich_spans.len, visible = options->limited ? options->visible : SIZE_MAX;
    ui_open_checked(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM });
    fx_ui_declaration row = { .width = FX_UI_GROW, .wrap = true, .align_x = style->alignment, .align_y = FX_UI_BOTTOM };
    ui_open_checked(ui, &row);
    bool row_empty = true;
    size_t at = 0, span_at = 0, picture_at = 0, along = 0;
    for (;;) {
        for (; picture_at < ui->rich_inlines.len && ui->rich_inlines.items[picture_at].at <= at; picture_at++) {
            const ui_inline *pic = &ui->rich_inlines.items[picture_at];
            fx_ui_image found = { 0 };
            if (!options->find_picture || !options->find_picture(options->picture_context, raw.ptr + pic->name_start, pic->name_end - pic->name_start, &found))
                continue;
            float side = pic->has_size ? pic->size : (float)(style->font_size ? style->font_size : 16);
            found.background_color = UI_CLEAR;
            if (ui_zero_color(found.tint)) found.tint = UI_WHITE;
            if (along >= visible) found.tint.a = 0;
            ui_open_checked(ui, &(fx_ui_declaration){ .width = FX_UI_FIXED(side), .height = FX_UI_FIXED(side), .image = &found });
            ui_close_checked(ui);
            row_empty = false;
        }
        if (at >= content_len) break;
        if (content[at] == '\n') {
            if (row_empty && !ui_rich_piece(ui, " ", 1, style, options, 0, 0, 0, true)) UI_OOM(ui);
            ui_close_checked(ui);
            ui_open_checked(ui, &row);
            row_empty = true;
            at++, along++;
            continue;
        }
        const ui_span *first = ui_span_at(spans, span_count, &span_at, at);
        size_t stop = at, count = 0;
        bool in_spaces = false;
        while (stop < content_len) {
            char byte = content[stop];
            if (byte == '\n') break;
            if (byte == ' ' || byte == '\t') in_spaces = true;
            else if (in_spaces) break;
            if (stop > at) {
                const ui_span *here = ui_span_at(spans, span_count, &span_at, stop);
                if (here->bold != first->bold || here->has_size != first->has_size || (here->has_size && here->size != first->size)) break;
                if (picture_at < ui->rich_inlines.len && ui->rich_inlines.items[picture_at].at == stop) break;
                if (along + count == visible) break;
            }
            size_t width = ui_utf8_length((uint8_t)byte);
            stop = stop + width < content_len ? stop + width : content_len;
            count++;
        }
        uint32_t spans_start = ui->spans.len;
        bool hidden = along >= visible;
        for (size_t k = 0; k < span_count; k++) {
            ui_span cut = spans[k];
            if (cut.end <= at || cut.start >= stop) continue;
            cut.start = (uint32_t)((cut.start > at ? cut.start : at) - at);
            cut.end = (uint32_t)((cut.end < stop ? cut.end : stop) - at);
            if (hidden) cut.hidden = true;
            ui_span *slot = ui_more(ui->spans);
            if (!slot) UI_OOM(ui);
            *slot = cut;
        }
        if (!ui_rich_piece(ui, content + at, stop - at, style, options, spans_start, ui->spans.len - spans_start, (uint32_t)along, false)) UI_OOM(ui);
        row_empty = false;
        along += count;
        at = stop;
    }
    ui_close_checked(ui);
    ui_close_checked(ui);
}

/* ---- Text fields ---------------------------------------------------------- */

static bool ui_display(fx_ui *ui, const ui_edit *edit, fx_ui_str placeholder, bool password) {
    size_t len;
    const char *text = ui_edit_shown(edit, &len);
    uint32_t ignored;
    if (len == 0) return ui_keep_string(ui, placeholder.ptr, placeholder.len, &ignored);
    if (!password) return ui_keep_string(ui, text, len, &ignored);
    for (size_t i = 0; i < len; i = ui_next(text, len, i))
        if (!ui_keep_string(ui, UI_BULLET, 3, &ignored)) return false;
    return true;
}

FX_UI_API void fx_ui_text_input(fx_ui *ui, const fx_ui_declaration *declaration, const fx_ui_field *asked) {
    static const fx_ui_field none = { 0 };
    if (!asked) asked = &none;
    float by = ui->scale;
    ui_field_config config = {
        asked->max_length, asked->password, asked->multiline, asked->drag_select, asked->markup, asked->scrollbar != NULL,
        ui_scale_whole(asked->font_size ? asked->font_size : 16, by), ui_scale_whole(asked->line_height, by),
        ui_zero_color(asked->text_color) ? UI_WHITE : asked->text_color,
        ui_zero_color(asked->placeholder_color) ? fx_ui_bytes(128, 128, 128, 255) : asked->placeholder_color,
        ui_zero_color(asked->cursor_color) ? UI_WHITE : asked->cursor_color,
        ui_zero_color(asked->selection_color) ? fx_ui_bytes(69, 130, 181, 128) : asked->selection_color,
        asked->scrollbar ? ui_bar_of(asked->scrollbar, by) : (ui_bar_config){ 0 },
    };
    uint32_t depth = ui->open.len;
    ui_open_checked(ui, declaration);
    if (ui->open.len == depth) return;
    uint32_t index = ui_innermost(ui);
    ui_look *l = &ui->looks.items[index];
    if (!declaration->cursor) l->cursor = FX_UI_CURSOR_IBEAM;
    if (!declaration->focus) l->has_focus = true, l->focus = (ui_focusing){ .tab_stop = true };
    uint32_t id = ui->nodes.items[index].id;
    ui_edit *edit = ui_edit_find(ui, id);
    if (!edit) {
        edit = calloc(1, sizeof *edit);
        if (!edit || !ui_reserve(ui->edits, 1) || !ui_map_put(&ui->edit_index, id, ui->edits.len)) {
            free(edit);
            UI_OOM(ui);
        }
        edit->id = id;
        edit->anchor = edit->preferred_column = SIZE_MAX;
        ui->edits.items[ui->edits.len++] = edit;
    }
    edit->live = true;
    edit->multiline = config.multiline;
    edit->max_length = config.max_length;
    edit->password = config.password;
    if (edit->markup != config.markup) {
        edit->markup = config.markup;
        if (!ui_edit_settle(edit)) UI_OOM(ui);
    }
    uint32_t start = ui->strings.len;
    ui_field_config *kept = ui_more(ui->fields);
    if (!kept || !ui_display(ui, edit, asked->placeholder, config.password)) UI_OOM(ui);
    *kept = config;
    l = &ui->looks.items[index];
    l->field = ui->fields.len - 1;
    l->shown_start = start;
    l->shown_len = ui->strings.len - start;
    ui_close_checked(ui);
    if (declaration->height.kind == FX_UI_FIT && ui->has_measurer) {
        ui_node *n = &ui->nodes.items[index];
        ui_style s = ui_field_style(&config);
        float wanted = ui_line_height(&ui->measurer, &s) + ui_pad_y(n->padding);
        n->dim.height = ui_max(n->dim.height, wanted);
        n->min.height = ui_max(n->min.height, wanted);
    }
}
