/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The CPU renderer, its glyph cache, the GPU renderers' glyph atlas and the
 * markup effects both draw with. */

#include "fluxion_ui_internal.h"
#include "fluxion_ui_draw.h"

#define UI_PI 3.14159265358979323846f

/* ---- Fluxion Font's memory ------------------------------------------------ */

static void *ui_font_realloc(void *context, void *memory, size_t old_size, size_t new_size, size_t align) {
    (void)context, (void)old_size, (void)align;
    if (new_size == 0) return free(memory), NULL;
    return realloc(memory, new_size);
}
static const fx_font_allocator ui_font_memory = { ui_font_realloc, NULL };

/* Where a glyph's outline and its scratch go while it is drawn: one block,
 * handed out in order and taken back whole once the glyph is done, so a glyph
 * costs no trip to the heap. What does not fit goes to the heap, and the
 * block is that much bigger for the next glyph. */
typedef struct ui_scratch { uint8_t *base; size_t cap, used, wanted; fx_font_allocator memory; } ui_scratch;

static inline bool ui_in_scratch(const ui_scratch *s, const void *p) { return s->base && (const uint8_t *)p >= s->base && (const uint8_t *)p < s->base + s->cap; }

static void *ui_scratch_realloc(void *context, void *memory, size_t old_size, size_t new_size, size_t align) {
    ui_scratch *s = context;
    bool inside = memory && ui_in_scratch(s, memory), last = inside && (uint8_t *)memory + old_size == s->base + s->used;
    if (new_size == 0) {
        if (last) s->used -= old_size;
        else if (memory && !inside) free(memory);
        return NULL;
    }
    if (memory && !inside) return realloc(memory, new_size);
    if (last && (size_t)((uint8_t *)memory - s->base) + new_size <= s->cap) return s->used = (size_t)((uint8_t *)memory - s->base) + new_size, memory;
    if (align < 16) align = 16;
    size_t at = (s->used + align - 1) & ~(align - 1);
    s->wanted += new_size + align;
    void *fresh = at + new_size <= s->cap ? s->base + at : malloc(new_size);
    if (!fresh) return NULL;
    if (fresh == s->base + at) s->used = at + new_size;
    if (memory) memcpy(fresh, memory, old_size < new_size ? old_size : new_size);
    return fresh;
}

static void ui_scratch_reset(ui_scratch *s) {
    if (s->wanted > s->cap) {
        size_t cap = s->wanted + s->wanted / 2;
        uint8_t *grown = realloc(s->base, cap);
        if (grown) s->base = grown, s->cap = cap;
    }
    s->used = s->wanted = 0;
    s->memory = (fx_font_allocator){ ui_scratch_realloc, s };
}

/* ---- A map of 64-bit keys ------------------------------------------------- */

typedef struct ui_wide_map { uint64_t *keys; uint32_t *slots, cap, len; } ui_wide_map;

static inline uint32_t ui_wide_hash(uint64_t k) {
    k ^= k >> 33, k *= 0xff51afd7ed558ccdull, k ^= k >> 33;
    return (uint32_t)k;
}
static uint32_t ui_wide_find(const ui_wide_map *m, uint64_t key) {
    if (!m->cap) return UI_NONE;
    for (uint32_t i = ui_wide_hash(key) & (m->cap - 1);; i = (i + 1) & (m->cap - 1)) {
        if (m->slots[i] == UI_NONE) return UI_NONE;
        if (m->keys[i] == key) return m->slots[i];
    }
}
static bool ui_wide_put(ui_wide_map *m, uint64_t key, uint32_t slot) {
    if ((m->len + 1) * 4 > m->cap * 3) {
        uint32_t cap = m->cap ? m->cap * 2 : 64;
        ui_wide_map grown = { malloc(cap * sizeof(uint64_t)), malloc(cap * sizeof(uint32_t)), cap, 0 };
        if (!grown.keys || !grown.slots) return free(grown.keys), free(grown.slots), false;
        memset(grown.slots, 0xFF, cap * sizeof(uint32_t));
        for (uint32_t i = 0; i < m->cap; i++)
            if (m->slots[i] != UI_NONE) ui_wide_put(&grown, m->keys[i], m->slots[i]);
        free(m->keys), free(m->slots);
        *m = grown;
    }
    uint32_t i = ui_wide_hash(key) & (m->cap - 1);
    while (m->slots[i] != UI_NONE && m->keys[i] != key) i = (i + 1) & (m->cap - 1);
    if (m->slots[i] == UI_NONE) m->len++;
    m->keys[i] = key, m->slots[i] = slot;
    return true;
}
static void ui_wide_clear(ui_wide_map *m) {
    if (m->cap) memset(m->slots, 0xFF, m->cap * sizeof(uint32_t));
    m->len = 0;
}
static void ui_wide_free(ui_wide_map *m) { free(m->keys), free(m->slots), *m = (ui_wide_map){ 0 }; }

static inline uint64_t ui_glyph_key(uint16_t face, uint16_t glyph, uint16_t size, uint8_t phase, uint8_t edge) {
    return (uint64_t)face | (uint64_t)glyph << 16 | (uint64_t)size << 32 | (uint64_t)phase << 48 | (uint64_t)edge << 56;
}
static inline uint16_t ui_key_face(uint64_t key) { return (uint16_t)key; }

/* ---- Pixels --------------------------------------------------------------- */

static inline uint32_t ui_byte_of(float v) { return (uint32_t)__builtin_roundf(v * 255); }

FX_UI_API fx_ui_pixel fx_ui_pack(fx_ui_color c) {
    float a = ui_clamp(c.a, 0, 1), r = ui_clamp(c.r, 0, 1) * a, g = ui_clamp(c.g, 0, 1) * a, b = ui_clamp(c.b, 0, 1) * a;
    return ui_byte_of(a) << 24 | ui_byte_of(r) << 16 | ui_byte_of(g) << 8 | ui_byte_of(b);
}

FX_UI_API fx_ui_pixel fx_ui_premultiply(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    uint32_t alpha = a;
    return alpha << 24 | ((uint32_t)r * alpha + 127) / 255 << 16 | ((uint32_t)g * alpha + 127) / 255 << 8 | ((uint32_t)b * alpha + 127) / 255;
}

FX_UI_API void fx_ui_from_rgba(const uint8_t *rgba, size_t count, fx_ui_pixel *out) {
    for (size_t i = 0; i < count; i++) out[i] = fx_ui_premultiply(rgba[i * 4], rgba[i * 4 + 1], rgba[i * 4 + 2], rgba[i * 4 + 3]);
}

FX_UI_API void fx_ui_to_rgba(const fx_ui_pixel *pixels, size_t count, uint8_t *out) {
    for (size_t i = 0; i < count; i++) {
        uint32_t p = pixels[i], a = p >> 24;
        uint8_t *px = out + i * 4;
        if (a == 0) {
            px[0] = px[1] = px[2] = px[3] = 0;
            continue;
        }
        uint32_t r = ((p >> 16 & 0xFF) * 255 + a / 2) / a, g = ((p >> 8 & 0xFF) * 255 + a / 2) / a, b = ((p & 0xFF) * 255 + a / 2) / a;
        px[0] = (uint8_t)(r < 255 ? r : 255), px[1] = (uint8_t)(g < 255 ? g : 255), px[2] = (uint8_t)(b < 255 ? b : 255), px[3] = (uint8_t)a;
    }
}

FX_UI_API fx_ui_target fx_ui_target_of(fx_ui_pixel *pixels, uint32_t width, uint32_t height) {
    return (fx_ui_target){ pixels, width, height, width, false, { 0, 0, 0, 0 } };
}

static inline uint32_t ui_scale_pixel(uint32_t p, uint32_t a) {
    uint32_t rb = (p & 0x00FF00FF) * a + 0x00800080;
    rb = ((rb + ((rb >> 8) & 0x00FF00FF)) >> 8) & 0x00FF00FF;
    uint32_t ag = ((p >> 8) & 0x00FF00FF) * a + 0x00800080;
    ag = (ag + ((ag >> 8) & 0x00FF00FF)) & 0xFF00FF00;
    return rb | ag;
}
static inline uint32_t ui_over(uint32_t dst, uint32_t src) { return src + ui_scale_pixel(dst, 255 - (src >> 24)); }
static inline void ui_blend(uint32_t *dst, uint32_t src, uint32_t coverage) {
    if (coverage == 0) return;
    if (coverage == 255 && src >> 24 == 255) *dst = src;
    else *dst = ui_over(*dst, coverage == 255 ? src : ui_scale_pixel(src, coverage));
}
static inline uint32_t ui_coverage_byte(float v) { return (uint32_t)__builtin_roundf(ui_clamp(v, 0, 1) * 255); }
static inline int32_t ui_to_pixel(float v) { return (int32_t)ui_clamp(v, -1000000, 1000000); }
/* A row of the target. Every loop over pixels takes its row first: a store
 * through `t` could be its uint32_t stride as far as the compiler knows, and
 * it would read the stride again after every pixel and vectorise nothing. */
static inline uint32_t *ui_scanline(const fx_ui_target *t, int32_t y) { return t->pixels + (size_t)y * t->stride; }

static inline fx_ui_pixel_clip ui_meet(fx_ui_pixel_clip a, fx_ui_pixel_clip b) {
    return (fx_ui_pixel_clip){ a.x0 > b.x0 ? a.x0 : b.x0, a.y0 > b.y0 ? a.y0 : b.y0, a.x1 < b.x1 ? a.x1 : b.x1, a.y1 < b.y1 ? a.y1 : b.y1 };
}
static inline bool ui_clip_empty(fx_ui_pixel_clip c) { return c.x1 <= c.x0 || c.y1 <= c.y0; }
static inline fx_ui_pixel_clip ui_around(fx_ui_box b) {
    return (fx_ui_pixel_clip){ ui_to_pixel(floorf(b.x)), ui_to_pixel(floorf(b.y)), ui_to_pixel(ceilf(ui_right(b))), ui_to_pixel(ceilf(ui_bottom(b))) };
}
static fx_ui_pixel_clip ui_target_bounds(const fx_ui_target *t) {
    fx_ui_pixel_clip whole = { 0, 0, (int32_t)t->width, (int32_t)t->height };
    return t->has_region ? ui_meet(whole, t->region) : whole;
}

/* ---- Markup effects ------------------------------------------------------- */

typedef struct ui_clock { uint32_t key; double started; } ui_clock;
struct fx_ui_clocks { UI_VEC(ui_clock) items; ui_map index; };

FX_UI_API fx_ui_clocks *fx_ui_clocks_create(void) { return calloc(1, sizeof(fx_ui_clocks)); }
FX_UI_API void fx_ui_clocks_destroy(fx_ui_clocks *c) {
    if (!c) return;
    ui_free(c->items), ui_map_free(&c->index), free(c);
}

static double ui_started_at(fx_ui_clocks *c, uint32_t key, double time) {
    uint32_t at = ui_map_find(&c->index, key);
    if (at != UI_NONE) return c->items.items[at].started;
    ui_clock *slot = ui_more(c->items);
    if (slot && ui_map_put(&c->index, key, c->items.len - 1)) *slot = (ui_clock){ key, time };
    else if (slot) c->items.len--;
    return time;
}

static inline float ui_fract(float v) { return v - floorf(v); }

FX_UI_API fx_ui_moved fx_ui_move(fx_ui_clocks *clocks, double time, const fx_ui_effect *effects, size_t count, float index, float em) {
    fx_ui_moved m = { { 0, 0 }, { 1, 1 }, 0, 1, false, false, { 0, 0, 0, 0 } };
    float seconds = (float)time;
    for (size_t k = 0; k < count; k++) {
        const fx_ui_effect *e = &effects[k];
        switch (e->kind) {
        case FX_UI_WAVE: {
            float distance = fx_ui_cycle_at(e->as.wave.cycle, time, index) * e->as.wave.cycle.amplitude * em;
            float along = e->as.wave.direction * UI_PI / 180.0f;
            m.offset.x += -distance * ui_sin(along);
            m.offset.y += distance * ui_cos(along);
            break;
        }
        case FX_UI_PULSE: {
            float size = 1 + fx_ui_cycle_at(e->as.pulse, time, index) * e->as.pulse.amplitude;
            m.scale.x *= size, m.scale.y *= size;
            break;
        }
        case FX_UI_SWING: {
            const fx_ui_cycle *c = &e->as.swing;
            float width = c->width == 0 ? 1 : c->width, turns = c->frequency * seconds + index / width + c->phase;
            m.rotate += ui_sin(2 * UI_PI * turns) * c->amplitude * UI_PI / 180.0f;
            break;
        }
        case FX_UI_JITTER: {
            float seed = floorf(seconds * 20) + index * 13.37f;
            float x = ui_fract(ui_sin(seed) * 43758.5453f), y = ui_fract(ui_cos(seed + 7.1f) * 23421.632f);
            float shake_x = (x - 0.5f) * 2 * e->as.jitter.radius.x * em, shake_y = (y - 0.5f) * 2 * e->as.jitter.radius.y * em;
            float along = e->as.jitter.rotation * UI_PI / 180.0f;
            m.offset.x += shake_x * ui_cos(along) - shake_y * ui_sin(along);
            m.offset.y += shake_x * ui_sin(along) + shake_y * ui_cos(along);
            break;
        }
        case FX_UI_TRANSFORM:
            m.offset.x += e->as.transform.translate.x * em, m.offset.y += e->as.transform.translate.y * em;
            m.scale.x *= e->as.transform.scale.x, m.scale.y *= e->as.transform.scale.y;
            m.rotate += e->as.transform.rotate * UI_PI / 180.0f;
            break;
        case FX_UI_GRADIENT:
            m.has_color = true;
            m.color = fx_ui_gradient_sample(e, index - seconds * e->as.gradient.speed);
            break;
        case FX_UI_REVEAL: {
            double started = clocks ? ui_started_at(clocks, e->as.reveal.clock, time) : time;
            float elapsed = ui_max(0, (float)(time - started) - e->as.reveal.delay), reached = elapsed * e->as.reveal.speed;
            if (e->as.reveal.kind == FX_UI_REVEAL_TYPE) {
                if ((index < reached) == e->as.reveal.out) m.hidden = true;
            } else {
                float trail = e->as.reveal.trail == 0 ? 1 : e->as.reveal.trail, progress = ui_clamp((reached - index) / trail, 0, 1);
                float amount = e->as.reveal.out ? 1 - progress : progress;
                if (e->as.reveal.kind == FX_UI_REVEAL_FADE) m.opacity *= amount;
                else m.scale.x *= amount, m.scale.y *= amount;
            }
            break;
        }
        default: break;
        }
    }
    return m;
}

FX_UI_API fx_ui_transform fx_ui_glyph_transform(const float box[4], const fx_ui_moved *m) {
    float mx = box[0] + box[2] / 2, my = box[1] + box[3] / 2, c = ui_cos(m->rotate), s = ui_sin(m->rotate);
    float m00 = c * m->scale.x, m10 = s * m->scale.x, m01 = -s * m->scale.y, m11 = c * m->scale.y;
    return (fx_ui_transform){ { m00, m10 }, { m01, m11 },
                              { mx + m->offset.x - (m00 * mx + m01 * my), my + m->offset.y - (m10 * mx + m11 * my) } };
}

/* The edges of three spans along one axis: a border at each end, shrunk
 * together where they do not fit, and what is between. */
static void ui_split_span(float start, float length, float first, float last, float out[4]) {
    float total = first + last;
    if (total > length && total > 0) {
        float scale = length / total;
        first *= scale, last *= scale;
    }
    out[0] = start, out[1] = start + first, out[2] = start + length - last, out[3] = start + length;
}

static void ui_nine_radii(const float radii[4], int column, int row, float out[4]) {
    out[0] = column == 0 && row == 0 ? radii[0] : 0;
    out[1] = column == 2 && row == 0 ? radii[1] : 0;
    out[2] = column == 2 && row == 2 ? radii[2] : 0;
    out[3] = column == 0 && row == 2 ? radii[3] : 0;
}

/* ---- The edge of letters -------------------------------------------------- */

/* How wide an edge a run of text has: nought where none is seen. */
static uint8_t ui_edge_of(const fx_ui_text_command *run) {
    if (!run->has_outline || ui_invisible(run->outline.color)) return 0;
    return run->outline.width < FX_UI_MOST_OUTLINE ? (uint8_t)run->outline.width : FX_UI_MOST_OUTLINE;
}

/* A letter's coverage, every `step`th byte, grown by `edge` pixels all round
 * as a round pen drawn along its edge leaves it: null without memory. Each
 * pixel reaches that far past the letter's edge, which lies as deep in the
 * pixel as its coverage says; one with covered neighbours on all four sides
 * leaves what is round it to them. */
static uint8_t *ui_thicken(const uint8_t *coverage, size_t step, uint32_t width, uint32_t height, uint8_t edge) {
    uint32_t across = width + 2u * edge;
    uint8_t *grown = calloc((size_t)across * (height + 2u * edge), 1);
    if (!grown) return NULL;
    size_t line = width * step;
    for (uint32_t y = 0; y < height; y++)
        for (uint32_t x = 0; x < width; x++) {
            const uint8_t *here = coverage + y * line + x * step;
            if (*here == 0) continue;
            bool within = x > 0 && y > 0 && x + 1 < width && y + 1 < height && (*here & here[step] & *(here - step) & here[line] & *(here - line)) == 255;
            int32_t reach = within ? 0 : edge;
            float ends = (float)edge + (float)*here / 255;
            uint8_t *middle = grown + (size_t)(y + edge) * across + x + edge;
            for (int32_t down = -reach; down <= reach; down++)
                for (int32_t right = -reach; right <= reach; right++) {
                    uint8_t covered = (uint8_t)ui_byte_of(ui_clamp(ends - sqrtf((float)(down * down + right * right)), 0, 1));
                    uint8_t *there = middle + (ptrdiff_t)down * across + right;
                    if (covered > *there) *there = covered;
                }
        }
    return grown;
}

/* A letter's colour, or its edge's, as its effects leave it. */
static fx_ui_color ui_letter_color(const fx_ui_text_command *run, const fx_ui_moved *moved, uint8_t edge) {
    fx_ui_color colour = edge ? run->outline.color : run->color;
    if (moved->has_color && !edge) colour = (fx_ui_color){ moved->color.r, moved->color.g, moved->color.b, moved->color.a * run->color.a };
    colour.a = ui_clamp(colour.a * moved->opacity, 0, 1);
    return colour;
}

/* ---- The glyph cache ------------------------------------------------------ */

#define UI_PHASES 4

typedef struct ui_glyph {
    uint64_t key;
    uint8_t *coverage;
    uint32_t *pixels;
    uint32_t width, height;
    int32_t left, top;
    float advance;
    bool colored;
} ui_glyph;

typedef struct ui_glyphs {
    UI_VEC(ui_glyph) items;
    ui_wide_map index;
    size_t bytes, budget;
    uint8_t foreground[4];
    ui_scratch scratch;
} ui_glyphs;

static void ui_glyphs_clear(ui_glyphs *g) {
    for (uint32_t i = 0; i < g->items.len; i++) free(g->items.items[i].coverage), free(g->items.items[i].pixels);
    g->items.len = 0;
    ui_wide_clear(&g->index);
    g->bytes = 0;
}

static void ui_glyphs_forget(ui_glyphs *g, uint16_t slot) {
    uint32_t kept = 0;
    for (uint32_t i = 0; i < g->items.len; i++) {
        ui_glyph *e = &g->items.items[i];
        if (ui_key_face(e->key) == slot) {
            g->bytes -= (size_t)e->width * e->height * (e->colored ? 4 : 1);
            free(e->coverage), free(e->pixels);
        } else {
            g->items.items[kept++] = *e;
        }
    }
    g->items.len = kept;
    ui_wide_clear(&g->index);
    for (uint32_t i = 0; i < kept; i++) ui_wide_put(&g->index, g->items.items[i].key, i);
}

static int ui_draw_shape(ui_scratch *scratch, const fx_font *face, uint16_t index, uint16_t size, uint8_t phase, ui_glyph *out) {
    float em = (float)size, scale = fx_font_scale_for(face, em);
    uint16_t units;
    int status = fx_font_advance(face, index, &units);
    if (status) return status;
    out->advance = (float)units * scale;
    fx_font_outline shape = { 0 };
    if ((status = fx_font_outline_of(face, &scratch->memory, index, &shape))) return status;
    if (shape.len == 0 || scale == 0) return fx_font_outline_free(&shape, &scratch->memory), 0;
    if (phase != 0) fx_font_outline_transform(&shape, 1, 1, (float)phase / UI_PHASES / scale, 0);
    fx_font_placement placement = fx_font_place(fx_font_outline_bounds(&shape), scale);
    fx_font_placement_apply(&placement, &shape);
    status = fx_font_rasterize(&ui_font_memory, &shape, placement.width, placement.height, &out->coverage);
    fx_font_outline_free(&shape, &scratch->memory);
    if (status) return status;
    out->width = placement.width, out->height = placement.height, out->left = placement.left, out->top = placement.top;
    return 0;
}

static int ui_draw_colored(ui_scratch *scratch, const fx_font *face, const uint8_t foreground[4], uint16_t index, uint16_t size, ui_glyph *out,
                           bool *found) {
    fx_font_colored drawn = { 0 };
    int got = 0, status = fx_font_render_color(face, &scratch->memory, index, (float)size, foreground, NULL, NULL, &drawn, &got);
    size_t count = (size_t)drawn.width * drawn.height;
    *found = status == 0 && got;
    if (*found && (out->pixels = malloc(count * 4 + 1))) fx_ui_from_rgba(drawn.pixels, count, out->pixels);
    ui_scratch_realloc(scratch, drawn.pixels, count * 4, 0, 1);
    if (!*found) return status == FX_FONT_OUT_OF_MEMORY ? status : 0;
    if (!out->pixels) return FX_FONT_OUT_OF_MEMORY;
    out->width = drawn.width, out->height = drawn.height, out->left = drawn.left, out->top = drawn.top, out->advance = drawn.advance;
    out->colored = true;
    return 0;
}

/* The letter grown in place, in one colour. */
static int ui_thicken_glyph(ui_glyph *glyph, uint8_t edge) {
    if (glyph->width == 0 || glyph->height == 0) return 0;
    uint8_t *grown = glyph->colored ? ui_thicken((const uint8_t *)glyph->pixels + 3, 4, glyph->width, glyph->height, edge)
                                    : ui_thicken(glyph->coverage, 1, glyph->width, glyph->height, edge);
    if (!grown) return FX_FONT_OUT_OF_MEMORY;
    free(glyph->coverage), free(glyph->pixels);
    glyph->coverage = grown, glyph->pixels = NULL, glyph->colored = false;
    glyph->width += 2u * edge, glyph->height += 2u * edge, glyph->left -= edge, glyph->top += edge;
    return 0;
}

static int ui_glyph_of(ui_glyphs *g, const fx_font *face, uint16_t slot, uint16_t index, uint16_t size, uint8_t phase, uint8_t edge, const ui_glyph **out) {
    bool colored = fx_font_has_color(face, index) > 0;
    phase = colored ? 0 : phase % UI_PHASES;
    uint64_t key = ui_glyph_key(slot, index, size, phase, edge);
    uint32_t at = ui_wide_find(&g->index, key);
    if (at != UI_NONE) return *out = &g->items.items[at], 0;
    if (g->bytes > g->budget) ui_glyphs_clear(g);
    ui_glyph entry = { .key = key };
    bool found = false;
    ui_scratch_reset(&g->scratch);
    int status = colored ? ui_draw_colored(&g->scratch, face, g->foreground, index, size, &entry, &found) : 0;
    if (!status && !found) status = ui_draw_shape(&g->scratch, face, index, size, phase, &entry);
    if (!status && edge) status = ui_thicken_glyph(&entry, edge);
    ui_glyph *slot_of = status ? NULL : ui_more(g->items);
    if (status || !slot_of || !ui_wide_put(&g->index, key, g->items.len - 1)) {
        free(entry.coverage), free(entry.pixels);
        if (slot_of) g->items.len--;
        return status ? status : FX_FONT_OUT_OF_MEMORY;
    }
    *slot_of = entry;
    g->bytes += (size_t)entry.width * entry.height * (entry.colored ? 4 : 1);
    return *out = slot_of, 0;
}

/* ---- The atlas ------------------------------------------------------------ */

#define UI_ATLAS_PADDING 1u

struct fx_ui_atlas {
    uint8_t *pixels;
    uint32_t width, height, pen_x, pen_y, shelf_height, used_rows, dirty_first, dirty_end;
    UI_VEC(fx_ui_atlas_entry) entries;
    ui_wide_map index;
    bool dirty;
    uint8_t foreground[4];
    ui_scratch scratch;
};

FX_UI_API fx_ui_atlas *fx_ui_atlas_create(uint32_t width, uint32_t height) {
    fx_ui_atlas *a = calloc(1, sizeof *a);
    if (!a || !(a->pixels = calloc((size_t)width * height, 4))) return free(a), NULL;
    a->width = width, a->height = height, a->pen_x = a->pen_y = UI_ATLAS_PADDING;
    a->dirty_first = height;
    a->foreground[3] = 255;
    return a;
}
FX_UI_API void fx_ui_atlas_destroy(fx_ui_atlas *a) {
    if (!a) return;
    free(a->pixels), free(a->scratch.base), ui_free(a->entries), ui_wide_free(&a->index), free(a);
}
FX_UI_API void fx_ui_atlas_set_foreground(fx_ui_atlas *a, const uint8_t rgba[4]) { memcpy(a->foreground, rgba, 4); }
FX_UI_API uint32_t fx_ui_atlas_count(const fx_ui_atlas *a) { return a->index.len; }
FX_UI_API const uint8_t *fx_ui_atlas_pixels(const fx_ui_atlas *a, uint32_t *width, uint32_t *height) {
    *width = a->width, *height = a->height;
    return a->pixels;
}
FX_UI_API bool fx_ui_atlas_dirty(const fx_ui_atlas *a) { return a->dirty; }
FX_UI_API bool fx_ui_atlas_dirty_rows(const fx_ui_atlas *a, uint32_t *first, uint32_t *end) {
    *first = a->dirty_first, *end = a->dirty_end;
    return a->dirty_first < a->dirty_end;
}
FX_UI_API void fx_ui_atlas_mark_clean(fx_ui_atlas *a) { a->dirty = false, a->dirty_first = a->height, a->dirty_end = 0; }

static void ui_atlas_touch(fx_ui_atlas *a, uint32_t first, uint32_t end) {
    a->dirty = true;
    if (first < a->dirty_first) a->dirty_first = first;
    if (end > a->dirty_end) a->dirty_end = end;
}

FX_UI_API void fx_ui_atlas_forget(fx_ui_atlas *a, uint16_t slot) {
    /* Rebuilt without the face's glyphs: the Zig library removed entries from
     * the map while walking it. Their pixels stay until the next clear. */
    ui_wide_map kept = { 0 };
    for (uint32_t i = 0; i < a->index.cap; i++)
        if (a->index.slots[i] != UI_NONE && ui_key_face(a->index.keys[i]) != slot) ui_wide_put(&kept, a->index.keys[i], a->index.slots[i]);
    ui_wide_free(&a->index);
    a->index = kept;
}

FX_UI_API void fx_ui_atlas_clear(fx_ui_atlas *a) {
    ui_wide_clear(&a->index);
    a->entries.len = 0;
    /* Only the rows drawn into: the Zig library cleared all of it. */
    memset(a->pixels, 0, (size_t)a->used_rows * a->width * 4);
    ui_atlas_touch(a, 0, a->used_rows);
    a->pen_x = a->pen_y = UI_ATLAS_PADDING, a->shelf_height = a->used_rows = 0;
}

static int ui_atlas_place(fx_ui_atlas *a, const uint8_t *pixels, uint32_t w, uint32_t h, int32_t left, int32_t top, float advance, bool colored,
                          fx_ui_atlas_entry *out) {
    if (w == 0 || h == 0) return *out = (fx_ui_atlas_entry){ 0, 0, 0, 0, 0, 0, left, top, advance, colored }, 0;
    if (w + UI_ATLAS_PADDING * 2 > a->width) return FX_UI_ATLAS_FULL;
    if (a->pen_x + w + UI_ATLAS_PADDING > a->width) a->pen_x = UI_ATLAS_PADDING, a->pen_y += a->shelf_height + UI_ATLAS_PADDING, a->shelf_height = 0;
    if (a->pen_y + h + UI_ATLAS_PADDING > a->height) return FX_UI_ATLAS_FULL;
    uint32_t x = a->pen_x, y = a->pen_y;
    for (uint32_t row = 0; row < h; row++) {
        uint8_t *target = a->pixels + ((size_t)(y + row) * a->width + x) * 4;
        if (colored) {
            const uint8_t *source = pixels + (size_t)row * w * 4;
            for (uint32_t col = 0; col < w; col++) {
                const uint8_t *px = source + col * 4;
                uint32_t alpha = px[3];
                target[col * 4] = (uint8_t)((px[0] * alpha + 127) / 255), target[col * 4 + 1] = (uint8_t)((px[1] * alpha + 127) / 255);
                target[col * 4 + 2] = (uint8_t)((px[2] * alpha + 127) / 255), target[col * 4 + 3] = px[3];
            }
        } else {
            const uint8_t *source = pixels + (size_t)row * w;
            for (uint32_t col = 0; col < w; col++) target[col * 4] = target[col * 4 + 1] = target[col * 4 + 2] = 255, target[col * 4 + 3] = source[col];
        }
    }
    a->pen_x += w + UI_ATLAS_PADDING;
    if (h > a->shelf_height) a->shelf_height = h;
    if (y + h > a->used_rows) a->used_rows = y + h;
    ui_atlas_touch(a, y, y + h);
    float fw = (float)a->width, fh = (float)a->height;
    *out = (fx_ui_atlas_entry){ (float)x / fw, (float)y / fh, (float)(x + w) / fw, (float)(y + h) / fh, w, h, left, top, advance, colored };
    return 0;
}

/* The letter as it is, or its silhouette grown by `edge`. */
static int ui_atlas_put(fx_ui_atlas *a, const uint8_t *pixels, uint32_t w, uint32_t h, int32_t left, int32_t top, float advance, bool colored,
                        uint8_t edge, fx_ui_atlas_entry *out) {
    if (edge == 0 || w == 0 || h == 0) return ui_atlas_place(a, pixels, w, h, left, top, advance, colored, out);
    uint8_t *grown = colored ? ui_thicken(pixels + 3, 4, w, h, edge) : ui_thicken(pixels, 1, w, h, edge);
    if (!grown) return FX_FONT_OUT_OF_MEMORY;
    int status = ui_atlas_place(a, grown, w + 2u * edge, h + 2u * edge, left - edge, top + edge, advance, false, out);
    free(grown);
    return status;
}

FX_UI_API int fx_ui_atlas_glyph(fx_ui_atlas *a, const fx_font *face, uint16_t slot, uint16_t glyph, uint16_t size, fx_ui_atlas_entry *out) {
    return fx_ui_atlas_edge(a, face, slot, glyph, size, 0, out);
}

FX_UI_API int fx_ui_atlas_edge(fx_ui_atlas *a, const fx_font *face, uint16_t slot, uint16_t glyph, uint16_t size, uint16_t width, fx_ui_atlas_entry *out) {
    uint8_t edge = width < FX_UI_MOST_OUTLINE ? (uint8_t)width : FX_UI_MOST_OUTLINE;
    uint64_t key = ui_glyph_key(slot, glyph, size, 0, edge);
    uint32_t at = ui_wide_find(&a->index, key);
    if (at != UI_NONE) return *out = a->entries.items[at], 0;
    ui_scratch_reset(&a->scratch);
    const fx_font_allocator *memory = &a->scratch.memory;
    int status = 0;
    bool placed = false;
    if (fx_font_has_color(face, glyph) > 0) {
        fx_font_colored drawn = { 0 };
        int found = 0;
        status = fx_font_render_color(face, memory, glyph, (float)size, a->foreground, NULL, NULL, &drawn, &found);
        if (status == 0 && found)
            status = ui_atlas_put(a, drawn.pixels, drawn.width, drawn.height, drawn.left, drawn.top, drawn.advance, true, edge, out), placed = true;
        ui_scratch_realloc(&a->scratch, drawn.pixels, (size_t)drawn.width * drawn.height * 4, 0, 1);
        if (status == FX_FONT_OUT_OF_MEMORY || (placed && status)) return status;
    }
    if (!placed) {
        fx_font_rendered rendered = { 0 };
        if ((status = fx_font_render(face, memory, glyph, fx_font_scale_for(face, (float)size), &rendered))) return status;
        status = ui_atlas_put(a, rendered.pixels, rendered.width, rendered.height, rendered.left, rendered.top, rendered.advance, false, edge, out);
        ui_scratch_realloc(&a->scratch, rendered.pixels, (size_t)rendered.width * rendered.height, 0, 1);
        if (status) return status;
    }
    fx_ui_atlas_entry *kept = ui_more(a->entries);
    if (!kept || !ui_wide_put(&a->index, key, a->entries.len - 1)) return FX_FONT_OUT_OF_MEMORY;
    *kept = *out;
    return 0;
}

/* ---- Shapes --------------------------------------------------------------- */

static float ui_rounded_box(float px, float py, float half_w, float half_h, const float r[4]) {
    float radius = px > 0 ? (py < 0 ? r[1] : r[2]) : (py < 0 ? r[0] : r[3]);
    float qx = ui_abs(px) - half_w + radius, qy = ui_abs(py) - half_h + radius;
    float outside = sqrtf(ui_max(qx, 0) * ui_max(qx, 0) + ui_max(qy, 0) * ui_max(qy, 0));
    return ui_min(ui_max(qx, qy), 0) + outside - radius;
}

typedef struct ui_rounded { fx_ui_box box; float radii[4]; } ui_rounded;

static inline float ui_rounded_coverage(const ui_rounded *s, float x, float y) {
    float hw = s->box.width / 2, hh = s->box.height / 2;
    return ui_clamp(0.5f - ui_rounded_box(x - (s->box.x + hw), y - (s->box.y + hh), hw, hh, s->radii), 0, 1);
}

/* The pixels of a row a rounded box covers whole, or false. */
static bool ui_solid_span(const ui_rounded *s, float y, int32_t span[2]) {
    float top = y - s->box.y, bottom = ui_bottom(s->box) - y;
    if (top < 0.5f || bottom < 0.5f) return false;
    float left = s->box.x, right = ui_right(s->box);
    if (top < s->radii[0]) left = ui_max(left, s->box.x + s->radii[0]);
    if (bottom < s->radii[3]) left = ui_max(left, s->box.x + s->radii[3]);
    if (top < s->radii[1]) right = ui_min(right, ui_right(s->box) - s->radii[1]);
    if (bottom < s->radii[2]) right = ui_min(right, ui_right(s->box) - s->radii[2]);
    span[0] = ui_to_pixel(ceilf(left)), span[1] = ui_to_pixel(floorf(right));
    return span[1] > span[0];
}

typedef struct ui_shape { ui_rounded outer; bool has_hole; ui_rounded hole; } ui_shape;

static inline float ui_shape_coverage(const ui_shape *s, float x, float y) {
    float a = ui_rounded_coverage(&s->outer, x, y);
    if (a == 0) return 0;
    if (s->has_hole) a *= 1 - ui_rounded_coverage(&s->hole, x, y);
    return a;
}

typedef struct ui_paint { bool gradient, down; uint32_t solid; fx_ui_color from, to; } ui_paint;

static inline uint32_t ui_paint_at(const ui_paint *p, float across, float down) {
    if (!p->gradient) return p->solid;
    float t = ui_clamp(p->down ? down : across, 0, 1);
    return fx_ui_pack((fx_ui_color){ p->from.r + (p->to.r - p->from.r) * t, p->from.g + (p->to.g - p->from.g) * t,
                                     p->from.b + (p->to.b - p->from.b) * t, p->from.a + (p->to.a - p->from.a) * t });
}

typedef struct ui_inverse { float a, b, c, d, ox, oy; } ui_inverse;

static bool ui_inverse_of(const fx_ui_transform *t, ui_inverse *out) {
    float det = t->x_axis.x * t->y_axis.y - t->y_axis.x * t->x_axis.y;
    if (ui_abs(det) < 1e-12f) return false;
    *out = (ui_inverse){ t->y_axis.y / det, -t->y_axis.x / det, -t->x_axis.y / det, t->x_axis.x / det, t->origin.x, t->origin.y };
    return true;
}
static inline void ui_inverse_apply(const ui_inverse *i, float x, float y, float *lx, float *ly) {
    float mx = x - i->ox, my = y - i->oy;
    *lx = i->a * mx + i->b * my, *ly = i->c * mx + i->d * my;
}

static fx_ui_pixel_clip ui_turned_area(fx_ui_box box, const fx_ui_transform *t) {
    fx_math_vec2 corners[4] = { { box.x, box.y }, { ui_right(box), box.y }, { box.x, ui_bottom(box) }, { ui_right(box), ui_bottom(box) } };
    float lo_x = UI_INF, lo_y = UI_INF, hi_x = -UI_INF, hi_y = -UI_INF;
    for (int k = 0; k < 4; k++) {
        fx_math_vec2 p = ui_apply(t, corners[k]);
        lo_x = ui_min(lo_x, p.x), lo_y = ui_min(lo_y, p.y), hi_x = ui_max(hi_x, p.x), hi_y = ui_max(hi_y, p.y);
    }
    return (fx_ui_pixel_clip){ ui_to_pixel(floorf(lo_x) - 1), ui_to_pixel(floorf(lo_y) - 1), ui_to_pixel(ceilf(hi_x) + 1), ui_to_pixel(ceilf(hi_y) + 1) };
}

static void ui_fill_turned(const fx_ui_target *t, fx_ui_pixel_clip clip, const ui_shape *s, const fx_ui_transform *motion, const ui_paint *paint) {
    ui_inverse inv;
    if (!ui_inverse_of(motion, &inv)) return;
    fx_ui_pixel_clip area = ui_meet(clip, ui_turned_area(s->outer.box, motion));
    if (ui_clip_empty(area)) return;
    for (int32_t y = area.y0; y < area.y1; y++)
        for (int32_t x = area.x0; x < area.x1; x++) {
            float lx, ly;
            ui_inverse_apply(&inv, (float)x + 0.5f, (float)y + 0.5f, &lx, &ly);
            uint32_t cover = ui_coverage_byte(ui_shape_coverage(s, lx, ly));
            if (cover == 0) continue;
            ui_blend(&ui_scanline(t, y)[x], ui_paint_at(paint, (lx - s->outer.box.x) / s->outer.box.width, (ly - s->outer.box.y) / s->outer.box.height), cover);
        }
}

static void ui_fill_shape(const fx_ui_target *t, fx_ui_pixel_clip clip, const ui_shape *s, const fx_ui_transform *motion, const ui_paint *paint) {
    fx_ui_box box = s->outer.box;
    if (box.width <= 0 || box.height <= 0) return;
    if (!ui_is_identity(motion)) return ui_fill_turned(t, clip, s, motion, paint);
    fx_ui_pixel_clip area = ui_meet(clip, ui_around(box));
    if (ui_clip_empty(area)) return;
    float inv_w = 1 / box.width, inv_h = 1 / box.height;
    for (int32_t y = area.y0; y < area.y1; y++) {
        float cy = (float)y + 0.5f, down = (cy - box.y) * inv_h;
        int32_t skip[2], solid[2];
        bool has_skip = s->has_hole && ui_solid_span(&s->hole, cy, skip);
        bool has_solid = !s->has_hole && !paint->gradient && ui_solid_span(&s->outer, cy, solid);
        uint32_t *row = ui_scanline(t, y);
        for (int32_t x = area.x0; x < area.x1;) {
            if (has_skip && x >= skip[0] && x < skip[1]) {
                x = skip[1];
                continue;
            }
            if (has_solid && x >= solid[0] && x < solid[1]) {
                int32_t end = solid[1] < area.x1 ? solid[1] : area.x1;
                uint32_t colour = paint->solid;
                if (colour >> 24 == 255)
                    for (int32_t k = x; k < end; k++) row[k] = colour;
                else
                    for (int32_t k = x; k < end; k++) row[k] = ui_over(row[k], colour);
                x = end;
                continue;
            }
            float cx = (float)x + 0.5f;
            uint32_t cover = ui_coverage_byte(ui_shape_coverage(s, cx, cy));
            if (cover > 0) ui_blend(&row[x], ui_paint_at(paint, (cx - box.x) * inv_w, down), cover);
            x++;
        }
    }
}

static void ui_corner_array(fx_ui_corners c, float out[4]) { out[0] = c.top_left, out[1] = c.top_right, out[2] = c.bottom_right, out[3] = c.bottom_left; }

static void ui_draw_rectangle(const fx_ui_target *t, fx_ui_pixel_clip clip, const fx_ui_command *c) {
    const fx_ui_rectangle_command *r = &c->as.rectangle;
    ui_paint paint = r->has_gradient ? (ui_paint){ true, r->gradient.toward == FX_UI_TOWARD_DOWN, 0, r->color, r->gradient.to }
                                     : (ui_paint){ .solid = fx_ui_pack(r->color) };
    ui_shape s = { { c->box, { 0 } }, false, { { 0 }, { 0 } } };
    ui_corner_array(r->corner_radius, s.outer.radii);
    ui_fill_shape(t, clip, &s, &c->transform, &paint);
}

static void ui_draw_border(const fx_ui_target *t, fx_ui_pixel_clip clip, const fx_ui_command *c) {
    const fx_ui_border_command *line = &c->as.border;
    float left = line->width.left, right = line->width.right, top = line->width.top, bottom = line->width.bottom;
    float reach = line->position == FX_UI_BORDER_INSIDE ? 0 : line->position == FX_UI_BORDER_MIDDLE ? 0.5f : 1;
    fx_ui_box box = c->box;
    fx_ui_box outer = ui_box(box.x - left * reach, box.y - top * reach, box.width + (left + right) * reach, box.height + (top + bottom) * reach);
    float grow = ui_max(ui_max(left, right), ui_max(top, bottom)) * reach, radii[4];
    ui_corner_array(line->corner_radius, radii);
    if (grow > 0)
        for (int k = 0; k < 4; k++) radii[k] = radii[k] > 0 ? radii[k] + grow : 0;
    ui_shape s = { { outer, { radii[0], radii[1], radii[2], radii[3] } }, true,
                   { ui_box(outer.x + left, outer.y + top, ui_max(0, outer.width - left - right), ui_max(0, outer.height - top - bottom)),
                     { ui_max(0, radii[0] - ui_max(left, top)), ui_max(0, radii[1] - ui_max(right, top)), ui_max(0, radii[2] - ui_max(right, bottom)),
                       ui_max(0, radii[3] - ui_max(left, bottom)) } } };
    ui_paint paint = { .solid = fx_ui_pack(line->color) };
    ui_fill_shape(t, clip, &s, &c->transform, &paint);
}

static void ui_draw_shadow(const fx_ui_target *t, fx_ui_pixel_clip clip, const fx_ui_command *c) {
    const fx_ui_shadow_command *shade = &c->as.shadow;
    fx_ui_box box = c->box;
    if (box.width <= 0 || box.height <= 0) return;
    float sigma = ui_max(shade->blur / 2, 0.01f), reach = sigma * 3;
    fx_ui_box outer = ui_box(box.x - reach, box.y - reach, box.width + 2 * reach, box.height + 2 * reach);
    bool turned = !ui_is_identity(&c->transform);
    ui_inverse inv = { 0 };
    if (turned && !ui_inverse_of(&c->transform, &inv)) return;
    fx_ui_pixel_clip area = ui_meet(clip, turned ? ui_turned_area(outer, &c->transform) : ui_around(outer));
    if (ui_clip_empty(area)) return;
    ui_rounded shape = { box, { 0 } };
    ui_corner_array(shade->corner_radius, shape.radii);
    for (int k = 0; k < 4; k++) shape.radii[k] = ui_min(shape.radii[k], ui_min(box.width, box.height) / 2);
    bool has_caster = shade->caster.width > 0 && shade->caster.height > 0;
    ui_rounded caster = { shade->caster, { 0 } };
    ui_corner_array(shade->caster_radius, caster.radii);
    uint32_t ink = fx_ui_pack(shade->color);
    float steep = 1.702f / sigma, hw = box.width / 2, hh = box.height / 2;
    for (int32_t y = area.y0; y < area.y1; y++) {
        float cy = (float)y + 0.5f;
        int32_t skip[2];
        bool has_skip = has_caster && !turned && ui_solid_span(&caster, cy, skip);
        uint32_t *row = ui_scanline(t, y);
        for (int32_t x = area.x0; x < area.x1;) {
            if (has_skip && x >= skip[0] && x < skip[1]) {
                x = skip[1];
                continue;
            }
            float lx = (float)x + 0.5f, ly = cy;
            if (turned) ui_inverse_apply(&inv, lx, ly, &lx, &ly);
            float d = ui_rounded_box(lx - (box.x + hw), ly - (box.y + hh), hw, hh, shape.radii);
            float soft = 1 / (1 + ui_exp(steep * d));
            if (has_caster) soft *= 1 - ui_rounded_coverage(&caster, lx, ly);
            ui_blend(&row[x], ink, ui_coverage_byte(soft));
            x++;
        }
    }
}

/* ---- Pictures ------------------------------------------------------------- */

static inline uint32_t ui_lerp_pixel(uint32_t a, uint32_t b, uint32_t t) {
    if (t == 0) return a;
    if (t >= 256) return b;
    uint32_t s = 256 - t;
    uint32_t rb = (((a & 0x00FF00FF) * s + (b & 0x00FF00FF) * t) >> 8) & 0x00FF00FF;
    uint32_t ag = (((a >> 8) & 0x00FF00FF) * s + ((b >> 8) & 0x00FF00FF) * t) & 0xFF00FF00;
    return rb | ag;
}

static uint32_t ui_bilinear(const uint32_t *pixels, uint32_t width, uint32_t height, float u, float v) {
    float cu = ui_clamp(u, 0, (float)(width - 1)), cv = ui_clamp(v, 0, (float)(height - 1));
    uint32_t x0 = (uint32_t)floorf(cu), y0 = (uint32_t)floorf(cv);
    uint32_t x1 = x0 + 1 < width - 1 ? x0 + 1 : width - 1, y1 = y0 + 1 < height - 1 ? y0 + 1 : height - 1;
    uint32_t wx = (uint32_t)__builtin_roundf((cu - (float)x0) * 256), wy = (uint32_t)__builtin_roundf((cv - (float)y0) * 256);
    if (wx == 0 && wy == 0) return pixels[y0 * width + x0];
    uint32_t top = ui_lerp_pixel(pixels[y0 * width + x0], pixels[y0 * width + x1], wx);
    uint32_t bottom = ui_lerp_pixel(pixels[y1 * width + x0], pixels[y1 * width + x1], wx);
    return ui_lerp_pixel(top, bottom, wy);
}

static inline float ui_coverage_sample(const uint8_t *cov, uint32_t w, uint32_t h, int64_t x, int64_t y) {
    return x < 0 || y < 0 || x >= w || y >= h ? 0 : (float)cov[(size_t)y * w + (size_t)x];
}

static uint32_t ui_bilinear_coverage(const uint8_t *cov, uint32_t w, uint32_t h, float u, float v) {
    float x0f = floorf(u), y0f = floorf(v), fx = u - x0f, fy = v - y0f;
    int64_t x0 = (int64_t)x0f, y0 = (int64_t)y0f;
    float top = ui_coverage_sample(cov, w, h, x0, y0) * (1 - fx) + ui_coverage_sample(cov, w, h, x0 + 1, y0) * fx;
    float bottom = ui_coverage_sample(cov, w, h, x0, y0 + 1) * (1 - fx) + ui_coverage_sample(cov, w, h, x0 + 1, y0 + 1) * fx;
    return (uint32_t)__builtin_roundf(ui_clamp(top * (1 - fy) + bottom * fy, 0, 255));
}

static uint32_t ui_tint_pixel(uint32_t p, const float rgb[3], float a) {
    return (uint32_t)__builtin_roundf((float)(p >> 24) * a) << 24 | (uint32_t)__builtin_roundf((float)(p >> 16 & 0xFF) * rgb[0]) << 16 |
           (uint32_t)__builtin_roundf((float)(p >> 8 & 0xFF) * rgb[1]) << 8 | (uint32_t)__builtin_roundf((float)(p & 0xFF) * rgb[2]);
}

static void ui_draw_picture(const fx_ui_target *t, fx_ui_pixel_clip clip, const fx_ui_picture *image, fx_ui_box box, fx_ui_box source, fx_ui_color tint,
                            const float radii[4], const fx_ui_transform *motion) {
    if (box.width <= 0 || box.height <= 0) return;
    bool turned = !ui_is_identity(motion);
    ui_inverse inv = { 0 };
    if (turned && !ui_inverse_of(motion, &inv)) return;
    fx_ui_pixel_clip area = ui_meet(clip, turned ? ui_turned_area(box, motion) : ui_around(box));
    if (ui_clip_empty(area)) return;
    ui_rounded mask = { box, { radii[0], radii[1], radii[2], radii[3] } };
    float fw = (float)image->width, fh = (float)image->height;
    float step_u = source.width * fw / box.width, step_v = source.height * fh / box.height, start_u = source.x * fw, start_v = source.y * fh;
    bool tinted = tint.r != 1 || tint.g != 1 || tint.b != 1 || tint.a != 1;
    float tint_a = ui_clamp(tint.a, 0, 1);
    float tint_scale[3] = { ui_clamp(tint.r, 0, 1) * tint_a, ui_clamp(tint.g, 0, 1) * tint_a, ui_clamp(tint.b, 0, 1) * tint_a };
    for (int32_t y = area.y0; y < area.y1; y++)
        for (int32_t x = area.x0; x < area.x1; x++) {
            float lx = (float)x + 0.5f, ly = (float)y + 0.5f;
            if (turned) ui_inverse_apply(&inv, lx, ly, &lx, &ly);
            uint32_t cover = ui_coverage_byte(ui_rounded_coverage(&mask, lx, ly));
            if (cover == 0) continue;
            uint32_t texel = ui_bilinear(image->pixels, image->width, image->height, start_u + (lx - box.x) * step_u - 0.5f, start_v + (ly - box.y) * step_v - 0.5f);
            if (tinted) texel = ui_tint_pixel(texel, tint_scale, tint_a);
            ui_blend(&ui_scanline(t, y)[x], texel, cover);
        }
}

/* ---- Glyphs drawn --------------------------------------------------------- */


static void ui_blit_glyph(const fx_ui_target *t, fx_ui_pixel_clip clip, const ui_glyph *e, int32_t x, int32_t y, fx_ui_color colour, bool colored) {
    int32_t w = (int32_t)e->width, h = (int32_t)e->height;
    fx_ui_pixel_clip area = ui_meet(clip, (fx_ui_pixel_clip){ x, y, x + w, y + h });
    if (ui_clip_empty(area)) return;
    uint32_t ink = fx_ui_pack(colour), alpha = ui_coverage_byte(colour.a);
    for (int32_t row = area.y0; row < area.y1; row++) {
        size_t sy = (size_t)(row - y);
        uint32_t *line = ui_scanline(t, row);
        for (int32_t col = area.x0; col < area.x1; col++) {
            size_t i = sy * e->width + (size_t)(col - x);
            if (!e->colored) ui_blend(&line[col], ink, e->coverage[i]);
            else if (colored) {
                if (e->pixels[i] >> 24) ui_blend(&line[col], e->pixels[i], alpha);
            } else {
                ui_blend(&line[col], ink, e->pixels[i] >> 24);
            }
        }
    }
}

static void ui_sample_glyph(const fx_ui_target *t, fx_ui_pixel_clip clip, const ui_glyph *e, const float box[4], const fx_ui_transform *motion,
                            fx_ui_color colour, bool colored) {
    ui_inverse inv;
    if (!ui_inverse_of(motion, &inv)) return;
    fx_ui_pixel_clip area = ui_meet(clip, ui_turned_area(ui_box(box[0], box[1], box[2], box[3]), motion));
    if (ui_clip_empty(area)) return;
    uint32_t ink = fx_ui_pack(colour), alpha = ui_coverage_byte(colour.a);
    for (int32_t y = area.y0; y < area.y1; y++)
        for (int32_t x = area.x0; x < area.x1; x++) {
            float lx, ly;
            ui_inverse_apply(&inv, (float)x + 0.5f, (float)y + 0.5f, &lx, &ly);
            float u = lx - box[0] - 0.5f, v = ly - box[1] - 0.5f;
            if (u < -1 || v < -1 || u > box[2] || v > box[3]) continue;
            if (e->colored) {
                uint32_t p = ui_bilinear(e->pixels, e->width, e->height, u, v);
                ui_blend(&ui_scanline(t, y)[x], colored ? p : ink, colored ? alpha : p >> 24);
            } else {
                ui_blend(&ui_scanline(t, y)[x], ink, ui_bilinear_coverage(e->coverage, e->width, e->height, u, v));
            }
        }
}

/* ---- The renderer --------------------------------------------------------- */

struct fx_ui_raster {
    UI_VEC(const fx_font *) faces;
    UI_VEC(uint16_t) fallbacks;
    ui_glyphs glyphs;
    const fx_ui_picture *images;
    size_t image_count;
    double time;
    fx_ui_clocks clocks;
    UI_VEC(fx_ui_pixel_clip) clips;
};

FX_UI_API fx_ui_raster *fx_ui_raster_create(const fx_font *face) {
    fx_ui_raster *r = calloc(1, sizeof *r);
    if (!r || !ui_reserve(r->faces, 1)) return free(r), NULL;
    r->faces.items[r->faces.len++] = face;
    r->glyphs.budget = 16u << 20;
    r->glyphs.foreground[3] = 255;
    return r;
}

FX_UI_API void fx_ui_raster_destroy(fx_ui_raster *r) {
    if (!r) return;
    ui_glyphs_clear(&r->glyphs);
    ui_free(r->glyphs.items), ui_wide_free(&r->glyphs.index), free(r->glyphs.scratch.base);
    ui_free(r->faces), ui_free(r->fallbacks), ui_free(r->clips);
    ui_free(r->clocks.items), ui_map_free(&r->clocks.index);
    free(r);
}

FX_UI_API int fx_ui_raster_set_faces(fx_ui_raster *r, const fx_font *const *faces, size_t count) {
    if (!ui_reserve(r->faces, (uint32_t)count)) return FX_UI_OUT_OF_MEMORY;
    for (uint32_t slot = 0; slot < r->faces.len && slot <= 0xFFFF; slot++)
        if (slot >= count || faces[slot] != r->faces.items[slot]) ui_glyphs_forget(&r->glyphs, (uint16_t)slot);
    memcpy(r->faces.items, faces, count * sizeof *faces);
    r->faces.len = (uint32_t)count;
    return FX_UI_OK;
}

FX_UI_API int fx_ui_raster_set_fallbacks(fx_ui_raster *r, const uint16_t *slots, size_t count) {
    r->fallbacks.len = 0;
    if (!ui_reserve(r->fallbacks, (uint32_t)count)) return FX_UI_OUT_OF_MEMORY;
    memcpy(r->fallbacks.items, slots, count * sizeof *slots);
    r->fallbacks.len = (uint32_t)count;
    return FX_UI_OK;
}

FX_UI_API void fx_ui_raster_set_foreground(fx_ui_raster *r, const uint8_t rgba[4]) {
    memcpy(r->glyphs.foreground, rgba, 4);
    ui_glyphs_clear(&r->glyphs);
}
FX_UI_API void fx_ui_raster_forget_face(fx_ui_raster *r, uint16_t slot) { ui_glyphs_forget(&r->glyphs, slot); }
FX_UI_API void fx_ui_raster_set_images(fx_ui_raster *r, const fx_ui_picture *images, size_t count) { r->images = images, r->image_count = count; }
FX_UI_API void fx_ui_raster_set_time(fx_ui_raster *r, double seconds) { r->time = seconds; }

/* A run's letters, or the edges round them where `edge` says how wide. */
static int ui_draw_letters(fx_ui_raster *r, const fx_ui_target *t, fx_ui_pixel_clip clip, const fx_ui_command *c, uint8_t edge) {
    const fx_ui_text_command *run = &c->as.text;
    if (r->faces.len == 0) return 0;
    uint16_t slot = run->font < r->faces.len ? run->font : 0;
    const fx_font *face = r->faces.items[slot];
    const fx_font *chain[1 + FX_UI_MAX_FALLBACKS];
    uint16_t chain_slots[1 + FX_UI_MAX_FALLBACKS];
    chain[0] = face, chain_slots[0] = slot;
    size_t links = 1;
    for (uint32_t k = 0; k < r->fallbacks.len && links < 1 + FX_UI_MAX_FALLBACKS; k++) {
        uint16_t fallback = r->fallbacks.items[k];
        if (fallback == slot || fallback >= r->faces.len) continue;
        chain[links] = r->faces.items[fallback], chain_slots[links++] = fallback;
    }
    uint16_t size = run->font_size;
    float em = (float)size, spacing = (float)run->letter_spacing, scale = fx_font_scale_for(face, em);
    bool turned = !ui_is_identity(&c->transform);
    float top = c->box.y;
    if (run->line_height > 0) top += ((float)run->line_height - (fx_font_ascent(face, scale) - fx_font_descent(face, scale))) / 2;
    float baseline = __builtin_roundf(top + fx_font_ascent(face, scale)), pen = c->box.x;
    bool has_previous = false, has_cluster = false;
    fx_font_placed previous = { 0 }, placed;
    uint32_t at = run->first, cluster = 0;
    fx_font_run walk;
    fx_font_run_init(&walk, chain, links, (const uint8_t *)run->text, run->len);
    while (fx_font_run_next(&walk, &placed)) {
        const fx_font *glyph_face = chain[placed.face];
        if (has_previous && previous.face == placed.face) {
            int16_t kern = 0;
            if (fx_font_kern(glyph_face, previous.glyph, placed.glyph, &kern)) kern = 0;
            pen += (float)kern * fx_font_scale_for(glyph_face, em);
        }
        previous = placed, has_previous = true;
        if (has_cluster && cluster != placed.start) at++, pen += spacing;
        cluster = placed.start, has_cluster = true;
        fx_ui_moved moved = run->effect_count == 0 ? (fx_ui_moved){ { 0, 0 }, { 1, 1 }, 0, 1, false, false, { 0, 0, 0, 0 } }
                                                   : fx_ui_move(&r->clocks, r->time, run->effects, run->effect_count, (float)at, em);
        const ui_glyph *entry;
        int status;
        if (moved.hidden) {
            if ((status = ui_glyph_of(&r->glyphs, glyph_face, chain_slots[placed.face], placed.glyph, size, 0, 0, &entry))) return status;
            pen += entry->advance;
            continue;
        }
        fx_ui_color colour = ui_letter_color(run, &moved, edge);
        bool still = run->effect_count == 0 && !turned;
        float whole = floorf(pen), column = whole;
        uint8_t phase = still ? (uint8_t)__builtin_roundf((pen - whole) * UI_PHASES) : 0;
        if (phase == UI_PHASES) phase = 0, column += 1;
        if ((status = ui_glyph_of(&r->glyphs, glyph_face, chain_slots[placed.face], placed.glyph, size, phase, edge, &entry))) return status;
        float advance = entry->advance;
        if (entry->width == 0 || entry->height == 0 || ui_invisible(colour)) {
            pen += advance;
            continue;
        }
        bool colored = entry->colored && !run->silhouette;
        if (still) {
            ui_blit_glyph(t, clip, entry, ui_to_pixel(column) + entry->left, ui_to_pixel(baseline) - entry->top, colour, colored);
        } else {
            float box[4] = { pen + (float)entry->left, baseline - (float)entry->top, (float)entry->width, (float)entry->height };
            fx_ui_transform motion = ui_then(fx_ui_glyph_transform(box, &moved), c->transform);
            ui_sample_glyph(t, clip, entry, box, &motion, colour, colored);
        }
        pen += advance;
    }
    return 0;
}

/* The edges of all letters are behind all letters, so none hides a part of
 * the letter beside it. A shadow has one shape, its letters' edge and all. */
static int ui_draw_text(fx_ui_raster *r, const fx_ui_target *t, fx_ui_pixel_clip clip, const fx_ui_command *c) {
    const fx_ui_text_command *run = &c->as.text;
    uint8_t edge = ui_edge_of(run);
    int status = edge ? ui_draw_letters(r, t, clip, c, edge) : 0;
    return status || (edge && run->silhouette) ? status : ui_draw_letters(r, t, clip, c, 0);
}

static void ui_draw_image(fx_ui_raster *r, const fx_ui_target *t, fx_ui_pixel_clip clip, const fx_ui_command *c) {
    const fx_ui_image_command *picture = &c->as.image;
    fx_ui_box box = c->box;
    float radii[4];
    ui_corner_array(picture->corner_radius, radii);
    if (!ui_invisible(picture->background_color)) {
        ui_shape s = { { box, { radii[0], radii[1], radii[2], radii[3] } }, false, { { 0 }, { 0 } } };
        ui_paint paint = { .solid = fx_ui_pack(picture->background_color) };
        ui_fill_shape(t, clip, &s, &c->transform, &paint);
    }
    if (picture->texture >= r->image_count) return;
    const fx_ui_picture *image = &r->images[picture->texture];
    if (image->width == 0 || image->height == 0) return;
    fx_ui_box source = picture->source;
    if (!picture->has_nine_slice) return ui_draw_picture(t, clip, image, box, source, picture->tint, radii, &c->transform);
    const fx_ui_nine_slice *slice = &picture->nine_slice;
    float x[4], y[4], u[4], v[4];
    ui_split_span(box.x, box.width, slice->border.left, slice->border.right, x);
    ui_split_span(box.y, box.height, slice->border.top, slice->border.bottom, y);
    ui_split_span(source.x, source.width, source.width * ui_clamp(slice->source_left, 0, 1), source.width * ui_clamp(slice->source_right, 0, 1), u);
    ui_split_span(source.y, source.height, source.height * ui_clamp(slice->source_top, 0, 1), source.height * ui_clamp(slice->source_bottom, 0, 1), v);
    for (int row = 0; row < 3; row++)
        for (int col = 0; col < 3; col++) {
            fx_ui_box part = ui_box(x[col], y[row], x[col + 1] - x[col], y[row + 1] - y[row]);
            if (part.width <= 0 || part.height <= 0) continue;
            float corner[4];
            ui_nine_radii(radii, col, row, corner);
            ui_draw_picture(t, clip, image, part, ui_box(u[col], v[row], u[col + 1] - u[col], v[row + 1] - v[row]), picture->tint, corner, &c->transform);
        }
}

FX_UI_API int fx_ui_raster_draw(fx_ui_raster *r, const fx_ui_target *t, const fx_ui_command *commands, size_t count, const fx_ui_color *clear,
                                fx_ui_custom_draw_fn custom, void *context) {
    fx_ui_pixel_clip whole = ui_target_bounds(t);
    if (clear && !ui_clip_empty(whole)) {
        uint32_t colour = fx_ui_pack(*clear);
        for (int32_t y = whole.y0; y < whole.y1; y++) {
            uint32_t *row = ui_scanline(t, y);
            for (int32_t x = whole.x0; x < whole.x1; x++) row[x] = colour;
        }
    }
    r->clips.len = 0;
    fx_ui_pixel_clip clip = whole;
    for (size_t k = 0; k < count; k++) {
        const fx_ui_command *c = &commands[k];
        switch (c->kind) {
        case FX_UI_COMMAND_SCISSOR_START: {
            fx_ui_pixel_clip *kept = ui_more(r->clips);
            if (!kept) return FX_UI_OUT_OF_MEMORY;
            *kept = clip;
            clip = ui_meet(clip, ui_around(c->box));
            break;
        }
        case FX_UI_COMMAND_SCISSOR_END: clip = r->clips.len ? r->clips.items[--r->clips.len] : whole; break;
        case FX_UI_COMMAND_NONE: break;
        default: {
            if (ui_clip_empty(clip)) break;
            int status = 0;
            switch (c->kind) {
            case FX_UI_COMMAND_SHADOW: ui_draw_shadow(t, clip, c); break;
            case FX_UI_COMMAND_RECTANGLE: ui_draw_rectangle(t, clip, c); break;
            case FX_UI_COMMAND_BORDER: ui_draw_border(t, clip, c); break;
            case FX_UI_COMMAND_TEXT: status = ui_draw_text(r, t, clip, c); break;
            case FX_UI_COMMAND_IMAGE: ui_draw_image(r, t, clip, c); break;
            case FX_UI_COMMAND_CUSTOM: status = custom ? custom(context, c, clip, t) : 0; break;
            default: break;
            }
            if (status) return status;
        }
        }
    }
    return FX_UI_OK;
}

/* ---- The batcher ---------------------------------------------------------- */

struct fx_ui_batcher {
    UI_VEC(const fx_font *) faces;
    UI_VEC(uint16_t) fallbacks;
    fx_ui_atlas *atlas;
    const uint64_t *textures;
    size_t texture_count;
    double time;
    fx_ui_clocks clocks;
    UI_VEC(fx_ui_instance) instances;
    UI_VEC(fx_ui_batch) batches;
    UI_VEC(fx_ui_scissor) clips;
};

/* What is bound: nothing yet, the atlas, or a picture's texture. */
typedef struct ui_bound { uint8_t state; uint64_t texture; } ui_bound;
enum { UI_BOUND_NONE, UI_BOUND_ATLAS, UI_BOUND_TEXTURE };

FX_UI_API fx_ui_batcher *fx_ui_batcher_create(const fx_font *face, uint32_t atlas_size) {
    fx_ui_batcher *b = calloc(1, sizeof *b);
    if (!b || !ui_reserve(b->faces, 1) || !(b->atlas = fx_ui_atlas_create(atlas_size ? atlas_size : 1024, atlas_size ? atlas_size : 1024)))
        return fx_ui_batcher_destroy(b), NULL;
    b->faces.items[b->faces.len++] = face;
    return b;
}

FX_UI_API void fx_ui_batcher_destroy(fx_ui_batcher *b) {
    if (!b) return;
    fx_ui_atlas_destroy(b->atlas);
    ui_free(b->faces), ui_free(b->fallbacks), ui_free(b->instances), ui_free(b->batches), ui_free(b->clips);
    ui_free(b->clocks.items), ui_map_free(&b->clocks.index);
    free(b);
}

FX_UI_API int fx_ui_batcher_set_faces(fx_ui_batcher *b, const fx_font *const *faces, size_t count) {
    if (!ui_reserve(b->faces, (uint32_t)count)) return FX_UI_OUT_OF_MEMORY;
    for (uint32_t slot = 0; slot < b->faces.len && slot <= 0xFFFF; slot++)
        if (slot >= count || faces[slot] != b->faces.items[slot]) fx_ui_atlas_forget(b->atlas, (uint16_t)slot);
    memcpy(b->faces.items, faces, count * sizeof *faces);
    b->faces.len = (uint32_t)count;
    return FX_UI_OK;
}

FX_UI_API int fx_ui_batcher_set_fallbacks(fx_ui_batcher *b, const uint16_t *slots, size_t count) {
    b->fallbacks.len = 0;
    if (!ui_reserve(b->fallbacks, (uint32_t)count)) return FX_UI_OUT_OF_MEMORY;
    memcpy(b->fallbacks.items, slots, count * sizeof *slots);
    b->fallbacks.len = (uint32_t)count;
    return FX_UI_OK;
}

FX_UI_API void fx_ui_batcher_forget_face(fx_ui_batcher *b, uint16_t slot) { fx_ui_atlas_forget(b->atlas, slot); }
FX_UI_API void fx_ui_batcher_set_time(fx_ui_batcher *b, double seconds) { b->time = seconds; }
FX_UI_API void fx_ui_batcher_set_textures(fx_ui_batcher *b, const uint64_t *textures, size_t count) { b->textures = textures, b->texture_count = count; }
FX_UI_API fx_ui_atlas *fx_ui_batcher_atlas(fx_ui_batcher *b) { return b->atlas; }
FX_UI_API const fx_ui_instance *fx_ui_batcher_instances(const fx_ui_batcher *b, size_t *count) { return *count = b->instances.len, b->instances.items; }
FX_UI_API const fx_ui_batch *fx_ui_batcher_batches(const fx_ui_batcher *b, size_t *count) { return *count = b->batches.len, b->batches.items; }

static inline void ui_four(float out[4], float a, float b, float c, float d) { out[0] = a, out[1] = b, out[2] = c, out[3] = d; }
static inline void ui_colour_array(float out[4], fx_ui_color c) { ui_four(out, c.r, c.g, c.b, c.a); }

static fx_ui_instance ui_instance(const float rect[4], fx_ui_color colour, const float radii[4], const float uv[4], const fx_ui_transform *t,
                                  float border, float kind) {
    fx_ui_instance i = { .border = border, .kind = kind, .origin = { t->origin.x, t->origin.y } };
    memcpy(i.rect, rect, sizeof i.rect);
    ui_colour_array(i.color, colour);
    if (radii) memcpy(i.radii, radii, sizeof i.radii);
    if (uv) memcpy(i.uv, uv, sizeof i.uv);
    ui_four(i.motion, t->x_axis.x, t->x_axis.y, t->y_axis.x, t->y_axis.y);
    return i;
}

static bool ui_push(fx_ui_batcher *b, fx_ui_instance i) {
    fx_ui_instance *slot = ui_more(b->instances);
    if (slot) *slot = i;
    return slot != NULL;
}

static bool ui_close_batch(fx_ui_batcher *b, uint32_t *first, const fx_ui_scissor *scissor, ui_bound bound) {
    uint32_t now = b->instances.len;
    if (now > *first) {
        fx_ui_batch *batch = ui_more(b->batches);
        if (!batch) return false;
        *batch = (fx_ui_batch){ *first, now - *first, scissor != NULL, bound.state == UI_BOUND_TEXTURE, scissor ? *scissor : (fx_ui_scissor){ 0 },
                                bound.state == UI_BOUND_TEXTURE ? bound.texture : 0, UI_NONE };
    }
    *first = now;
    return true;
}

static fx_ui_scissor ui_scissor_within(const fx_ui_scissor *outer, fx_ui_box box, float width, float height) {
    float x0 = ui_max(0, floorf(box.x)), y0 = ui_max(0, floorf(box.y)), x1 = ui_min(width, ceilf(ui_right(box))), y1 = ui_min(height, ceilf(ui_bottom(box)));
    if (outer) {
        x0 = ui_max(x0, (float)outer->x), y0 = ui_max(y0, (float)outer->y);
        x1 = ui_min(x1, (float)outer->x + (float)outer->width), y1 = ui_min(y1, (float)outer->y + (float)outer->height);
    }
    return (fx_ui_scissor){ (int32_t)x0, (int32_t)y0, (uint32_t)ui_max(0, x1 - x0), (uint32_t)ui_max(0, y1 - y0) };
}

static bool ui_add_glyph(fx_ui_batcher *b, const float box[4], const float uv[4], const fx_ui_transform *t, fx_ui_color colour, bool colored) {
    if (colored) return ui_push(b, ui_instance(box, (fx_ui_color){ 1, 1, 1, colour.a }, NULL, uv, t, 0, FX_UI_INSTANCE_COLOR_GLYPH));
    return ui_push(b, ui_instance(box, colour, NULL, uv, t, 0, FX_UI_INSTANCE_GLYPH));
}

/* How far a letter's box goes beyond its picture, into the empty pixel that is
 * round it in the atlas. A letter mostly stands between two pixels, and what
 * its last column has of the next one would be cut off with the picture. */
#define UI_ROUND_LETTER 0.5f

/* A run's letters, or the edges round them where `edge` says how wide. */
static int ui_add_letters(fx_ui_batcher *b, const fx_ui_command *c, uint8_t edge) {
    const fx_ui_text_command *run = &c->as.text;
    if (b->faces.len == 0) return 0;
    uint16_t slot = run->font < b->faces.len ? run->font : 0;
    const fx_font *face = b->faces.items[slot];
    const fx_font *chain[1 + FX_UI_MAX_FALLBACKS];
    uint16_t chain_slots[1 + FX_UI_MAX_FALLBACKS];
    chain[0] = face, chain_slots[0] = slot;
    size_t links = 1;
    for (uint32_t k = 0; k < b->fallbacks.len && links < 1 + FX_UI_MAX_FALLBACKS; k++) {
        uint16_t fallback = b->fallbacks.items[k];
        if (fallback == slot || fallback >= b->faces.len) continue;
        chain[links] = b->faces.items[fallback], chain_slots[links++] = fallback;
    }
    uint16_t size = run->font_size;
    float em = (float)size, scale = fx_font_scale_for(face, em), top = c->box.y;
    if (run->line_height > 0) top += ((float)run->line_height - (fx_font_ascent(face, scale) - fx_font_descent(face, scale))) / 2;
    float baseline = __builtin_roundf(top + fx_font_ascent(face, scale)), spacing = (float)run->letter_spacing, pen = c->box.x;
    bool has_previous = false, has_cluster = false;
    fx_font_placed previous = { 0 }, placed;
    uint32_t at = run->first, cluster = 0;
    fx_font_run walk;
    fx_font_run_init(&walk, chain, links, (const uint8_t *)run->text, run->len);
    while (fx_font_run_next(&walk, &placed)) {
        const fx_font *glyph_face = chain[placed.face];
        if (has_previous && previous.face == placed.face) {
            int16_t kern = 0;
            if (fx_font_kern(glyph_face, previous.glyph, placed.glyph, &kern)) kern = 0;
            pen += (float)kern * fx_font_scale_for(glyph_face, em);
        }
        previous = placed, has_previous = true;
        if (has_cluster && cluster != placed.start) at++, pen += spacing;
        cluster = placed.start, has_cluster = true;
        fx_ui_atlas_entry entry;
        int status = fx_ui_atlas_edge(b->atlas, glyph_face, chain_slots[placed.face], placed.glyph, size, edge, &entry);
        if (status) return status;
        bool colored = entry.colored && !run->silhouette;
        float advance = entry.advance;
        if (entry.width == 0 || entry.height == 0) {
            pen += advance;
            continue;
        }
        float width = (float)entry.width, height = (float)entry.height;
        float box[4] = { pen + (float)entry.left - UI_ROUND_LETTER, baseline - (float)entry.top - UI_ROUND_LETTER, width + 2 * UI_ROUND_LETTER,
                         height + 2 * UI_ROUND_LETTER };
        float u = (entry.u1 - entry.u0) / width * UI_ROUND_LETTER, v = (entry.v1 - entry.v0) / height * UI_ROUND_LETTER;
        float uv[4] = { entry.u0 - u, entry.v0 - v, entry.u1 + u, entry.v1 + v };
        pen += advance;
        if (run->effect_count == 0) {
            if (!ui_add_glyph(b, box, uv, &c->transform, edge ? run->outline.color : run->color, colored)) return FX_UI_OUT_OF_MEMORY;
            continue;
        }
        fx_ui_moved moved = fx_ui_move(&b->clocks, b->time, run->effects, run->effect_count, (float)at, em);
        if (moved.hidden) continue;
        fx_ui_color colour = ui_letter_color(run, &moved, edge);
        if (ui_invisible(colour)) continue;
        fx_ui_transform both = ui_then(fx_ui_glyph_transform(box, &moved), c->transform);
        if (!ui_add_glyph(b, box, uv, &both, colour, colored)) return FX_UI_OUT_OF_MEMORY;
    }
    return 0;
}

/* As ui_draw_text: the edges first. */
static int ui_add_text(fx_ui_batcher *b, const fx_ui_command *c) {
    const fx_ui_text_command *run = &c->as.text;
    uint8_t edge = ui_edge_of(run);
    int status = edge ? ui_add_letters(b, c, edge) : 0;
    return status || (edge && run->silhouette) ? status : ui_add_letters(b, c, 0);
}

static fx_ui_instance ui_border_instance(const fx_ui_command *c) {
    const fx_ui_border_command *line = &c->as.border;
    float left = line->width.left, right = line->width.right, top = line->width.top, bottom = line->width.bottom;
    float reach = line->position == FX_UI_BORDER_INSIDE ? 0 : line->position == FX_UI_BORDER_MIDDLE ? 0.5f : 1;
    float grow = ui_max(ui_max(left, right), ui_max(top, bottom)) * reach, radii[4];
    ui_corner_array(line->corner_radius, radii);
    if (grow > 0)
        for (int k = 0; k < 4; k++) radii[k] = radii[k] > 0 ? radii[k] + grow : 0;
    fx_ui_box box = c->box;
    float rect[4] = { box.x - left * reach, box.y - top * reach, box.width + (left + right) * reach, box.height + (top + bottom) * reach };
    fx_ui_instance i = ui_instance(rect, line->color, radii, NULL, &c->transform, ui_max(ui_max(left, right), ui_max(top, bottom)), FX_UI_INSTANCE_SHAPE);
    ui_four(i.fade, left, top, right, bottom);
    return i;
}

static fx_ui_instance ui_shadow_instance(const fx_ui_command *c) {
    const fx_ui_shadow_command *shade = &c->as.shadow;
    fx_ui_box box = c->box, caster = shade->caster;
    float sigma = ui_max(shade->blur / 2, 0.01f), reach = sigma * 3, radii[4];
    ui_corner_array(shade->corner_radius, radii);
    for (int k = 0; k < 4; k++) radii[k] = ui_min(radii[k], ui_min(box.width, box.height) / 2);
    bool has_caster = caster.width > 0 && caster.height > 0;
    float rect[4] = { box.x - reach, box.y - reach, box.width + 2 * reach, box.height + 2 * reach };
    float uv[4] = { 0 };
    if (has_caster)
        ui_four(uv, caster.x + caster.width / 2 - (box.x + box.width / 2), caster.y + caster.height / 2 - (box.y + box.height / 2), caster.width / 2,
                caster.height / 2);
    fx_ui_instance i = ui_instance(rect, shade->color, radii, uv, &c->transform, sigma, FX_UI_INSTANCE_SHADOW);
    if (has_caster) ui_corner_array(shade->caster_radius, i.fade);
    return i;
}

static bool ui_add_image(fx_ui_batcher *b, const fx_ui_command *c) {
    const fx_ui_image_command *picture = &c->as.image;
    fx_ui_box box = c->box, source = picture->source;
    float radii[4];
    ui_corner_array(picture->corner_radius, radii);
    if (!picture->has_nine_slice) {
        float rect[4] = { box.x, box.y, box.width, box.height }, uv[4] = { source.x, source.y, ui_right(source), ui_bottom(source) };
        return ui_push(b, ui_instance(rect, picture->tint, radii, uv, &c->transform, 0, FX_UI_INSTANCE_IMAGE));
    }
    const fx_ui_nine_slice *slice = &picture->nine_slice;
    float x[4], y[4], u[4], v[4];
    ui_split_span(box.x, box.width, slice->border.left, slice->border.right, x);
    ui_split_span(box.y, box.height, slice->border.top, slice->border.bottom, y);
    ui_split_span(source.x, source.width, source.width * ui_clamp(slice->source_left, 0, 1), source.width * ui_clamp(slice->source_right, 0, 1), u);
    ui_split_span(source.y, source.height, source.height * ui_clamp(slice->source_top, 0, 1), source.height * ui_clamp(slice->source_bottom, 0, 1), v);
    for (int row = 0; row < 3; row++)
        for (int col = 0; col < 3; col++) {
            float width = x[col + 1] - x[col], height = y[row + 1] - y[row];
            if (width <= 0 || height <= 0) continue;
            float rect[4] = { x[col], y[row], width, height }, uv[4] = { u[col], v[row], u[col + 1], v[row + 1] }, corner[4];
            ui_nine_radii(radii, col, row, corner);
            if (!ui_push(b, ui_instance(rect, picture->tint, corner, uv, &c->transform, 0, FX_UI_INSTANCE_IMAGE))) return false;
        }
    return true;
}

static int ui_build_once(fx_ui_batcher *b, const fx_ui_command *commands, size_t count, float width, float height) {
    b->instances.len = b->batches.len = b->clips.len = 0;
    uint32_t first = 0;
    /* The scissor is copied out of `clips`, which may move as it grows. */
    fx_ui_scissor current = { 0 };
    const fx_ui_scissor *scissor = NULL;
    ui_bound bound = { UI_BOUND_NONE, 0 };
    for (size_t k = 0; k < count; k++) {
        const fx_ui_command *c = &commands[k];
        bool fits = true;
        switch (c->kind) {
        case FX_UI_COMMAND_SCISSOR_START: {
            fx_ui_scissor *clip = ui_close_batch(b, &first, scissor, bound) ? ui_more(b->clips) : NULL;
            if (!clip) return FX_UI_OUT_OF_MEMORY;
            *clip = current = ui_scissor_within(scissor, c->box, width, height);
            scissor = &current;
            break;
        }
        case FX_UI_COMMAND_SCISSOR_END:
            fits = ui_close_batch(b, &first, scissor, bound);
            if (b->clips.len) b->clips.len--;
            if (b->clips.len) current = b->clips.items[b->clips.len - 1];
            scissor = b->clips.len ? &current : NULL;
            break;
        case FX_UI_COMMAND_RECTANGLE: {
            const fx_ui_rectangle_command *fill = &c->as.rectangle;
            float rect[4] = { c->box.x, c->box.y, c->box.width, c->box.height }, radii[4], uv[4] = { 0 };
            ui_corner_array(fill->corner_radius, radii);
            if (fill->has_gradient) uv[fill->gradient.toward == FX_UI_TOWARD_DOWN] = 1;
            fx_ui_instance i = ui_instance(rect, fill->color, radii, uv, &c->transform, 0, FX_UI_INSTANCE_SHAPE);
            ui_colour_array(i.fade, fill->has_gradient ? fill->gradient.to : fill->color);
            fits = ui_push(b, i);
            break;
        }
        case FX_UI_COMMAND_SHADOW: fits = c->box.width <= 0 || c->box.height <= 0 || ui_push(b, ui_shadow_instance(c)); break;
        case FX_UI_COMMAND_BORDER: fits = ui_push(b, ui_border_instance(c)); break;
        case FX_UI_COMMAND_TEXT: {
            if (bound.state == UI_BOUND_TEXTURE && !ui_close_batch(b, &first, scissor, bound)) return FX_UI_OUT_OF_MEMORY;
            bound = (ui_bound){ UI_BOUND_ATLAS, 0 };
            int status = ui_add_text(b, c);
            if (status) return status;
            break;
        }
        case FX_UI_COMMAND_IMAGE: {
            const fx_ui_image_command *picture = &c->as.image;
            if (!ui_invisible(picture->background_color)) {
                float rect[4] = { c->box.x, c->box.y, c->box.width, c->box.height }, radii[4];
                ui_corner_array(picture->corner_radius, radii);
                if (!ui_push(b, ui_instance(rect, picture->background_color, radii, NULL, &c->transform, 0, FX_UI_INSTANCE_SHAPE)))
                    return FX_UI_OUT_OF_MEMORY;
            }
            if (picture->texture >= b->texture_count) break;
            ui_bound wanted = { UI_BOUND_TEXTURE, b->textures[picture->texture] };
            if (bound.state != UI_BOUND_NONE && (bound.state != wanted.state || bound.texture != wanted.texture) &&
                !ui_close_batch(b, &first, scissor, bound))
                return FX_UI_OUT_OF_MEMORY;
            bound = wanted;
            fits = ui_add_image(b, c);
            break;
        }
        case FX_UI_COMMAND_CUSTOM: {
            fx_ui_batch *batch = ui_close_batch(b, &first, scissor, bound) ? ui_more(b->batches) : NULL;
            if (!batch) return FX_UI_OUT_OF_MEMORY;
            *batch = (fx_ui_batch){ first, 0, scissor != NULL, false, scissor ? *scissor : (fx_ui_scissor){ 0 }, 0, (uint32_t)k };
            bound = (ui_bound){ UI_BOUND_NONE, 0 };
            break;
        }
        default: break;
        }
        if (!fits) return FX_UI_OUT_OF_MEMORY;
    }
    return ui_close_batch(b, &first, scissor, bound) ? FX_UI_OK : FX_UI_OUT_OF_MEMORY;
}

FX_UI_API int fx_ui_batcher_build(fx_ui_batcher *b, const fx_ui_command *commands, size_t count, float width, float height) {
    int status = ui_build_once(b, commands, count, width, height);
    if (status != FX_UI_ATLAS_FULL) return status;
    fx_ui_atlas_clear(b->atlas);
    return ui_build_once(b, commands, count, width, height);
}
