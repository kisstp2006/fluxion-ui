/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Markup: {command=value_more|text} nested sixteen deep, \ escaping. */

#include "fluxion_ui_internal.h"

#define UI_MAX_EFFECTS 8
#define UI_MARKUP_DEPTH 16

static bool ui_eq(const char *a, size_t len, const char *lit) { return strlen(lit) == len && memcmp(a, lit, len) == 0; }

static char ui_lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* A decimal number, signed, with a fraction and an exponent: whether it was
 * one. Correctly rounded for the short numbers markup holds. */
static bool ui_read_number(const char *s, size_t len, float *out) {
    size_t i = 0;
    bool negative = false;
    if (i < len && (s[i] == '+' || s[i] == '-')) negative = s[i++] == '-';
    uint64_t digits = 0;
    int exponent = 0, count = 0;
    bool any = false;
    for (; i < len && s[i] >= '0' && s[i] <= '9'; i++, any = true)
        if (count < 19) digits = digits * 10 + (uint64_t)(s[i] - '0'), count += digits != 0;
        else exponent++;
    if (i < len && s[i] == '.') {
        for (i++; i < len && s[i] >= '0' && s[i] <= '9'; i++, any = true)
            if (count < 19) digits = digits * 10 + (uint64_t)(s[i] - '0'), count += digits != 0, exponent--;
    }
    if (!any) return false;
    if (i < len && (s[i] == 'e' || s[i] == 'E')) {
        size_t j = i + 1;
        bool down = false;
        if (j < len && (s[j] == '+' || s[j] == '-')) down = s[j++] == '-';
        if (j >= len || s[j] < '0' || s[j] > '9') return false;
        int e = 0;
        for (; j < len && s[j] >= '0' && s[j] <= '9'; j++) e = e < 10000 ? e * 10 + (s[j] - '0') : e;
        exponent += down ? -e : e;
        i = j;
    }
    if (i != len) return false;
    /* Exact in a double for up to fifteen digits and a power of ten to 22. */
    double value = (double)digits, ten = 1;
    int e = exponent < 0 ? -exponent : exponent;
    for (int k = 0; k < e && k < 400; k++) ten *= 10;
    value = exponent < 0 ? value / ten : value * ten;
    *out = (float)(negative ? -value : value);
    return true;
}

static float ui_parse_number(const char *s, size_t len) {
    float value;
    return ui_read_number(s, len, &value) ? value : 0;
}

static bool ui_parse_hex_digits(const char *s, size_t len, uint32_t *out) {
    if (len == 0 || len > 8) return false;
    uint32_t v = 0;
    for (size_t i = 0; i < len; i++) {
        char c = ui_lower(s[i]);
        uint32_t d = c >= '0' && c <= '9' ? (uint32_t)(c - '0') : c >= 'a' && c <= 'f' ? (uint32_t)(c - 'a' + 10) : 16;
        if (d == 16) return false;
        v = v << 4 | d;
    }
    *out = v;
    return true;
}

static const struct { const char *name; uint8_t r, g, b; } ui_named[] = {
    { "white", 255, 255, 255 }, { "black", 0, 0, 0 },       { "lightgray", 191, 191, 191 }, { "darkgray", 94, 94, 94 },
    { "red", 230, 0, 0 },       { "orange", 255, 140, 0 },  { "yellow", 255, 214, 0 },      { "lime", 0, 204, 0 },
    { "green", 0, 128, 0 },     { "cyan", 0, 204, 204 },    { "lightblue", 51, 153, 255 },  { "blue", 0, 51, 204 },
    { "purple", 115, 38, 196 }, { "magenta", 204, 0, 204 }, { "brown", 138, 69, 18 },       { "pink", 255, 102, 168 },
};

static const char *ui_trim(const char *s, size_t *len) {
    while (*len && (*s == ' ' || *s == '\t')) s++, (*len)--;
    while (*len && (s[*len - 1] == ' ' || s[*len - 1] == '\t')) (*len)--;
    return s;
}

FX_UI_API fx_ui_color fx_ui_parse_color(fx_ui_str text) {
    const char *s = text.ptr;
    size_t len = text.len;
    if (len == 0) return UI_WHITE;
    for (size_t k = 0; k < sizeof ui_named / sizeof *ui_named; k++) {
        size_t n = strlen(ui_named[k].name), i = 0;
        if (n != len) continue;
        while (i < n && ui_lower(s[i]) == ui_named[k].name[i]) i++;
        if (i == n) return fx_ui_bytes(ui_named[k].r, ui_named[k].g, ui_named[k].b, 255);
    }
    if (s[0] == '#') {
        uint32_t v;
        return ui_parse_hex_digits(s + 1, len - 1, &v) ? fx_ui_hex(v & 0xFFFFFF) : UI_WHITE;
    }
    if (len >= 2 && s[0] == '(' && s[len - 1] == ')') {
        float channels[3] = { 0, 0, 0 };
        size_t found = 0, from = 1;
        for (size_t i = 1; i <= len - 1 && found < 3; i++) {
            if (i < len - 1 && s[i] != ',') continue;
            size_t n = i - from;
            const char *part = ui_trim(s + from, &n);
            channels[found++] = ui_parse_number(part, n);
            from = i + 1;
        }
        if (found < 3) return UI_WHITE;
        return (fx_ui_color){ ui_clamp(channels[0] / 255, 0, 1), ui_clamp(channels[1] / 255, 0, 1), ui_clamp(channels[2] / 255, 0, 1), 1 };
    }
    return UI_WHITE;
}

/* ---- A tag's arguments: command=value_key=value_flag ---------------------- */

typedef struct ui_args { const char *body; size_t len; } ui_args;

/* The `wanted`th piece between underscores. */
static bool ui_part(ui_args a, size_t wanted, const char **piece, size_t *len) {
    size_t index = 0, from = 0;
    for (size_t i = 0; i <= a.len; i++) {
        if (i < a.len && a.body[i] != '_') continue;
        if (index++ == wanted) {
            *piece = a.body + from, *len = i - from;
            return true;
        }
        from = i + 1;
    }
    return false;
}

static size_t ui_find(const char *s, size_t len, char c) {
    const char *at = ui_find_byte(s, c, len);
    return at ? (size_t)(at - s) : SIZE_MAX;
}

static void ui_command(ui_args a, const char **out, size_t *len) {
    if (!ui_part(a, 0, out, len)) {
        *out = "", *len = 0;
        return;
    }
    size_t eq = ui_find(*out, *len, '=');
    if (eq != SIZE_MAX) *len = eq;
}

/* A named argument's value ("" for a flag); the command's own value for "". */
static bool ui_get(ui_args a, const char *name, const char **value, size_t *len) {
    size_t name_len = strlen(name);
    const char *piece;
    size_t n;
    for (size_t index = 0; ui_part(a, index, &piece, &n); index++) {
        size_t eq = ui_find(piece, n, '=');
        if (index == 0) {
            if (eq == SIZE_MAX || name_len) continue;
            *value = piece + eq + 1, *len = n - eq - 1;
            return true;
        }
        size_t key = eq == SIZE_MAX ? n : eq;
        if (key != name_len || memcmp(piece, name, key) != 0) continue;
        if (eq == SIZE_MAX) *value = "", *len = 0;
        else *value = piece + eq + 1, *len = n - eq - 1;
        return true;
    }
    return false;
}

static bool ui_has(ui_args a, const char *name) {
    const char *v;
    size_t n;
    return ui_get(a, name, &v, &n);
}

static float ui_number(ui_args a, const char *name, float otherwise) {
    const char *v;
    size_t n;
    return ui_get(a, name, &v, &n) ? ui_parse_number(v, n) : otherwise;
}

static fx_math_vec2 ui_pair(ui_args a, const char *name, fx_math_vec2 otherwise) {
    const char *v;
    size_t n;
    if (!ui_get(a, name, &v, &n)) return otherwise;
    size_t comma = ui_find(v, n, ',');
    if (comma == SIZE_MAX) {
        float x = ui_parse_number(v, n);
        return (fx_math_vec2){ x, x };
    }
    size_t rest = n - comma - 1, second = ui_find(v + comma + 1, rest, ',');
    return (fx_math_vec2){ ui_parse_number(v, comma), ui_parse_number(v + comma + 1, second == SIZE_MAX ? rest : second) };
}

static fx_ui_cycle ui_cycle_of(ui_args a, float width, float frequency, float amplitude) {
    float w = ui_number(a, "w", width);
    return (fx_ui_cycle){
        w,
        ui_has(a, "s") ? ui_number(a, "s", 0) / (w == 0 ? 1 : w) : ui_number(a, "f", frequency),
        ui_number(a, "a", amplitude),
        ui_number(a, "p", 0),
    };
}

static uint32_t ui_clock_of(ui_args a) {
    const char *name = "";
    size_t n = 0;
    ui_get(a, "id", &name, &n);
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < n; i++) hash = (hash ^ (uint8_t)name[i]) * 16777619u;
    return hash;
}

static const uint32_t ui_rainbow[] = { 0xFF0000, 0xFF9A00, 0xD0DE21, 0x4FDC4A, 0x3FDAD8, 0x2FC9E2,
                                       0x1C7FEE, 0x5F15F2, 0xBA0CF8, 0xFB07D9, 0xFF0000 };

static bool ui_effect_of(ui_args a, fx_ui_effect *e) {
    const char *c;
    size_t n;
    ui_command(a, &c, &n);
    memset(e, 0, sizeof *e);
    if (ui_eq(c, n, "wave")) {
        e->kind = FX_UI_WAVE;
        e->as.wave.cycle = ui_cycle_of(a, 3, 0.5f, 0.3f);
        e->as.wave.direction = ui_number(a, "r", 0);
    } else if (ui_eq(c, n, "pulse")) {
        e->kind = FX_UI_PULSE, e->as.pulse = ui_cycle_of(a, 2, 0.6f, 0.15f);
    } else if (ui_eq(c, n, "swing")) {
        e->kind = FX_UI_SWING, e->as.swing = ui_cycle_of(a, 3, 0.5f, 8);
    } else if (ui_eq(c, n, "jitter")) {
        e->kind = FX_UI_JITTER;
        e->as.jitter.radius = ui_pair(a, "radii", (fx_math_vec2){ 0.1f, 0.1f });
        e->as.jitter.rotation = ui_number(a, "rotation", 0);
    } else if (ui_eq(c, n, "transform")) {
        e->kind = FX_UI_TRANSFORM;
        e->as.transform.translate = ui_pair(a, "translate", (fx_math_vec2){ 0, 0 });
        e->as.transform.scale = ui_pair(a, "scale", (fx_math_vec2){ 1, 1 });
        e->as.transform.rotate = ui_number(a, "rotate", 0);
    } else if (ui_eq(c, n, "gradient")) {
        e->kind = FX_UI_GRADIENT;
        e->as.gradient.speed = ui_number(a, "speed", 1);
        e->as.gradient.count = 11;
        for (int i = 0; i < FX_UI_MAX_STOPS; i++)
            e->as.gradient.stops[i] = (fx_ui_stop){ i < 11 ? (float)i : 0, i < 11 ? fx_ui_hex(ui_rainbow[i]) : UI_WHITE };
        const char *list;
        size_t len;
        if (ui_get(a, "stops", &list, &len)) {
            uint8_t count = 0;
            for (size_t from = 0, i = 0; i <= len && count < FX_UI_MAX_STOPS; i++) {
                if (i < len && list[i] != ',') continue;
                size_t colon = ui_find(list + from, i - from, ':');
                if (colon != SIZE_MAX)
                    e->as.gradient.stops[count++] = (fx_ui_stop){
                        ui_parse_number(list + from, colon),
                        fx_ui_parse_color((fx_ui_str){ list + from + colon + 1, i - from - colon - 1 }),
                    };
                from = i + 1;
            }
            if (count > 0) e->as.gradient.count = count;
        }
    } else {
        uint8_t kind;
        if (ui_eq(c, n, "type")) kind = FX_UI_REVEAL_TYPE;
        else if (ui_eq(c, n, "fade")) kind = FX_UI_REVEAL_FADE;
        else if (ui_eq(c, n, "scale")) kind = FX_UI_REVEAL_SCALE;
        else return false;
        e->kind = FX_UI_REVEAL;
        e->as.reveal.kind = kind;
        e->as.reveal.out = ui_has(a, "out");
        e->as.reveal.speed = ui_number(a, "speed", kind == FX_UI_REVEAL_TYPE ? 8 : 3);
        e->as.reveal.trail = ui_number(a, "trail", 3);
        e->as.reveal.delay = ui_number(a, "delay", 0);
        e->as.reveal.clock = ui_clock_of(a);
    }
    return true;
}

/* ---- Folding tags into spans ---------------------------------------------- */

typedef struct ui_fold {
    ui_span look;
    fx_ui_effect effects[UI_MAX_EFFECTS];
    uint8_t effect_count;
} ui_fold;

static void ui_fold_with(ui_fold *out, const char *body, size_t len) {
    ui_args a = { body, len };
    const char *c, *v;
    size_t n, vn;
    ui_command(a, &c, &n);
    if (ui_eq(c, n, "color")) {
        if (ui_get(a, "", &v, &vn)) out->look.has_color = true, out->look.color = fx_ui_parse_color((fx_ui_str){ v, vn });
    } else if (ui_eq(c, n, "opacity")) {
        if (ui_get(a, "", &v, &vn)) out->look.opacity *= ui_parse_number(v, vn);
    } else if (ui_eq(c, n, "hide")) {
        out->look.hidden = true;
    } else if (ui_eq(c, n, "b")) {
        out->look.bold = true;
    } else if (ui_eq(c, n, "size")) {
        if (ui_get(a, "", &v, &vn)) {
            float size = ui_parse_number(v, vn);
            if (size > 0) out->look.has_size = true, out->look.size = size;
        }
    } else {
        fx_ui_effect effect;
        if (ui_effect_of(a, &effect)) {
            if (out->effect_count < UI_MAX_EFFECTS) out->effects[out->effect_count++] = effect;
        } else if (ui_eq(c, n, "shadow")) {
            out->look.has_shadow = true;
            out->look.shadow_color = (fx_ui_color){ 0, 0, 0, 1 };
            out->look.shadow_offset = (fx_math_vec2){ -0.3f, 0.3f };
            if (ui_get(a, "color", &v, &vn)) out->look.shadow_color = fx_ui_parse_color((fx_ui_str){ v, vn });
            if (ui_get(a, "offset", &v, &vn)) {
                size_t comma = ui_find(v, vn, ',');
                out->look.shadow_offset.x = ui_parse_number(v, comma == SIZE_MAX ? vn : comma);
                if (comma != SIZE_MAX) {
                    size_t rest = vn - comma - 1, next = ui_find(v + comma + 1, rest, ',');
                    out->look.shadow_offset.y = ui_parse_number(v + comma + 1, next == SIZE_MAX ? rest : next);
                }
            }
        }
    }
}

static bool ui_lay(ui_spans *spans, ui_effects *effects, const ui_fold *fold, size_t start, size_t end) {
    ui_span *span = ui_more(*spans);
    if (!span) return false;
    *span = fold->look;
    span->start = (uint32_t)start, span->end = (uint32_t)end;
    span->effects_start = 0;
    span->effects_len = fold->effect_count;
    if (effects) {
        span->effects_start = effects->len;
        if (fold->effect_count && !ui_reserve(*effects, fold->effect_count)) return false;
        memcpy(effects->items + effects->len, fold->effects, fold->effect_count * sizeof(fx_ui_effect));
        effects->len += fold->effect_count;
    }
    return true;
}

static bool ui_sink(ui_bytes *text, ui_marks *marks, char byte, size_t from, size_t to) {
    char *b = ui_more(*text);
    if (!b) return false;
    *b = byte;
    if (marks) {
        ui_mark *m = ui_more(*marks);
        if (!m) return false;
        *m = (ui_mark){ (uint32_t)from, (uint32_t)to };
    }
    return true;
}

static bool ui_sink_many(ui_bytes *text, ui_marks *marks, const char *bytes, size_t len, size_t from) {
    for (size_t k = 0; k < len; k++)
        if (!ui_sink(text, marks, bytes[k], from + k, from + k + 1)) return false;
    return true;
}

static bool ui_parse_markup(ui_bytes *text, ui_spans *spans, ui_marks *marks, ui_effects *effects, const char *raw, size_t len,
                     ui_inlines *inlines) {
    uint32_t text_from = text->len, spans_from = spans->len;
    ui_fold stack[UI_MARKUP_DEPTH];
    size_t depth = 0, span_start = 0, header_at = SIZE_MAX;
    ui_fold current = { .look = { .opacity = 1 } };
    bool escaped = false;
    /* The header is the raw bytes after '{', but for escapes: kept here. */
    char header_small[256];
    ui_bytes header = { 0 };
    size_t header_len = 0;
#define HEADER_PUSH(byte)                                                     \
    do {                                                                      \
        if (header_len < sizeof header_small) header_small[header_len] = (byte); \
        else {                                                                \
            if (!header.len && !ui_reserve(header, sizeof header_small)) goto oom; \
            if (!header.len) memcpy(header.items, header_small, sizeof header_small), header.len = sizeof header_small; \
            char *slot = ui_more(header);                                     \
            if (!slot) goto oom;                                              \
            *slot = (byte);                                                   \
        }                                                                     \
        header_len++;                                                         \
    } while (0)
#define HEADER_BYTES (header_len <= sizeof header_small ? header_small : header.items)
    for (size_t i = 0; i < len; i++) {
        char byte = raw[i];
        if (escaped) {
            escaped = false;
            if (header_at != SIZE_MAX) HEADER_PUSH(byte);
            else if (!ui_sink(text, marks, byte, i - 1, i + 1)) goto oom;
            continue;
        }
        switch (byte) {
        case '\\': escaped = true; break;
        case '{':
            if (header_at != SIZE_MAX) HEADER_PUSH(byte);
            else header_at = i, header_len = 0, header.len = 0;
            break;
        case '|':
            if (header_at == SIZE_MAX) {
                if (!ui_sink(text, marks, byte, i, i + 1)) goto oom;
            } else if (depth >= UI_MARKUP_DEPTH) {
                if (!ui_sink_many(text, marks, raw + header_at, i - header_at + 1, header_at)) goto oom;
                header_at = SIZE_MAX;
            } else {
                size_t here = text->len - text_from;
                if (here > span_start && !ui_lay(spans, effects, &current, span_start, here)) goto oom;
                stack[depth++] = current;
                ui_fold_with(&current, HEADER_BYTES, header_len);
                span_start = here;
                if (inlines && header_len >= 4 && memcmp(HEADER_BYTES, "img=", 4) == 0) {
                    ui_inline *pic = ui_more(*inlines);
                    if (!pic) goto oom;
                    *pic = (ui_inline){ (uint32_t)here, (uint32_t)(header_at + 5), (uint32_t)i, current.look.has_size, current.look.size };
                }
                header_at = SIZE_MAX;
            }
            break;
        case '}':
            if (header_at != SIZE_MAX) HEADER_PUSH(byte);
            else if (depth == 0) {
                if (!ui_sink(text, marks, byte, i, i + 1)) goto oom;
            } else {
                size_t here = text->len - text_from;
                if (here > span_start && !ui_lay(spans, effects, &current, span_start, here)) goto oom;
                current = stack[--depth];
                span_start = here;
            }
            break;
        default:
            if (header_at != SIZE_MAX && (byte == ' ' || byte == '\t' || byte == '\n')) {
                if (!ui_sink_many(text, marks, raw + header_at, i - header_at, header_at)) goto oom;
                header_at = SIZE_MAX;
            }
            if (header_at != SIZE_MAX) HEADER_PUSH(byte);
            else if (!ui_sink(text, marks, byte, i, i + 1)) goto oom;
        }
    }
    if (header_at != SIZE_MAX && !ui_sink_many(text, marks, raw + header_at, len - header_at, header_at)) goto oom;
    if (escaped && !ui_sink(text, marks, '\\', len - 1, len)) goto oom;
    size_t total = text->len - text_from;
    if ((total > span_start || spans->len == spans_from) && !ui_lay(spans, effects, &current, span_start, total)) goto oom;
    ui_free(header);
    return true;
oom:
    ui_free(header);
    return false;
#undef HEADER_PUSH
#undef HEADER_BYTES
}

/* The first tag holding nothing, {...|}, or false. */
static bool ui_empty_tag(const char *raw, size_t len, size_t *start, size_t *end) {
    bool escaped = false;
    size_t header_at = SIZE_MAX;
    for (size_t i = 0; i < len; i++) {
        char byte = raw[i];
        if (escaped) {
            escaped = false;
            continue;
        }
        switch (byte) {
        case '\\': escaped = true; break;
        case '{': header_at = i; break;
        case ' ':
        case '\t':
        case '\n': header_at = SIZE_MAX; break;
        case '|':
            if (header_at != SIZE_MAX) {
                if (i + 1 < len && raw[i + 1] == '}') {
                    *start = header_at, *end = i + 2;
                    return true;
                }
                header_at = SIZE_MAX;
            }
            break;
        default: break;
        }
    }
    return false;
}

static bool ui_compact_markup(ui_bytes *out, const char *raw, size_t len) {
    uint32_t from = out->len;
    if (!ui_reserve(*out, len)) return false;
    memcpy(out->items + from, raw, len);
    out->len += (uint32_t)len;
    for (size_t start, end; ui_empty_tag(out->items + from, out->len - from, &start, &end);) {
        memmove(out->items + from + start, out->items + from + end, out->len - from - end);
        out->len -= (uint32_t)(end - start);
    }
    return true;
}

static bool ui_escape_markup(ui_bytes *out, const char *raw, size_t len) {
    for (size_t i = 0; i < len; i++) {
        char c = raw[i];
        if (c == '{' || c == '}' || c == '|' || c == '\\') {
            char *slash = ui_more(*out);
            if (!slash) return false;
            *slash = '\\';
        }
        char *slot = ui_more(*out);
        if (!slot) return false;
        *slot = c;
    }
    return true;
}
