/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Frames of an interface at 1k and 10k elements, the pointer and the keys
 * going into one, the glyph atlas, and the two renderers' share of a frame,
 * timed: the Zig library's cases, so the two print side by side.
 *
 *   zig build bench                          timings, printed
 *   zig build bench -- --out ui.json         and written as fluxion-bench-v1
 *   zig build bench -- --only frame          the cases whose name has "frame" in it
 *
 * A frame is begin, every element declared, end: a list of rows in a
 * scrolling panel under a toolbar, as an inspector is, its words measured by
 * the monospaced measurer so that no font is in the figures. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "fluxion_ui_draw.h"

#define MIN_ROUND_NS 30000000ull
#define MAX_ROUNDS 64
#define SURFACE_W 1920
#define SURFACE_H 1080

/* ---- Timing --------------------------------------------------------------- */

typedef struct timing { uint64_t median, p95, iters; } timing;
typedef int (*op_fn)(void *op);

static int rounds = 9;
static const char *only;
static FILE *json;
static int results;

static uint64_t now_ns(void) {
    struct timespec t;
    timespec_get(&t, TIME_UTC);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

static int compare(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

/* Once to warm up, once to see how many make a round of 30 ms, then `rounds`
 * rounds of that many. False when --only leaves the case out. */
static bool measure(const char *name, op_fn run, void *op, timing *out) {
    if (only && !strstr(name, only)) return false;
    run(op);
    uint64_t start = now_ns();
    run(op);
    uint64_t once = now_ns() - start;
    if (once == 0) once = 1;
    uint64_t reps = (MIN_ROUND_NS + once - 1) / once, samples[MAX_ROUNDS];
    for (int r = 0; r < rounds; r++) {
        uint64_t t = now_ns();
        for (uint64_t k = 0; k < reps; k++) run(op);
        samples[r] = (now_ns() - t) / reps;
    }
    qsort(samples, (size_t)rounds, sizeof *samples, compare);
    int p95 = (rounds * 95 + 99) / 100 - 1;
    *out = (timing){ samples[rounds / 2], samples[p95 < rounds - 1 ? p95 : rounds - 1], reps * (uint64_t)rounds };
    return true;
}

static double per(uint64_t ns, uint64_t n) { return (double)ns / (double)(n ? n : 1); }

static void add(const char *name, timing t, const char *extra) {
    double spread = t.median ? 100.0 * ((double)t.p95 - (double)t.median) / (double)t.median : 0;
    printf("%-46s%9.3f ms%9.3f ms%7.1f%%  %s\n", name, (double)t.median / 1e6, (double)t.p95 / 1e6, spread, extra);
    fflush(stdout);
    if (json)
        fprintf(json, "%s  {\"lib\": \"ui\", \"case\": \"%s\", \"better\": \"lower\", \"ns_median\": %llu, \"ns_p95\": %llu, \"iters\": %llu, \"extra\": {\"spread_pct\": %.2f%s%s}}",
                results++ ? ",\n" : "", name, (unsigned long long)t.median, (unsigned long long)t.p95, (unsigned long long)t.iters, spread, *extra ? ", " : "", extra);
}

/* ---- The interface -------------------------------------------------------- */

typedef struct row { char label[40], value[16]; } row;

static const char *const words[] = {
    "position", "rotation", "scale",  "visible", "material", "texture", "shadow",   "layer",
    "opacity",  "anchor",   "margin", "pivot",   "collider", "mass",    "friction", "script",
};

/* Elements a row declares, and the rest: the root, the toolbar with eight
 * buttons and their words, the panel. */
enum { PER_ROW = 7, BESIDES = 19 };

static uint64_t seed = 0x01F2A35EEDull;
static uint64_t next(void) {
    uint64_t z = (seed += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull, z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

static row *make_rows(size_t n) {
    row *rows = malloc(n * sizeof *rows);
    for (size_t k = 0; k < n; k++) {
        snprintf(rows[k].label, sizeof rows[k].label, "%s %s", words[next() % 16], words[next() % 16]);
        snprintf(rows[k].value, sizeof rows[k].value, "%.3f", (double)(next() >> 40) / (double)(1 << 24) * 1000);
    }
    return rows;
}

typedef struct frame {
    fx_ui *ui;
    const row *rows;
    size_t row_count;
    bool text, change_one, field;
    uint64_t count;
    size_t commands;
    char changed[32];
    const fx_ui_command *list;
} frame;

static const fx_ui_text_style text_style = { .font_size = 14, .color = { 0xE0 / 255.0f, 0xE0 / 255.0f, 0xE0 / 255.0f, 1 } };

static void words_or_box(fx_ui *ui, bool text, const char *s, float width) {
    if (text) fx_ui_text(ui, (fx_ui_str){ s, strlen(s) }, &text_style);
    else fx_ui_empty(ui, &(fx_ui_declaration){ .width = FX_UI_FIXED(width), .height = FX_UI_FIXED(18), .background_color = fx_ui_hex(0x808080) });
}

static int declare(frame *f) {
    fx_ui *ui = f->ui;
    size_t changed = f->change_one ? f->count % f->row_count : SIZE_MAX;
    if (f->change_one) snprintf(f->changed, sizeof f->changed, "changed %llu", (unsigned long long)f->count);
    fx_ui_begin(ui, FX_UI_SURFACE(SURFACE_W, SURFACE_H));
    fx_ui_open(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM, .background_color = fx_ui_hex(0x1E1E1E) });
    fx_ui_open(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(36), .padding = FX_UI_PAD_XY(8, 4), .gap = 6, .align_y = FX_UI_CENTER_Y,
                                         .background_color = fx_ui_hex(0x2B2B2B) });
    for (int k = 0; k < 8; k++) {
        fx_ui_open(ui, &(fx_ui_declaration){ .padding = FX_UI_PAD_XY(10, 4), .background_color = fx_ui_hex(0x3C3C3C), .corner_radius = FX_UI_RADIUS(4) });
        words_or_box(ui, f->text, words[k], 64);
        fx_ui_close(ui);
    }
    fx_ui_close(ui);
    if (f->field)
        fx_ui_text_input(ui, &(fx_ui_declaration){ .id = FX_UI_STR("field"), .width = FX_UI_FIXED(400), .height = FX_UI_FIXED(24) },
                         &(fx_ui_field){ .placeholder = FX_UI_STR("type here"), .font_size = 14 });
    fx_ui_open(ui, &(fx_ui_declaration){ .id = FX_UI_STR("panel"), .width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM,
                                         .padding = FX_UI_PAD_ALL(4), .gap = 1, .clip = FX_UI_SCROLL_Y });
    for (size_t k = 0; k < f->row_count; k++) {
        fx_ui_open(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .padding = FX_UI_PAD_XY(6, 3), .gap = 8, .align_y = FX_UI_CENTER_Y,
                                             .background_color = fx_ui_hex(k % 2 == 0 ? 0x252526 : 0x2D2D30) });
        fx_ui_empty(ui, &(fx_ui_declaration){ .width = FX_UI_FIXED(16), .height = FX_UI_FIXED(16), .background_color = fx_ui_hex(0x569CD6),
                                              .corner_radius = FX_UI_RADIUS(3) });
        words_or_box(ui, f->text, k == changed ? f->changed : f->rows[k].label, 160);
        fx_ui_empty(ui, &(fx_ui_declaration){ .width = FX_UI_GROW });
        words_or_box(ui, f->text, f->rows[k].value, 80);
        fx_ui_open(ui, &(fx_ui_declaration){ .padding = FX_UI_PAD_XY(8, 2), .background_color = fx_ui_hex(0x0E639C), .corner_radius = FX_UI_RADIUS(3) });
        words_or_box(ui, f->text, "Edit", 32);
        fx_ui_close(ui);
        fx_ui_close(ui);
    }
    fx_ui_close(ui);
    fx_ui_close(ui);
    return fx_ui_end(ui, &f->list, &f->commands);
}

static int run_frame(void *op) {
    frame *f = op;
    f->count++;
    return declare(f);
}

static frame make_frame(const row *rows, size_t n, bool text) {
    frame f = { .ui = fx_ui_create(), .rows = rows, .row_count = n, .text = text };
    fx_ui_set_monospace(f.ui, 0.5f, 1.25f);
    return f;
}

static int run_cold(void *op) {
    frame f = make_frame(((frame *)op)->rows, ((frame *)op)->row_count, true);
    int status = declare(&f);
    fx_ui_destroy(f.ui);
    return status;
}

/* Elements in a frame: counted from what the rows declare. */
static size_t elements_of(size_t rows, bool field) { return BESIDES + rows * PER_ROW + (field ? 1 : 0); }

typedef struct moves { frame *f; float points[64][2]; } moves;

static int run_moves(void *op) {
    moves *m = op;
    size_t over = 0;
    for (int k = 0; k < 64; k++) fx_ui_set_pointer(m->f->ui, m->points[k][0], m->points[k][1], false), fx_ui_pointer_over(m->f->ui, &over);
    return (int)(over > 1000000);
}

static int run_pointer_frames(void *op) {
    moves *m = op;
    for (int k = 0; k < 64; k++) {
        fx_ui_set_pointer(m->f->ui, m->points[k][0], m->points[k][1], k % 8 == 0);
        run_frame(m->f);
    }
    return 0;
}

static int run_typing(void *op) {
    frame *f = op;
    fx_ui_type_text(f->ui, FX_UI_STR("x"));
    run_frame(f);
    fx_ui_text_action(f->ui, (fx_ui_action){ .kind = FX_UI_EDIT_BACKSPACE });
    return run_frame(f);
}

/* ---- The atlas and the renderers ------------------------------------------ */

typedef struct fill { fx_ui_atlas *atlas; const fx_font *face; const uint16_t *glyphs; size_t count; uint16_t size; bool clear; } fill;

static int run_fill(void *op) {
    fill *a = op;
    if (a->clear) fx_ui_atlas_clear(a->atlas);
    fx_ui_atlas_entry e;
    for (size_t k = 0; k < a->count; k++)
        if (fx_ui_atlas_glyph(a->atlas, a->face, 0, a->glyphs[k], a->size, &e)) return 1;
    return 0;
}

typedef struct drawing { frame *f; fx_ui_batcher *batcher; fx_ui_raster *raster; fx_ui_target target; } drawing;

static int run_batch(void *op) {
    drawing *d = op;
    return fx_ui_batcher_build(d->batcher, d->f->list, d->f->commands, SURFACE_W, SURFACE_H);
}

static int run_raster(void *op) {
    drawing *d = op;
    return fx_ui_raster_draw(d->raster, &d->target, d->f->list, d->f->commands, &(fx_ui_color){ 0, 0, 0, 1 }, NULL, NULL);
}

static uint8_t *read_file(const char *path, size_t *len) {
    FILE *in = fopen(path, "rb");
    if (!in) return NULL;
    fseek(in, 0, SEEK_END);
    *len = (size_t)ftell(in);
    fseek(in, 0, SEEK_SET);
    uint8_t *bytes = malloc(*len);
    if (fread(bytes, 1, *len, in) != *len) free(bytes), bytes = NULL;
    fclose(in);
    return bytes;
}

static uint8_t *read_first(const char *dir, const char *const *names, int count, size_t *len, const char **name) {
    char path[512];
    for (int k = 0; k < count; k++) {
        snprintf(path, sizeof path, "%s/%s", dir, names[k]);
        uint8_t *bytes = read_file(path, len);
        if (bytes) return *name = names[k], bytes;
    }
    return NULL;
}

int main(int argc, char **argv) {
#ifdef _WIN32
    const char *fonts = "C:/Windows/Fonts";
#elif defined(__APPLE__)
    const char *fonts = "/System/Library/Fonts/Supplemental";
#else
    const char *fonts = "/usr/share/fonts/truetype/dejavu";
#endif
    const char *out_path = NULL;
    for (int i = 1; i < argc; i++) {
        const char *value = i + 1 < argc ? argv[i + 1] : "";
        if (!strcmp(argv[i], "--out")) out_path = value, i++;
        else if (!strcmp(argv[i], "--fonts")) fonts = value, i++;
        else if (!strcmp(argv[i], "--only")) only = value, i++;
        else if (!strcmp(argv[i], "--rounds")) rounds = atoi(value) < 1 ? 1 : atoi(value) > MAX_ROUNDS ? MAX_ROUNDS : atoi(value), i++;
        else if (!strcmp(argv[i], "--quick")) rounds = 5;
        else return fprintf(stderr, "unknown argument: %s\n", argv[i]), 2;
    }
    if (out_path && !(json = fopen(out_path, "w"))) return perror(out_path), 2;
    if (json) fprintf(json, "{\"schema\": \"fluxion-bench-v1\", \"lib\": \"ui\", \"rounds\": %d,\n \"results\": [\n", rounds);
    printf("%-46s%12s%12s%8s\n", "case", "median", "p95", "spread");
    char extra[256], name[64];
    timing t;

    /* ---- Frames */
    for (int k = 1; k <= 10; k *= 10) {
        size_t n = (size_t)(k * 1000 - BESIDES) / PER_ROW;
        row *rows = make_rows(n);
        static const char *const kinds[] = { "frame-boxes-%dk", "frame-text-%dk", "frame-text-%dk-one-changed" };
        for (int kind = 0; kind < 3; kind++) {
            frame f = make_frame(rows, n, kind > 0);
            f.change_one = kind == 2;
            snprintf(name, sizeof name, kinds[kind], k);
            if (measure(name, run_frame, &f, &t)) {
                size_t elements = elements_of(n, false);
                snprintf(extra, sizeof extra, "\"elements\": %zu, \"commands\": %zu, \"ns_per_element\": %.1f", elements, f.commands, per(t.median, elements));
                add(name, t, extra);
            }
            fx_ui_destroy(f.ui);
        }
        frame cold = { .rows = rows, .row_count = n };
        snprintf(name, sizeof name, "frame-text-%dk-cold", k);
        if (measure(name, run_cold, &cold, &t)) {
            size_t elements = elements_of(n, false);
            snprintf(extra, sizeof extra, "\"elements\": %zu, \"ns_per_element\": %.1f", elements, per(t.median, elements));
            add(name, t, extra);
        }
        free(rows);
    }

    /* ---- Input */
    {
        size_t n = (10000 - BESIDES) / PER_ROW;
        row *rows = make_rows(n);
        frame f = make_frame(rows, n, true);
        run_frame(&f);
        moves m = { &f, { { 0 } } };
        for (int k = 0; k < 64; k++)
            m.points[k][0] = (float)(next() >> 40) / (float)(1 << 24) * SURFACE_W, m.points[k][1] = (float)(next() >> 40) / (float)(1 << 24) * SURFACE_H;
        if (measure("input-pointer-move-10k", run_moves, &m, &t)) {
            snprintf(extra, sizeof extra, "\"elements\": %zu, \"moves\": 64, \"ns_per_move\": %.1f", elements_of(n, false), per(t.median, 64));
            add("input-pointer-move-10k", t, extra);
        }
        if (measure("input-pointer-frame-10k", run_pointer_frames, &m, &t)) {
            snprintf(extra, sizeof extra, "\"elements\": %zu, \"frames\": 64, \"ns_per_frame\": %.0f", elements_of(n, false), per(t.median, 64));
            add("input-pointer-frame-10k", t, extra);
        }
        fx_ui_destroy(f.ui);
        free(rows);
    }
    {
        size_t n = (1000 - BESIDES) / PER_ROW;
        row *rows = make_rows(n);
        frame f = make_frame(rows, n, true);
        f.field = true;
        run_frame(&f);
        fx_ui_set_focus(f.ui, FX_UI_STR("field"));
        run_frame(&f);
        if (measure("input-typing-1k", run_typing, &f, &t)) {
            snprintf(extra, sizeof extra, "\"elements\": %zu, \"frames\": 2, \"ns_per_keystroke\": %.0f, \"focused\": %s", elements_of(n, true),
                     per(t.median, 2), fx_ui_wants_keyboard(f.ui) ? "true" : "false");
            add("input-typing-1k", t, extra);
        }
        fx_ui_destroy(f.ui);
        free(rows);
    }

    /* ---- The atlas */
    static const char *const text_fonts[] = { "segoeui.ttf", "arial.ttf", "DejaVuSans.ttf", "Arial.ttf" };
    const char *font_name = NULL;
    size_t len;
    uint8_t *bytes = read_first(fonts, text_fonts, 4, &len, &font_name);
    fx_font face;
    if (bytes && !fx_font_init_member(&face, bytes, len, 0)) {
        uint16_t ascii[96];
        size_t count = 0;
        for (uint32_t cp = 0x21; cp < 0x7F; cp++) {
            uint16_t g = fx_font_glyph_for(&face, cp);
            if (g) ascii[count++] = g;
        }
        fill a = { fx_ui_atlas_create(1024, 1024), &face, ascii, count, 16, true };
        if (measure("atlas-fill-ascii-16px", run_fill, &a, &t)) {
            snprintf(extra, sizeof extra, "\"glyphs\": %zu, \"ns_per_glyph\": %.1f, \"glyphs_per_s\": %.0f, \"atlas\": \"1024x1024\", \"font\": \"%s\"", count,
                     per(t.median, count), 1e9 / per(t.median, count), font_name);
            add("atlas-fill-ascii-16px", t, extra);
        }
        a.clear = false;
        if (measure("atlas-lookup-ascii-16px", run_fill, &a, &t)) {
            snprintf(extra, sizeof extra, "\"glyphs\": %zu, \"ns_per_glyph\": %.1f", count, per(t.median, count));
            add("atlas-lookup-ascii-16px", t, extra);
        }
        fx_ui_atlas_destroy(a.atlas);

        /* What the renderers do with a 1k frame: the GPU's instances and
         * batches, and every pixel of it on the CPU. */
        size_t n = (1000 - BESIDES) / PER_ROW;
        row *rows = make_rows(n);
        frame f = make_frame(rows, n, true);
        run_frame(&f);
        static fx_ui_pixel pixels[SURFACE_W * SURFACE_H];
        drawing d = { &f, fx_ui_batcher_create(&face, 0), fx_ui_raster_create(&face), fx_ui_target_of(pixels, SURFACE_W, SURFACE_H) };
        if (measure("render-batch-1k", run_batch, &d, &t)) {
            size_t instances;
            fx_ui_batcher_instances(d.batcher, &instances);
            snprintf(extra, sizeof extra, "\"commands\": %zu, \"instances\": %zu, \"ns_per_instance\": %.1f", f.commands, instances, per(t.median, instances));
            add("render-batch-1k", t, extra);
        }
        if (measure("render-raster-1k-1080p", run_raster, &d, &t)) {
            snprintf(extra, sizeof extra, "\"commands\": %zu, \"megapixels_per_s\": %.0f", f.commands, SURFACE_W * SURFACE_H / (double)t.median * 1e3);
            add("render-raster-1k-1080p", t, extra);
        }
        fx_ui_batcher_destroy(d.batcher), fx_ui_raster_destroy(d.raster), fx_ui_destroy(f.ui), free(rows);
    } else {
        printf("%-46s skipped: no text font\n", "atlas-*-ascii-16px");
    }
    free(bytes);

    static const char *const cjk_fonts[] = { "msyh.ttc", "simsun.ttc", "NotoSansCJK-Regular.ttc" };
    bytes = read_first(fonts, cjk_fonts, 3, &len, &font_name);
    if (bytes && !fx_font_init_member(&face, bytes, len, 0)) {
        uint16_t *glyphs = malloc(3000 * sizeof *glyphs);
        size_t count = 0;
        for (uint32_t cp = 0x4E00; count < 3000 && cp <= 0x9FFF; cp++) {
            uint16_t g = fx_font_glyph_for(&face, cp);
            if (g) glyphs[count++] = g;
        }
        fill a = { fx_ui_atlas_create(2048, 2048), &face, glyphs, count, 24, true };
        if (measure("atlas-rebuild-cjk-3000-24px", run_fill, &a, &t)) {
            snprintf(extra, sizeof extra, "\"glyphs\": %zu, \"ns_per_glyph\": %.1f, \"glyphs_per_s\": %.0f, \"atlas\": \"2048x2048\", \"font\": \"%s\"", count,
                     per(t.median, count), 1e9 / per(t.median, count), font_name);
            add("atlas-rebuild-cjk-3000-24px", t, extra);
        }
        fx_ui_atlas_destroy(a.atlas);
        free(glyphs);
    } else {
        printf("%-46s skipped: no CJK font\n", "atlas-rebuild-cjk-3000-24px");
    }
    free(bytes);
    if (json) fprintf(json, "\n ]}\n"), fclose(json), printf("wrote %s\n", out_path);
    return 0;
}
