/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Geometry, colour, the id hash and the text measuring every pass leans on. */

#include "fluxion_ui_internal.h"

/* ---- Geometry ------------------------------------------------------------- */

/* Back through a turn, a mirror and a uniform scale: the axes are
 * perpendicular and as long as each other. */
static fx_math_vec2 ui_unapply(const fx_ui_transform *t, fx_math_vec2 p) {
    float squared = t->x_axis.x * t->x_axis.x + t->x_axis.y * t->x_axis.y;
    if (squared == 0) return (fx_math_vec2){ UI_INF, UI_INF };
    fx_math_vec2 m = { p.x - t->origin.x, p.y - t->origin.y };
    return (fx_math_vec2){ (t->x_axis.x * m.x + t->x_axis.y * m.y) / squared, (t->y_axis.x * m.x + t->y_axis.y * m.y) / squared };
}

/* This motion and then `outer`. */
static fx_ui_transform ui_then(fx_ui_transform s, fx_ui_transform o) {
    return (fx_ui_transform){
        { o.x_axis.x * s.x_axis.x + o.y_axis.x * s.x_axis.y, o.x_axis.y * s.x_axis.x + o.y_axis.y * s.x_axis.y },
        { o.x_axis.x * s.y_axis.x + o.y_axis.x * s.y_axis.y, o.x_axis.y * s.y_axis.x + o.y_axis.y * s.y_axis.y },
        ui_apply(&o, s.origin),
    };
}

/* A mirror and then a turn, about `pivot`. */
static fx_ui_transform ui_about(fx_math_vec2 pivot, float radians, bool flip_x, bool flip_y) {
    float c = ui_cos(radians), s = ui_sin(radians), sx = flip_x ? -1.0f : 1.0f, sy = flip_y ? -1.0f : 1.0f;
    fx_math_vec2 x = { c * sx, s * sx }, y = { -s * sy, c * sy };
    return (fx_ui_transform){ x, y, { pivot.x - (x.x * pivot.x + y.x * pivot.y), pivot.y - (x.y * pivot.x + y.y * pivot.y) } };
}

static fx_ui_corners ui_clamp_corners(fx_ui_corners r, float w, float h) {
    float limit = ui_min(w, h) / 2;
    return (fx_ui_corners){ ui_clamp(r.top_left, 0, limit), ui_clamp(r.top_right, 0, limit), ui_clamp(r.bottom_right, 0, limit),
                            ui_clamp(r.bottom_left, 0, limit) };
}

/* ---- Colour --------------------------------------------------------------- */

FX_UI_API fx_ui_color fx_ui_hex(uint32_t v) {
    return (fx_ui_color){ (float)(v >> 16 & 0xFF) / 255.0f, (float)(v >> 8 & 0xFF) / 255.0f, (float)(v & 0xFF) / 255.0f, 1 };
}

FX_UI_API fx_ui_color fx_ui_hexa(uint32_t v) {
    return (fx_ui_color){ (float)(v >> 24 & 0xFF) / 255.0f, (float)(v >> 16 & 0xFF) / 255.0f, (float)(v >> 8 & 0xFF) / 255.0f,
                          (float)(v & 0xFF) / 255.0f };
}

FX_UI_API fx_ui_color fx_ui_bytes(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    return (fx_ui_color){ (float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f, (float)a / 255.0f };
}

/* @mod's floored remainder. */
static float ui_mod(float a, float b) {
    float r = fmodf(a, b);
    return r != 0 && (r < 0) != (b < 0) ? r + b : r;
}

/* Linear light to sRGB's curve, not a plain gamma. */
static float ui_to_srgb(float linear) {
    float v = ui_clamp(linear, 0, 1);
    return ui_clamp(v <= 0.0031308f ? v * 12.92f : 1.055f * ui_pow(v, 1.0f / 2.4f) - 0.055f, 0, 1);
}

FX_UI_API fx_ui_color fx_ui_oklch(float l_in, float c_in, float h_degrees) {
    float l = ui_clamp(l_in, 0, 1), c = ui_max(c_in, 0), h = ui_mod(h_degrees, 360) * 0.017453292519943295f;
    float a = c * ui_cos(h), b = c * ui_sin(h);
    float l_ = l + 0.39633778f * a + 0.21580376f * b;
    float m_ = l - 0.105561346f * a - 0.06385417f * b;
    float s_ = l - 0.08948418f * a - 1.2914855f * b;
    float l3 = l_ * l_ * l_, m3 = m_ * m_ * m_, s3 = s_ * s_ * s_;
    return (fx_ui_color){ ui_to_srgb(4.0767417f * l3 - 3.3077116f * m3 + 0.23096994f * s3),
                          ui_to_srgb(-1.268438f * l3 + 2.6097574f * m3 - 0.34131938f * s3),
                          ui_to_srgb(-0.0041960863f * l3 - 0.7034186f * m3 + 1.7076147f * s3), 1 };
}

FX_UI_API fx_ui_color fx_ui_hsv(float h, float s, float v, float a) {
    float hue = ui_mod(h, 1) * 6, sat = ui_clamp(s, 0, 1), val = ui_clamp(v, 0, 1);
    float floored = floorf(hue);
    uint32_t sector = floored >= 5 ? 5 : (uint32_t)floored;
    float f = hue - (float)sector, p = val * (1 - sat), q = val * (1 - sat * f), t = val * (1 - sat * (1 - f));
    float c[6][3] = { { val, t, p }, { q, val, p }, { p, val, t }, { p, q, val }, { t, p, val }, { val, p, q } };
    return (fx_ui_color){ c[sector][0], c[sector][1], c[sector][2], ui_clamp(a, 0, 1) };
}

FX_UI_API void fx_ui_to_hsv(fx_ui_color color, float hsv[3]) {
    float r = ui_clamp(color.r, 0, 1), g = ui_clamp(color.g, 0, 1), b = ui_clamp(color.b, 0, 1);
    float most = ui_max(r, ui_max(g, b)), least = ui_min(r, ui_min(g, b)), spread = most - least;
    float s = most > 0 ? spread / most : 0;
    float h = 0;
    if (spread > 0) {
        h = most == r ? (g - b) / spread : most == g ? 2 + (b - r) / spread : 4 + (r - g) / spread;
        h /= 6;
        if (h < 0) h += 1;
    }
    hsv[0] = h, hsv[1] = s, hsv[2] = most;
}

FX_UI_API fx_ui_color fx_ui_lerp(fx_ui_color f, fx_ui_color t, float x) {
    return (fx_ui_color){ f.r + (t.r - f.r) * x, f.g + (t.g - f.g) * x, f.b + (t.b - f.b) * x, f.a + (t.a - f.a) * x };
}

/* ---- The id hash: Zig's std.hash.Wyhash, so names hash as they did -------- */

static inline uint64_t ui_read64(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
static inline uint64_t ui_read32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline void ui_mum(uint64_t *a, uint64_t *b) {
    __uint128_t x = (__uint128_t)*a * *b;
    *a = (uint64_t)x;
    *b = (uint64_t)(x >> 64);
}
static inline uint64_t ui_mix(uint64_t a, uint64_t b) { ui_mum(&a, &b); return a ^ b; }

static uint64_t ui_wyhash(uint64_t seed, const void *bytes, size_t len) {
    static const uint64_t secret[4] = { 0xa0761d6478bd642full, 0xe7037ed1a0b428dbull, 0x8ebc6af09c88c6e3ull, 0x589965cc75374cc3ull };
    const uint8_t *in = bytes;
    uint64_t state[3], a, b;
    state[0] = state[1] = state[2] = seed ^ ui_mix(seed ^ secret[0], secret[1]);
    if (len <= 16) {
        if (len >= 4) {
            size_t end = len - 4, quarter = (len >> 3) << 2;
            a = ui_read32(in) << 32 | ui_read32(in + quarter);
            b = ui_read32(in + end) << 32 | ui_read32(in + end - quarter);
        } else if (len > 0) {
            a = (uint64_t)in[0] << 16 | (uint64_t)in[len >> 1] << 8 | in[len - 1];
            b = 0;
        } else {
            a = b = 0;
        }
    } else {
        size_t i = 0;
        if (len >= 48) {
            for (; i + 48 < len; i += 48)
                for (int k = 0; k < 3; k++)
                    state[k] = ui_mix(ui_read64(in + i + 16 * k) ^ secret[k + 1], ui_read64(in + i + 16 * k + 8) ^ state[k]);
            state[0] ^= state[1] ^ state[2];
        }
        for (; i + 16 < len; i += 16) state[0] = ui_mix(ui_read64(in + i) ^ secret[1], ui_read64(in + i + 8) ^ state[0]);
        a = ui_read64(in + len - 16);
        b = ui_read64(in + len - 8);
    }
    a ^= secret[1];
    b ^= state[0];
    ui_mum(&a, &b);
    return ui_mix(a ^ secret[0] ^ len, b ^ secret[1]);
}

FX_UI_API uint32_t fx_ui_identify(fx_ui_str name) { return (uint32_t)ui_wyhash(0xF1D00000001ull, name.ptr, name.len); }

/* ---- Text ----------------------------------------------------------------- */

static bool ui_next_word(ui_words *w, ui_word *out) {
    const char *run = w->run;
    if (w->at >= w->len) return false;
    if (run[w->at] == '\n') {
        *out = (ui_word){ w->at++, 0, 0, 0, true };
        return true;
    }
    uint32_t start = w->at;
    while (w->at < w->len && run[w->at] != ' ' && run[w->at] != '\n') w->at++;
    uint32_t end = w->at;
    while (w->at < w->len && run[w->at] == ' ') w->at++;
    *out = (ui_word){
        start, end - start,
        end > start ? ui_measure(w->measurer, run + start, end - start, w->style).width : 0,
        w->at > end ? ui_measure(w->measurer, run + end, w->at - end, w->style).width : 0,
        false,
    };
    return true;
}

static float ui_unwrapped_width(const char *run, size_t len, const ui_style *style, const ui_measurer *m) {
    const char *nl = ui_find_byte(run, '\n', len);
    if (!nl) return ui_measure(m, run, len, style).width;
    float widest = 0;
    for (size_t from = 0;;) {
        const char *end = ui_find_byte(run + from, '\n', len - from);
        size_t to = end ? (size_t)(end - run) : len;
        widest = ui_max(widest, ui_measure(m, run + from, to - from, style).width);
        if (!end) return widest;
        from = to + 1;
    }
}

/* The narrowest a run can be: its widest word, but never wider than an em. */
static float ui_narrowest(const char *run, size_t len, const ui_style *style, const ui_measurer *m) {
    float em = (float)style->font_size;
    if (style->wrap != FX_UI_WRAP_WORDS) return ui_min(ui_unwrapped_width(run, len, style, m), em);
    float widest = 0;
    ui_words words = { run, len, style, m, 0 };
    for (ui_word word; ui_next_word(&words, &word);) widest = ui_max(widest, word.width);
    return ui_min(widest, em);
}

static size_t ui_shown_len(const char *run, size_t len, const ui_style *style) {
    if (style->wrap != FX_UI_WRAP_NONE) return len;
    const char *nl = ui_find_byte(run, '\n', len);
    return nl ? (size_t)(nl - run) : len;
}

static size_t ui_character_start(const char *piece, size_t len, size_t at) {
    size_t i = at < len ? at : len;
    while (i < len && ((uint8_t)piece[i] & 0xC0) == 0x80) i++;
    return i;
}

/* How many bytes of `piece` fit in `room`, found by halving, on character
 * boundaries. */
static uint32_t ui_fitting(const char *piece, size_t len, float room, const ui_style *style, const ui_measurer *m, bool one_at_least) {
    if (len == 0) return 0;
    if (ui_measure(m, piece, len, style).width <= room + 0.001f) return (uint32_t)len;
    size_t fits = 0, too_wide = len;
    for (;;) {
        size_t middle = ui_character_start(piece, len, fits + (too_wide - fits) / 2);
        if (middle <= fits) middle = ui_character_start(piece, len, fits + 1);
        if (middle >= too_wide) break;
        if (ui_measure(m, piece, middle, style).width <= room + 0.001f) fits = middle;
        else too_wide = middle;
    }
    if (fits == 0 && one_at_least) return (uint32_t)ui_character_start(piece, len, 1);
    return (uint32_t)fits;
}

static uint32_t ui_hard_lines(const char *run, size_t len) {
    uint32_t lines = 1;
    for (size_t i = 0; i < len; i++) lines += run[i] == '\n';
    return lines;
}

/* ---- Commands ------------------------------------------------------------- */

FX_UI_API bool fx_ui_command_visible(const fx_ui_command *c) {
    switch (c->kind) {
    case FX_UI_COMMAND_SCISSOR_START:
    case FX_UI_COMMAND_SCISSOR_END: return true;
    case FX_UI_COMMAND_SHADOW: return !ui_box_empty(c->box) && !ui_invisible(c->as.shadow.color);
    case FX_UI_COMMAND_RECTANGLE: return !ui_box_empty(c->box) && !ui_invisible(c->as.rectangle.color);
    case FX_UI_COMMAND_BORDER: {
        fx_ui_padding w = c->as.border.width;
        return !ui_box_empty(c->box) && !ui_invisible(c->as.border.color) && (w.left | w.right | w.top | w.bottom);
    }
    case FX_UI_COMMAND_TEXT: return !ui_invisible(c->as.text.color) && c->as.text.len > 0;
    case FX_UI_COMMAND_IMAGE:
    case FX_UI_COMMAND_CUSTOM: return !ui_box_empty(c->box);
    default: return false;
    }
}

FX_UI_API const char *fx_ui_status_name(int status) {
    static const char *names[] = { "ok", "out of memory", "element left open", "nothing to close", "too deep", "ratio on both axes" };
    return status >= 0 && status < (int)(sizeof names / sizeof *names) ? names[status] : "unknown";
}

FX_UI_API float fx_ui_cycle_at(fx_ui_cycle c, double seconds, float index) {
    float width = c.width == 0 ? 1 : c.width;
    float turns = c.frequency * (float)seconds + index / width + c.phase;
    return ui_cos(2 * 3.14159265358979323846f * turns);
}

FX_UI_API fx_ui_color fx_ui_gradient_sample(const fx_ui_effect *e, float position) {
    uint8_t count = e->as.gradient.count;
    if (count == 0) return UI_WHITE;
    const fx_ui_stop *stops = e->as.gradient.stops;
    float cycle = stops[count - 1].at;
    if (cycle <= 0) return stops[0].color;
    float along = ui_mod(ui_mod(position, cycle) + cycle, cycle);
    for (uint8_t i = 0; i + 1 < count; i++) {
        if (along < stops[i].at || along > stops[i + 1].at) continue;
        float span = stops[i + 1].at - stops[i].at;
        return fx_ui_lerp(stops[i].color, stops[i + 1].color, span > 0 ? (along - stops[i].at) / span : 0);
    }
    return stops[count - 1].color;
}
