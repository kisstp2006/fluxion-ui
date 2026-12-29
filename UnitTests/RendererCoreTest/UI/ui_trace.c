/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Scenes played through the C API, every frame's commands and what the
 * interface answers written out word by word: with --write into a file, or
 * else checked against one the Zig library wrote from these same scenes, word
 * for word, the first difference reported where it is. A second file has the
 * pixels both renderers' code drew when it was last written, by this library:
 * the edges of letters are drawn otherwise than the Zig library did. */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fluxion_ui.h"

/* ---- The trace ------------------------------------------------------------ */

static FILE *out;
static uint32_t *expected;
static size_t expected_len, at, failures;
static char where[160];

static void word(uint32_t w, const char *what) {
    if (out) {
        fwrite(&w, 4, 1, out);
        return;
    }
    if (at >= expected_len) {
        if (failures++ < 1) fprintf(stderr, "trace ends before %s at %s\n", what, where);
        at++;
        return;
    }
    uint32_t want = expected[at++];
    if (want != w && failures++ < 12) {
        float a, b;
        memcpy(&a, &want, 4), memcpy(&b, &w, 4);
        fprintf(stderr, "%s: %s: Zig 0x%08x (%g), C 0x%08x (%g)\n", where, what, want, (double)a, w, (double)b);
    }
}
static void f32(float v, const char *what) {
    uint32_t w;
    memcpy(&w, &v, 4);
    word(w, what);
}
static void box(fx_ui_box b, const char *what) { f32(b.x, what), f32(b.y, what), f32(b.width, what), f32(b.height, what); }
static void color(fx_ui_color c, const char *what) { f32(c.r, what), f32(c.g, what), f32(c.b, what), f32(c.a, what); }
static void corners(fx_ui_corners c) { f32(c.top_left, "corner"), f32(c.top_right, "corner"), f32(c.bottom_right, "corner"), f32(c.bottom_left, "corner"); }
static void padding(fx_ui_padding p, const char *what) { word(p.left | (uint32_t)p.right << 16, what), word(p.top | (uint32_t)p.bottom << 16, what); }
static void bytes(const char *p, size_t len, const char *what) {
    word((uint32_t)len, what);
    for (size_t i = 0; i < len; i += 4) {
        uint32_t w = 0;
        memcpy(&w, p + i, len - i < 4 ? len - i : 4);
        word(w, what);
    }
}
static void cycle(fx_ui_cycle c) { f32(c.width, "cycle"), f32(c.frequency, "cycle"), f32(c.amplitude, "cycle"), f32(c.phase, "cycle"); }

static void effect(const fx_ui_effect *e) {
    word(e->kind, "effect kind");
    switch (e->kind) {
    case FX_UI_WAVE: cycle(e->as.wave.cycle), f32(e->as.wave.direction, "wave"); break;
    case FX_UI_PULSE: cycle(e->as.pulse); break;
    case FX_UI_SWING: cycle(e->as.swing); break;
    case FX_UI_JITTER: f32(e->as.jitter.radius.x, "jitter"), f32(e->as.jitter.radius.y, "jitter"), f32(e->as.jitter.rotation, "jitter"); break;
    case FX_UI_TRANSFORM:
        f32(e->as.transform.translate.x, "move"), f32(e->as.transform.translate.y, "move"), f32(e->as.transform.scale.x, "move");
        f32(e->as.transform.scale.y, "move"), f32(e->as.transform.rotate, "move");
        break;
    case FX_UI_GRADIENT:
        f32(e->as.gradient.speed, "gradient"), word(e->as.gradient.count, "gradient count");
        for (int k = 0; k < e->as.gradient.count; k++) f32(e->as.gradient.stops[k].at, "stop"), color(e->as.gradient.stops[k].color, "stop");
        break;
    default:
        word(e->as.reveal.kind | (uint32_t)e->as.reveal.out << 8, "reveal"), f32(e->as.reveal.speed, "reveal");
        f32(e->as.reveal.trail, "reveal"), f32(e->as.reveal.delay, "reveal"), word(e->as.reveal.clock, "reveal clock");
    }
}

static void command(const fx_ui_command *c) {
    word(c->kind, "kind"), box(c->box, "box"), word(c->id, "id"), word((uint32_t)(int32_t)c->z_index, "z");
    const fx_ui_transform *t = &c->transform;
    f32(t->x_axis.x, "transform"), f32(t->x_axis.y, "transform"), f32(t->y_axis.x, "transform"), f32(t->y_axis.y, "transform");
    f32(t->origin.x, "transform"), f32(t->origin.y, "transform");
    switch (c->kind) {
    case FX_UI_COMMAND_SHADOW: {
        const fx_ui_shadow_command *s = &c->as.shadow;
        color(s->color, "shadow"), f32(s->blur, "blur"), corners(s->corner_radius), box(s->caster, "caster"), corners(s->caster_radius);
        break;
    }
    case FX_UI_COMMAND_RECTANGLE: {
        const fx_ui_rectangle_command *r = &c->as.rectangle;
        color(r->color, "fill"), word(r->has_gradient, "has gradient");
        if (r->has_gradient) color(r->gradient.to, "gradient to"), word(r->gradient.toward, "toward");
        corners(r->corner_radius);
        break;
    }
    case FX_UI_COMMAND_BORDER: {
        const fx_ui_border_command *b = &c->as.border;
        color(b->color, "border"), padding(b->width, "border width"), corners(b->corner_radius), word(b->position, "position");
        break;
    }
    case FX_UI_COMMAND_TEXT: {
        const fx_ui_text_command *x = &c->as.text;
        bytes(x->text, x->len, "text"), word(x->first, "first"), color(x->color, "text color");
        word(x->font_size | (uint32_t)x->letter_spacing << 16, "font size"), word(x->line_height | (uint32_t)x->font << 16, "line height");
        word(x->has_outline | (uint32_t)x->silhouette << 8, "outline");
        if (x->has_outline) color(x->outline.color, "outline"), word(x->outline.width, "outline");
        word(x->effect_count, "effects");
        for (uint32_t k = 0; k < x->effect_count; k++) effect(&x->effects[k]);
        break;
    }
    case FX_UI_COMMAND_IMAGE: {
        const fx_ui_image_command *i = &c->as.image;
        color(i->background_color, "image background"), corners(i->corner_radius), word(i->texture, "texture"), box(i->source, "source");
        color(i->tint, "tint"), word(i->has_nine_slice, "nine");
        if (i->has_nine_slice) {
            const fx_ui_nine_slice *n = &i->nine_slice;
            f32(n->source_left, "nine"), f32(n->source_right, "nine"), f32(n->source_top, "nine"), f32(n->source_bottom, "nine");
            padding(n->border, "nine border");
        }
        break;
    }
    case FX_UI_COMMAND_CUSTOM: word(c->as.custom.data, "custom"), color(c->as.custom.tint, "custom tint"); break;
    default: break;
    }
}

/* ---- Frames --------------------------------------------------------------- */

static const char *scene;
static int frame_number;

static void end_frame(fx_ui *ui) {
    const fx_ui_command *list;
    size_t count;
    snprintf(where, sizeof where, "%s frame %d", scene, frame_number);
    int status = fx_ui_end(ui, &list, &count);
    word((uint32_t)status, "status");
    word((uint32_t)count, "command count");
    for (size_t k = 0; k < count; k++) {
        snprintf(where, sizeof where, "%s frame %d command %zu", scene, frame_number, k);
        command(&list[k]);
    }
    snprintf(where, sizeof where, "%s frame %d queries", scene, frame_number);
    word(fx_ui_focus_id(ui), "focus"), word(fx_ui_cursor(ui), "cursor");
    word(fx_ui_wants_pointer(ui) | fx_ui_wants_keyboard(ui) << 1 | fx_ui_holds_every_key(ui) << 2 | fx_ui_navigable(ui) << 3 |
             fx_ui_dragging_content(ui) << 4 | fx_ui_dragging_scrollbar(ui) << 5, "wants");
    fx_ui_box caret;
    bool has_caret = fx_ui_caret(ui, &caret);
    word(has_caret, "has caret");
    if (has_caret) box(caret, "caret");
    size_t over_count;
    const uint32_t *over = fx_ui_pointer_over(ui, &over_count);
    word((uint32_t)over_count, "over count");
    for (size_t k = 0; k < over_count; k++) word(over[k], "over");
    fx_ui_spill spills[16];
    size_t spilled = fx_ui_spills(ui, spills, 16);
    word((uint32_t)spilled, "spills");
    for (size_t k = 0; k < spilled; k++) {
        word(spills[k].id, "spill"), f32(spills[k].over_x, "spill x"), f32(spills[k].over_y, "spill y");
        box(spills[k].box, "spill box"), box(spills[k].within, "spill within"), bytes(spills[k].text.ptr, spills[k].text.len, "spill text");
    }
    frame_number++;
}

static fx_ui *ui;
static void begin(float w, float h) { fx_ui_begin(ui, FX_UI_SURFACE(w, h)); }
static void start(const char *name) {
    scene = name;
    frame_number = 0;
    if (ui) fx_ui_destroy(ui);
    ui = fx_ui_create();
    fx_ui_set_monospace(ui, 0.5f, 1.25f);
}
#define S(x) FX_UI_STR(x)
#define OPEN(...) fx_ui_open(ui, &(fx_ui_declaration){ __VA_ARGS__ })
#define EMPTY(...) fx_ui_empty(ui, &(fx_ui_declaration){ __VA_ARGS__ })
#define CLOSE() fx_ui_close(ui)
#define TEXT(s, ...) fx_ui_text(ui, S(s), &(fx_ui_text_style){ __VA_ARGS__ })
#define HEX(x) fx_ui_hex(x)
static void flag(bool b, const char *what) { word(b, what); }
static void str(fx_ui_str s, const char *what) { bytes(s.ptr, s.len, what); }

/* ---- Scenes --------------------------------------------------------------- */

static void sizing(void) {
    start("sizing");
    for (int f = 0; f < 3; f++) {
        float w = f == 0 ? 800 : f == 1 ? 420 : 160;
        begin(w, 600);
        OPEN(.id = S("root"), .width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM, .padding = FX_UI_PAD_ALL(8), .gap = 6);
        OPEN(.id = S("row"), .width = FX_UI_GROW, .height = FX_UI_FIXED(40), .gap = 4, .background_color = HEX(0x202020));
        EMPTY(.width = FX_UI_FIXED(60), .height = FX_UI_GROW, .background_color = HEX(0xFF0000));
        EMPTY(.width = FX_UI_GROW_WEIGHTED(2), .height = FX_UI_GROW, .background_color = HEX(0x00FF00));
        EMPTY(.width = FX_UI_GROW, .height = FX_UI_PERCENT(0.5f), .background_color = HEX(0x0000FF));
        EMPTY(.width = FX_UI_PERCENT_PLUS(0.1f, 5), .height = FX_UI_FIXED(10), .background_color = HEX(0xFFFF00));
        EMPTY(.width = FX_UI_FIXED_DOWN_TO(120, 30), .height = FX_UI_FIXED(12), .background_color = HEX(0x00FFFF));
        EMPTY(.width = FX_UI_RATIO(1.5f), .height = FX_UI_GROW, .background_color = HEX(0xFF00FF));
        EMPTY(.width = FX_UI_GROW_BETWEEN(20, 90), .height = FX_UI_GROW, .background_color = HEX(0x808080));
        CLOSE();
        OPEN(.id = S("center"), .width = FX_UI_GROW, .height = FX_UI_FIT_BETWEEN(30, 200), .align_x = FX_UI_CENTER_X,
             .align_y = FX_UI_BOTTOM, .padding = FX_UI_PAD_XY(10, 4), .background_color = HEX(0x303030));
        EMPTY(.width = FX_UI_FIXED(50), .height = FX_UI_FIXED(20), .background_color = HEX(0xAA0000));
        EMPTY(.width = FX_UI_AT_LEAST(30), .height = FX_UI_FIXED(25), .background_color = HEX(0x00AA00));
        CLOSE();
        OPEN(.id = S("wrap"), .width = FX_UI_GROW, .wrap = true, .gap = 5, .wrap_gap = 7, .padding = FX_UI_PAD_ALL(3), .align_x = FX_UI_RIGHT,
             .align_y = FX_UI_CENTER_Y, .background_color = HEX(0x404040));
        for (int k = 0; k < 13; k++) EMPTY(.width = FX_UI_FIXED(30 + (float)(k % 4) * 11), .height = FX_UI_FIXED(10 + (float)(k % 3) * 6),
                                         .background_color = fx_ui_hsv((float)k / 13, 0.7f, 0.9f, 1));
        EMPTY(.width = FX_UI_GROW_BETWEEN(40, 100), .height = FX_UI_FIXED(9), .background_color = HEX(0xFFFFFF));
        CLOSE();
        OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .gap = 3);
        EMPTY(.width = FX_UI_GROW, .height = FX_UI_GROW, .contain = 2, .background_color = HEX(0x112233));
        EMPTY(.width = FX_UI_GROW, .height = FX_UI_FIXED(50), .cover = 0.5f, .background_color = HEX(0x332211));
        OPEN(.width = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM, .clip = FX_UI_CLIP_BOTH, .background_color = HEX(0x223311));
        for (int k = 0; k < 5; k++) EMPTY(.width = FX_UI_FIXED(200), .height = FX_UI_FIXED(30));
        CLOSE();
        CLOSE();
        CLOSE();
        end_frame(ui);
    }
}

static void texts(void) {
    start("text");
    static const char *const marked[] = {
        "plain {color=red|red} and {b|bold} then {size=24|big} {opacity=0.5|half {hide|gone}} {color=#33CC99|hex} [literal]",
        "{wave|waving words} and {gradient|colours} {shadow_color=black_offset=-0.3,0.3|shade} {wave_a=1.5_w=4_p=0.25_r=90|spelt}",
        "{pulse|p} {swing|s} {jitter|j} {transform|t} {wave|{swing|both}} {color=(10,200,30)|rgb} { not a tag } stray }",
        "{type_in|typed out} {fade_in|fading} {scale_out|x} {type_in_id=a|one}{type_in_id=a|two} {fade_out|gone} {unclosed|runs on",
    };
    for (int f = 0; f < 3; f++) {
        float w = f == 0 ? 700 : f == 1 ? 300 : 120;
        begin(w, 900);
        OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM, .gap = 4, .padding = FX_UI_PAD_ALL(4));
        TEXT("The quick brown fox jumps over the lazy dog, again and again until the line runs out of room.", .font_size = 14);
        TEXT("Line one\nLine two is a little longer\n\nafter a blank", .wrap = FX_UI_WRAP_NEWLINE, .font_size = 12, .color = HEX(0xFFCC00));
        TEXT("A line that will not wrap but is cut short with an ellipsis when it is too wide", .wrap = FX_UI_WRAP_NONE, .font_size = 16);
        OPEN(.width = FX_UI_FIXED(150), .background_color = HEX(0x101010));
        TEXT("centred words in a box", .alignment = FX_UI_CENTER_X, .letter_spacing = 2, .line_height = 22, .font_size = 12);
        CLOSE();
        OPEN(.width = FX_UI_GROW);
        TEXT("right árvíztűrő tükörfúrógép 😀 end", .alignment = FX_UI_RIGHT, .outline = { HEX(0x000000), 2 }, .font = 3);
        CLOSE();
        for (int k = 0; k < 4; k++) fx_ui_markup(ui, (fx_ui_str){ marked[k], strlen(marked[k]) }, &(fx_ui_text_style){ .font_size = 18 });
        fx_ui_rich_text(ui, S("rich {b|bold one} and {size=30|huge} words {color=blue|blue} {img=icon|} {wave|moving} end"),
                        &(fx_ui_text_style){ .font_size = 14 }, &(fx_ui_rich){ .has_bold_font = f == 1, .bold_font = 1, .limited = f == 2, .visible = 12 });
        TEXT("", .font_size = 10);
        CLOSE();
        end_frame(ui);
        fx_ui_tick(ui, 0.25f);
    }
}

static void styles(void) {
    start("styles");
    static const fx_ui_nine_slice nine = { 0.25f, 0.25f, 0.25f, 0.25f, { 6, 6, 6, 6 } };
    for (int f = 0; f < 2; f++) {
        begin(640, 480);
        OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .wrap = true, .gap = 10, .wrap_gap = 10, .padding = FX_UI_PAD_ALL(10));
        EMPTY(.id = S("fill"), .width = FX_UI_FIXED(80), .height = FX_UI_FIXED(60), .background_color = HEX(0x336699), .corner_radius = FX_UI_RADIUS(12));
        EMPTY(.width = FX_UI_FIXED(80), .height = FX_UI_FIXED(60), .background_color = HEX(0xFFFFFF),
              .gradient = &(fx_ui_gradient){ HEX(0x000000), FX_UI_TOWARD_DOWN }, .corner_radius = { 4, 20, 8, 200 });
        EMPTY(.width = FX_UI_FIXED(80), .height = FX_UI_FIXED(60), .border = FX_UI_BORDER(HEX(0xFF8800), 3));
        EMPTY(.width = FX_UI_FIXED(80), .height = FX_UI_FIXED(60), .background_color = HEX(0x222222),
              .border = { HEX(0x00FF88), { 1, 2, 3, 4 }, FX_UI_BORDER_OUTSIDE }, .corner_radius = FX_UI_RADIUS(6));
        EMPTY(.width = FX_UI_FIXED(80), .height = FX_UI_FIXED(60), .background_color = HEX(0x444444), .shadow = FX_UI_SHADOW_DEFAULT,
              .corner_radius = FX_UI_RADIUS(10));
        EMPTY(.width = FX_UI_FIXED(80), .height = FX_UI_FIXED(60), .background_color = HEX(0x444444),
              .shadow = { { 0, 0, 0, 0.6f }, 16, { 3, 5 }, 4 }, .corner_radius = FX_UI_RADIUS(0));
        EMPTY(.width = FX_UI_FIXED(64), .height = FX_UI_FIXED(64), .image = &(fx_ui_image){ .texture = 7 }, .corner_radius = FX_UI_RADIUS(5));
        EMPTY(.width = FX_UI_FIXED(96), .height = FX_UI_FIXED(48),
              .image = &(fx_ui_image){ .texture = 8, .source = { 0, 0, 0.5f, 0.5f }, .tint = { 1, 0.5f, 0.5f, 1 }, .nine_slice = &nine,
                                       .background_color = HEX(0x111111) });
        EMPTY(.width = FX_UI_FIXED(50), .height = FX_UI_FIXED(50), .custom = 42, .background_color = HEX(0x777777));
        OPEN(.id = S("turned"), .width = FX_UI_FIXED(100), .height = FX_UI_FIXED(70), .background_color = HEX(0x993333),
             .rotate = &FX_UI_TURN(0.3f + 0.2f * (float)f), .scale = &FX_UI_SCALE(1.25f), .ink = &FX_UI_FADE(0.5f), .padding = FX_UI_PAD_ALL(5));
        OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .background_color = HEX(0x33AA33), .rotate_shape = &(fx_ui_rotation){ 1.0f, { 0, 0 }, true, false },
             .ink = &(fx_ui_ink){ 0.8f, { 1, 0.5f, 0.25f, 1 } });
        TEXT("inked", .font_size = 12, .outline = { HEX(0x0000FF), 1 });
        CLOSE();
        CLOSE();
        EMPTY(.width = FX_UI_FIXED(60), .height = FX_UI_FIXED(40), .background_color = HEX(0xAAAAAA), .z_index = 5,
              .rotate = &(fx_ui_rotation){ 3.0f, { 1, 1 }, false, true });
        EMPTY(.width = FX_UI_FIXED(60), .height = FX_UI_FIXED(40), .background_color = { 1, 1, 1, 0 }, .border = FX_UI_BORDER(HEX(0xFFFFFF), 0));
        CLOSE();
        end_frame(ui);
    }
}

static void floats(void) {
    start("floats");
    for (int f = 0; f < 2; f++) {
        begin(500, 400);
        OPEN(.id = S("root"), .width = FX_UI_GROW, .height = FX_UI_GROW, .padding = FX_UI_PAD_ALL(20), .gap = 10);
        OPEN(.id = S("anchor"), .width = FX_UI_FIXED(120), .height = FX_UI_FIXED(80), .background_color = HEX(0x224466), .clip = FX_UI_CLIP_BOTH);
        EMPTY(.id = S("tip"), .width = FX_UI_FIXED(90), .height = FX_UI_FIXED(30), .background_color = HEX(0xEEEE22),
              .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_PARENT, .anchor = { FX_UI_CENTER_X, FX_UI_TOP, FX_UI_CENTER_X, FX_UI_BOTTOM },
                                             .offset = { 0, 4 }, .z_index = 3 });
        EMPTY(.width = FX_UI_FIXED(200), .height = FX_UI_FIXED(20), .background_color = HEX(0xEE22EE),
              .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_PARENT, .offset = { 60, 60 }, .clip = FX_UI_CUT_TARGET });
        EMPTY(.width = FX_UI_FIXED(200), .height = FX_UI_FIXED(20), .background_color = HEX(0x22EEEE),
              .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_PARENT, .offset = { -30, 10 }, .clip = FX_UI_CUT_LIKE_CHILDREN });
        CLOSE();
        EMPTY(.width = FX_UI_FIXED(40), .height = FX_UI_FIXED(40), .background_color = HEX(0x666666));
        CLOSE();
        EMPTY(.id = S("menu"), .width = FX_UI_GROW_BETWEEN(10, 150), .height = FX_UI_PERCENT(0.25f), .background_color = HEX(0x335533),
              .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_ID, .to = S("anchor"),
                                             .fractions = &(fx_ui_fractions){ 0, 0, 1, f ? 1.0f : 0.5f }, .z_index = 1 });
        EMPTY(.width = FX_UI_FIXED(300), .height = FX_UI_FIXED(100), .background_color = HEX(0x553333),
              .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_ROOT, .anchor = { FX_UI_RIGHT, FX_UI_BOTTOM, FX_UI_RIGHT, FX_UI_BOTTOM },
                                             .offset = { 100, 50 }, .keep_on_screen = true, .z_index = -1 });
        EMPTY(.width = FX_UI_GROW, .height = FX_UI_FIXED(10), .background_color = HEX(0x999999),
              .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_ID, .to = S("nowhere") });
        end_frame(ui);
        fx_ui_set_pointer(ui, 90, 125, false);
    }
}

static const fx_ui_scrollbar bar = { .hide_after_seconds = 1, .track_color = { 1, 1, 1, 0.1f } };

static void scroll_list(int rows) {
    begin(400, 300);
    OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .padding = FX_UI_PAD_ALL(10));
    OPEN(.id = S("list"), .width = FX_UI_FIXED(200), .height = FX_UI_FIXED(200), .direction = FX_UI_TOP_TO_BOTTOM, .gap = 2,
         .clip = { .vertical = true, .horizontal = true, .scroll_y = true, .scroll_x = true, .scrollbar = &bar }, .background_color = HEX(0x111111),
         .padding = FX_UI_PAD_ALL(4));
    for (int k = 0; k < rows; k++) {
        char name[16];
        snprintf(name, sizeof name, "row-%d", k);
        OPEN(.id = { name, strlen(name) }, .width = FX_UI_FIXED(k == 3 ? 260.0f : 180.0f), .height = FX_UI_FIXED(24),
             .background_color = HEX(0x223344), .cursor = FX_UI_CURSOR_POINTING_HAND);
        TEXT("row", .font_size = 12);
        CLOSE();
    }
    CLOSE();
    EMPTY(.id = S("still"), .width = FX_UI_FIXED(100), .height = FX_UI_FIXED(100), .background_color = HEX(0x333333),
          .clip = { .vertical = true, .scroll_y = true, .no_drag_scroll = true });
    CLOSE();
    end_frame(ui);
}

static void scroll_dump(void) {
    fx_ui_scroll s;
    bool has = fx_ui_scroll_of(ui, S("list"), &s);
    flag(has, "has scroll");
    if (has) f32(s.position.x, "scroll x"), f32(s.position.y, "scroll y"), f32(s.content.height, "content"), f32(s.viewport.height, "viewport");
}

static void scrolling(void) {
    start("scroll");
    scroll_list(20);
    fx_ui_set_pointer(ui, 100, 100, false);
    scroll_list(20);
    flag(fx_ui_scroll_hovered(ui, 0, 37), "wheel");
    scroll_list(20), scroll_dump();
    /* A drag on the content, flung. */
    fx_ui_set_pointer(ui, 100, 150, true);
    for (int k = 1; k <= 6; k++) {
        fx_ui_tick(ui, 1.0f / 60);
        fx_ui_set_pointer(ui, 100, 150 - (float)k * 9, true);
        scroll_list(20), scroll_dump();
    }
    fx_ui_set_pointer(ui, 100, 96, false);
    for (int k = 0; k < 8; k++) fx_ui_tick(ui, 1.0f / 60), scroll_list(20), scroll_dump();
    /* The thumb dragged. */
    fx_ui_box list;
    fx_ui_box_of(ui, S("list"), &list);
    fx_ui_set_pointer(ui, list.x + list.width - 3, list.y + 20, false);
    scroll_list(20);
    fx_ui_set_pointer(ui, list.x + list.width - 3, list.y + 20, true);
    scroll_list(20);
    for (int k = 1; k <= 4; k++) fx_ui_set_pointer(ui, list.x + list.width - 3, list.y + 20 + (float)k * 15, true), scroll_list(20), scroll_dump();
    fx_ui_set_pointer(ui, 0, 0, false);
    fx_ui_scroll_to(ui, S("list"), 5, 9999);
    scroll_list(20), scroll_dump();
    fx_ui_scroll_by(ui, S("list"), 0, -100);
    scroll_list(12), scroll_dump();
    for (int k = 0; k < 6; k++) fx_ui_tick(ui, 0.3f), scroll_list(12);
    fx_ui_set_pointer(ui, 330, 60, true);
    scroll_list(12), scroll_dump();
    fx_ui_set_pointer(ui, 330, 60, false);
    scroll_list(3), scroll_dump();
}

static int told[5];
static void tell(void *context, const fx_ui_event *e) { told[(intptr_t)context] += 1 + (int)e->on_target; }

static void buttons(void) {
    const fx_ui_callback on_press = { tell, (void *)1 }, on_release = { tell, (void *)2 }, on_focus = { tell, (void *)3 };
    begin(400, 300);
    OPEN(.id = S("root"), .width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM, .gap = 6, .padding = FX_UI_PAD_ALL(10));
    for (int r = 0; r < 3; r++) {
        OPEN(.gap = 6);
        for (int c = 0; c < 3; c++) {
            char name[8] = { 'b', (char)('0' + r), (char)('0' + c), 0 };
            fx_ui_str id = { name, 3 };
            OPEN(.id = id, .width = FX_UI_FIXED(60), .height = FX_UI_FIXED(30), .background_color = HEX(0x335577),
                 .focus = &(fx_ui_focus){ .numbered = r == 2, .tab_index = (int16_t)(2 - c), .not_a_tab_stop = r == 1 && c == 1,
                                          .down = r == 0 && c == 2 ? S("b20") : (fx_ui_str){ 0 }, .keys = r == 2 && c == 2 ? FX_UI_KEYS_ALL : 0 },
                 .on_press = on_press, .on_release = on_release, .on_focus = on_focus, .cursor = FX_UI_CURSOR_POINTING_HAND,
                 .preserve_focus = r == 1 && c == 2, .capture = r == 0 && c == 1);
            word(fx_ui_hovered(ui) | fx_ui_pressed(ui) << 1 | fx_ui_just_pressed(ui) << 2 | fx_ui_just_released(ui) << 3 | fx_ui_focused(ui) << 4,
                 "button state");
            EMPTY(.width = FX_UI_FIXED(20), .height = FX_UI_FIXED(10), .background_color = HEX(0x999999), .passthrough = c == 0);
            CLOSE();
        }
        CLOSE();
    }
    CLOSE();
    end_frame(ui);
    for (int k = 0; k < 5; k++) word((uint32_t)told[k], "told");
    flag(fx_ui_is_pointer_over(ui, S("b11")), "over"), flag(fx_ui_is_pointer_within(ui, S("root")), "within");
    flag(fx_ui_is_element_pressed(ui, S("b00")), "pressed"), flag(fx_ui_is_element_released(ui, S("b00")), "released");
    flag(fx_ui_is_focused(ui, S("b00")), "focused");
}

static void input(void) {
    start("input");
    buttons();
    fx_ui_set_pointer(ui, 40, 25, false), buttons();
    fx_ui_set_pointer(ui, 40, 25, true), buttons();
    fx_ui_set_pointer(ui, 40, 25, false), buttons();
    fx_ui_set_pointer(ui, 100, 25, true), buttons();
    fx_ui_set_pointer(ui, 300, 250, false), buttons();
    fx_ui_set_pointer(ui, 170, 60, true), buttons();
    fx_ui_set_pointer(ui, 170, 60, false), buttons();
    static const uint8_t ways[] = { FX_UI_NEXT, FX_UI_NEXT, FX_UI_NEXT, FX_UI_PREVIOUS, FX_UI_DOWN, FX_UI_RIGHT_WAY, FX_UI_LEFT_WAY, FX_UI_UP,
                                    FX_UI_DOWN, FX_UI_DOWN, FX_UI_NEXT, FX_UI_RIGHT_WAY };
    for (size_t k = 0; k < sizeof ways; k++) flag(fx_ui_navigate(ui, ways[k]), "navigated"), word(fx_ui_focus_id(ui), "focus"), buttons();
    fx_ui_set_focus(ui, S("b01"));
    fx_ui_set_repeat(ui, 0.3f, 0.1f);
    for (int k = 0; k < 10; k++) {
        fx_ui_tick(ui, 0.07f);
        fx_ui_hold_navigation(ui, k < 8 ? FX_UI_NEXT : FX_UI_NO_WAY);
        word(fx_ui_stepped(ui), "stepped");
        buttons();
    }
    fx_ui_set_activate(ui, true), buttons();
    fx_ui_set_activate(ui, true), buttons();
    fx_ui_set_activate(ui, false), buttons();
    fx_ui_set_activate(ui, false), buttons();
    fx_ui_set_cursor(ui, FX_UI_CURSOR_CROSSHAIR), buttons();
    fx_ui_set_cursor(ui, FX_UI_CURSOR_NONE);
    fx_ui_clear_focus(ui), buttons();
}

static void field_view(const char *name) {
    fx_ui_str id = { name, strlen(name) }, value;
    bool has = fx_ui_text_value_of(ui, id, &value);
    flag(has, "has value");
    if (has) str(value, "value");
    flag(fx_ui_text_changed(ui, id), "changed"), flag(fx_ui_text_submitted(ui, id), "submitted");
    fx_ui_edit_view view;
    if (fx_ui_focused_edit(ui, &view)) str(view.shown, "shown"), word((uint32_t)view.cursor, "cursor"), word((uint32_t)view.anchor, "anchor");
}

static void form(void) {
    begin(500, 400);
    OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM, .gap = 8, .padding = FX_UI_PAD_ALL(10));
    fx_ui_text_input(ui, &(fx_ui_declaration){ .id = S("name"), .width = FX_UI_FIXED(200), .padding = FX_UI_PAD_XY(6, 3), .background_color = HEX(0x202020),
                                               .border = FX_UI_BORDER(HEX(0x505050), 1) },
                     &(fx_ui_field){ .placeholder = S("Your name"), .font_size = 14 });
    fx_ui_text_input(ui, &(fx_ui_declaration){ .id = S("notes"), .width = FX_UI_FIXED(220), .height = FX_UI_FIXED(60), .padding = FX_UI_PAD_ALL(4),
                                               .background_color = HEX(0x202020) },
                     &(fx_ui_field){ .multiline = true, .drag_select = true, .font_size = 12, .scrollbar = &bar, .text_color = HEX(0xDDDDDD) });
    fx_ui_text_input(ui, &(fx_ui_declaration){ .id = S("secret"), .width = FX_UI_FIXED(120), .background_color = HEX(0x202020) },
                     &(fx_ui_field){ .password = true, .max_length = 8, .selection_color = HEX(0x884400) });
    fx_ui_text_input(ui, &(fx_ui_declaration){ .id = S("marked"), .width = FX_UI_FIXED(300), .background_color = HEX(0x202020) },
                     &(fx_ui_field){ .markup = true, .font_size = 16 });
    CLOSE();
    end_frame(ui);
    field_view("name"), field_view("notes"), field_view("secret"), field_view("marked");
}

static fx_ui_str act(uint8_t kind, uint8_t to, bool select) { return fx_ui_text_action(ui, (fx_ui_action){ kind, to, select, { 0 } }); }

static void fields(void) {
    start("fields");
    form();
    fx_ui_box name;
    fx_ui_box_of(ui, S("name"), &name);
    fx_ui_set_pointer(ui, name.x + 10, name.y + 5, true), form();
    fx_ui_set_pointer(ui, name.x + 10, name.y + 5, false), form();
    fx_ui_type_text(ui, S("Hello wörld, again")), form();
    act(FX_UI_EDIT_MOVE, FX_UI_TO_WORD_LEFT, false), act(FX_UI_EDIT_MOVE, FX_UI_TO_WORD_LEFT, true), form();
    str(act(FX_UI_EDIT_COPY, 0, false), "copied"), form();
    str(act(FX_UI_EDIT_CUT, 0, false), "cut"), form();
    act(FX_UI_EDIT_MOVE, FX_UI_TO_START, false);
    fx_ui_text_action(ui, (fx_ui_action){ .kind = FX_UI_EDIT_PASTE, .text = S("<< ") }), form();
    act(FX_UI_EDIT_BACKSPACE_WORD, 0, false), act(FX_UI_EDIT_DELETE, 0, false), form();
    act(FX_UI_EDIT_UNDO, 0, false), form();
    act(FX_UI_EDIT_UNDO, 0, false), act(FX_UI_EDIT_REDO, 0, false), form();
    act(FX_UI_EDIT_SELECT_ALL, 0, false), act(FX_UI_EDIT_DELETE_WORD, 0, false), act(FX_UI_EDIT_SUBMIT, 0, false), form();
    for (int k = 0; k < 4; k++) fx_ui_tick(ui, 0.3f), form();
    /* Clicked twice, a word; with shift, further. */
    fx_ui_set_text_value(ui, S("name"), S("one two three four five six seven eight")), form();
    for (int k = 0; k < 2; k++) {
        fx_ui_set_pointer(ui, name.x + 40, name.y + 5, true), form();
        fx_ui_tick(ui, 0.1f), fx_ui_set_pointer(ui, name.x + 40, name.y + 5, false), form();
    }
    fx_ui_set_shift(ui, true);
    fx_ui_set_pointer(ui, name.x + 150, name.y + 5, true), form();
    fx_ui_set_pointer(ui, name.x + 150, name.y + 5, false), form();
    fx_ui_set_shift(ui, false);
    act(FX_UI_EDIT_MOVE, FX_UI_TO_END, false), form();
    /* The notes: lines, a drag selection, arrows up and down. */
    fx_ui_box notes;
    fx_ui_box_of(ui, S("notes"), &notes);
    fx_ui_set_pointer(ui, notes.x + 20, notes.y + 10, true), form();
    fx_ui_set_pointer(ui, notes.x + 20, notes.y + 10, false), form();
    fx_ui_type_text(ui, S("first line of notes that wraps around")), act(FX_UI_EDIT_SUBMIT, 0, false);
    fx_ui_type_text(ui, S("second\nthird\nfourth\nfifth\nsixth")), form();
    act(FX_UI_EDIT_MOVE, FX_UI_TO_UP, false), act(FX_UI_EDIT_MOVE, FX_UI_TO_UP, true), form();
    act(FX_UI_EDIT_MOVE, FX_UI_TO_TEXT_START, false), act(FX_UI_EDIT_MOVE, FX_UI_TO_DOWN, false), act(FX_UI_EDIT_MOVE, FX_UI_TO_RIGHT, true), form();
    fx_ui_set_pointer(ui, notes.x + 10, notes.y + 5, true), form();
    for (int k = 1; k < 5; k++) fx_ui_set_pointer(ui, notes.x + 10 + (float)k * 20, notes.y + 5 + (float)k * 9, true), form();
    fx_ui_set_pointer(ui, notes.x + 90, notes.y + 41, false), form();
    flag(fx_ui_scroll_hovered(ui, 0, 10), "field wheel"), form();
    /* The secret and the markup. */
    fx_ui_set_focus(ui, S("secret"));
    fx_ui_type_text(ui, S("hunter2 and more")), form();
    act(FX_UI_EDIT_MOVE, FX_UI_TO_LEFT, true), act(FX_UI_EDIT_MOVE, FX_UI_TO_LEFT, true), form();
    fx_ui_set_focus(ui, S("marked"));
    fx_ui_type_text(ui, S("[color=red]red[/color] [b]bold[/b] [wave]wave[/wave]")), form();
    act(FX_UI_EDIT_MOVE, FX_UI_TO_LEFT, false), act(FX_UI_EDIT_BACKSPACE, 0, false), act(FX_UI_EDIT_MOVE, FX_UI_TO_WORD_LEFT, true), form();
    fx_ui_replace_focused_text(ui, S("[i]ime[/i] text"), 3, 7), form();
    fx_ui_submit_focused(ui), form();
    fx_ui_tick(ui, 0.6f), form();
}

static void pickers(void) {
    start("picker");
    fx_ui_picker_state state = fx_ui_picker_state_of(fx_ui_hex(0x3366CC));
    static const fx_ui_color swatches[] = { { 1, 0, 0, 1 }, { 0, 1, 0, 0.5f }, { 0.2f, 0.2f, 0.8f, 1 } };
    fx_ui_picker_options options = fx_ui_picker_options_default();
    options.swatches = swatches, options.swatch_count = 3;
    fx_ui_box square, hue;
    for (int f = 0; f < 16; f++) {
        if (f == 1) fx_ui_box_of(ui, S("color-picker-square"), &square), fx_ui_set_pointer(ui, square.x + 30, square.y + 40, true);
        if (f == 2) fx_ui_set_pointer(ui, square.x + 500, square.y - 9, true);
        if (f == 3) fx_ui_set_pointer(ui, 0, 0, false);
        if (f == 4) fx_ui_box_of(ui, S("color-picker-hue"), &hue), fx_ui_set_pointer(ui, hue.x + 5, hue.y + 70, true);
        if (f == 5) fx_ui_set_pointer(ui, hue.x + 5, hue.y + 70, false);
        if (f == 6) state.mode = FX_UI_PICK_WHEEL;
        if (f == 8) fx_ui_box_of(ui, S("color-picker-wheel"), &square), fx_ui_set_pointer(ui, square.x + 30, square.y + 120, true);
        if (f == 9) fx_ui_set_pointer(ui, square.x + 31, square.y + 121, false);
        if (f == 10) fx_ui_set_focus(ui, S("color-picker-hex"));
        if (f == 11) act(FX_UI_EDIT_SELECT_ALL, 0, false), fx_ui_type_text(ui, S("#80FF40"));
        if (f == 12) fx_ui_set_focus(ui, S("color-picker-G"));
        if (f == 13) act(FX_UI_EDIT_SELECT_ALL, 0, false), fx_ui_type_text(ui, S("17"));
        if (f == 14) fx_ui_clear_focus(ui), fx_ui_box_of(ui, S("color-picker-swatch-1"), &square), fx_ui_set_pointer(ui, square.x + 2, square.y + 2, true);
        if (f == 15) fx_ui_set_pointer(ui, square.x + 2, square.y + 2, false);
        begin(500, 500);
        OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .padding = FX_UI_PAD_ALL(10));
        flag(fx_ui_picker(ui, &state, &options), "picked");
        CLOSE();
        end_frame(ui);
        f32(state.hue, "hue"), f32(state.saturation, "saturation"), f32(state.value, "value"), f32(state.alpha, "alpha");
        word(state.mode | (uint32_t)state.held << 8, "mode");
    }
    char hex[10];
    bytes(hex, fx_ui_hex_of(hex, fx_ui_picker_color(&state)), "hex");
    uint8_t pixels[24 * 24 * 4];
    fx_ui_wheel_pixels(24, pixels);
    bytes((const char *)pixels, sizeof pixels, "wheel");
}

static void surfaces(void) {
    start("surface");
    for (int f = 0; f < 2; f++) {
        fx_ui_begin(ui, (fx_ui_surface){ 640, 360, f ? 1.5f : 0.75f, { 10, 20, 30, 5 } });
        OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .padding = FX_UI_PAD_ALL(7), .gap = 5, .corner_radius = FX_UI_RADIUS(3),
             .border = FX_UI_BORDER(HEX(0xFFFFFF), 1), .shadow = { { 0, 0, 0, 0.5f }, 4, { 2, 2 }, 1 });
        EMPTY(.width = FX_UI_FIXED(100), .height = FX_UI_GROW_BETWEEN(10, 50), .background_color = HEX(0x445566));
        TEXT("scaled text that wraps", .font_size = 12);
        EMPTY(.width = FX_UI_FIXED(30), .height = FX_UI_FIXED(30), .background_color = HEX(0x665544),
              .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_ROOT, .offset = { 700, 0 }, .keep_on_screen = true });
        CLOSE();
        end_frame(ui);
    }
}

static void spills(void) {
    start("spills");
    begin(300, 200);
    OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM);
    OPEN(.id = S("narrow"), .width = FX_UI_FIXED(50), .height = FX_UI_FIXED(20));
    EMPTY(.width = FX_UI_FIXED(80), .height = FX_UI_FIXED(30), .background_color = HEX(0x445566));
    CLOSE();
    OPEN(.width = FX_UI_FIXED(40));
    TEXT("unbreakable_word_here", .font_size = 12);
    CLOSE();
    EMPTY(.width = FX_UI_FIXED(500), .height = FX_UI_FIXED(10), .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_ROOT });
    CLOSE();
    end_frame(ui);
}

static void errors(void) {
    start("errors");
    begin(100, 100);
    OPEN(.width = FX_UI_GROW);
    end_frame(ui);
    begin(100, 100);
    CLOSE();
    end_frame(ui);
    begin(100, 100);
    EMPTY(.width = FX_UI_RATIO(1), .height = FX_UI_RATIO(1));
    end_frame(ui);
    begin(100, 100);
    for (int k = 0; k < 300; k++) OPEN(.width = FX_UI_GROW);
    for (int k = 0; k < 300; k++) CLOSE();
    end_frame(ui);
    begin(100, 100);
    end_frame(ui);
    begin(100, 100);
    EMPTY(.width = FX_UI_FIXED(10), .height = FX_UI_FIXED(10), .background_color = HEX(0xFFFFFF));
    end_frame(ui);
}

static void colours(void) {
    scene = "colours";
    snprintf(where, sizeof where, "colours");
    color(fx_ui_oklch(0.7f, 0.15f, 30), "oklch"), color(fx_ui_oklch(0.3f, 0.3f, -400), "oklch");
    color(fx_ui_hsv(1.7f, 0.5f, 0.5f, 2), "hsv"), color(fx_ui_lerp(HEX(0x102030), HEX(0xF0E0D0), 0.3f), "lerp");
    float hsv[3];
    fx_ui_to_hsv(fx_ui_hex(0x7F3FBF), hsv);
    f32(hsv[0], "to hsv"), f32(hsv[1], "to hsv"), f32(hsv[2], "to hsv");
    static const char *const named[] = { "red", "#12AB34", "(0.1, 0.2, 0.3)", "nonsense", "cornflowerblue", "(255, 0, 128)" };
    for (int k = 0; k < 6; k++) color(fx_ui_parse_color((fx_ui_str){ named[k], strlen(named[k]) }), "parse");
    for (int k = 0; k < 20; k++)
        f32(fx_ui_cycle_at((fx_ui_cycle){ 3, 0.5f, 0.3f, 0.25f }, (double)k * 0.37, (float)k), "cycle");
    word(fx_ui_identify(S("hello")), "id"), word(fx_ui_identify(S("")), "id");
}

/* ---- The CPU renderer ----------------------------------------------------- */

/* Drawn by fluxion_ui_draw.h here and by the Zig renderer in the Zig run, from
 * the same frame. */
typedef struct trace_raster trace_raster;
trace_raster *trace_raster_create(const uint8_t *regular, size_t regular_len, const uint8_t *emoji, size_t emoji_len, const uint32_t *image,
                                  uint32_t iw, uint32_t ih);
int trace_raster_draw(trace_raster *t, fx_ui *ui, const fx_ui_command *list, size_t count, uint32_t *pixels, uint32_t w, uint32_t h, double time,
                      bool region);
int trace_atlas(trace_raster *t, const uint32_t *codepoints, size_t n, uint16_t size, uint8_t *pixels, uint32_t side, float *entries);
void trace_raster_destroy(trace_raster *t);
/* The GPU renderer's frame: its instances (24 floats each) and batches (ten
 * words each: first, count, has scissor, x, y, width, height, has texture,
 * texture, custom). */
int trace_batch(trace_raster *t, fx_ui *ui, const fx_ui_command *list, size_t count, float w, float h, double time, const uint32_t *textures,
                size_t texture_count, const float **instances, size_t *instance_count, const uint32_t **batches, size_t *batch_count);

#ifndef UI_TRACE_ZIG
#include "fluxion_ui_draw.h"

struct trace_raster {
    fx_font faces[2];
    fx_ui_raster *raster;
    fx_ui_batcher *batcher;
    fx_ui_picture image;
};

int trace_batch(trace_raster *t, fx_ui *ui, const fx_ui_command *list, size_t count, float w, float h, double time, const uint32_t *textures,
                size_t texture_count, const float **instances, size_t *instance_count, const uint32_t **batches, size_t *batch_count) {
    (void)ui;
    static uint64_t handles[8];
    static uint32_t words[10 * 256];
    if (!t->batcher) {
        t->batcher = fx_ui_batcher_create(&t->faces[0], 0);
        const fx_font *faces[2] = { &t->faces[0], &t->faces[1] };
        fx_ui_batcher_set_faces(t->batcher, faces, 2);
        fx_ui_batcher_set_fallbacks(t->batcher, (const uint16_t[]){ 1 }, 1);
    }
    for (size_t k = 0; k < texture_count; k++) handles[k] = textures[k];
    fx_ui_batcher_set_textures(t->batcher, handles, texture_count);
    fx_ui_batcher_set_time(t->batcher, time);
    int status = fx_ui_batcher_build(t->batcher, list, count, w, h);
    if (status) return status;
    *instances = (const float *)fx_ui_batcher_instances(t->batcher, instance_count);
    const fx_ui_batch *b = fx_ui_batcher_batches(t->batcher, batch_count);
    for (size_t k = 0; k < *batch_count && k < 256; k++) {
        uint32_t *o = words + k * 10;
        o[0] = b[k].first, o[1] = b[k].count, o[2] = b[k].has_scissor, o[3] = (uint32_t)b[k].scissor.x, o[4] = (uint32_t)b[k].scissor.y;
        o[5] = b[k].scissor.width, o[6] = b[k].scissor.height, o[7] = b[k].has_texture, o[8] = (uint32_t)b[k].texture, o[9] = b[k].custom;
    }
    *batches = words;
    return 0;
}

trace_raster *trace_raster_create(const uint8_t *regular, size_t regular_len, const uint8_t *emoji, size_t emoji_len, const uint32_t *image,
                                  uint32_t iw, uint32_t ih) {
    trace_raster *t = calloc(1, sizeof *t);
    if (fx_font_init(&t->faces[0], regular, regular_len) || fx_font_init(&t->faces[1], emoji, emoji_len)) return free(t), NULL;
    t->raster = fx_ui_raster_create(&t->faces[0]);
    const fx_font *faces[2] = { &t->faces[0], &t->faces[1] };
    fx_ui_raster_set_faces(t->raster, faces, 2);
    fx_ui_raster_set_fallbacks(t->raster, (const uint16_t[]){ 1 }, 1);
    t->image = (fx_ui_picture){ image, iw, ih };
    fx_ui_raster_set_images(t->raster, &t->image, 1);
    return t;
}

int trace_raster_draw(trace_raster *t, fx_ui *ui, const fx_ui_command *list, size_t count, uint32_t *pixels, uint32_t w, uint32_t h, double time,
                      bool region) {
    (void)ui;
    fx_ui_raster_set_time(t->raster, time);
    fx_ui_target target = fx_ui_target_of(pixels, w, h);
    if (region) target.has_region = true, target.region = (fx_ui_pixel_clip){ 20, 30, 250, 170 };
    return fx_ui_raster_draw(t->raster, &target, list, count, &(fx_ui_color){ 0.05f, 0.06f, 0.07f, 1 }, NULL, NULL);
}

int trace_atlas(trace_raster *t, const uint32_t *codepoints, size_t n, uint16_t size, uint8_t *pixels, uint32_t side, float *entries) {
    fx_ui_atlas *atlas = fx_ui_atlas_create(side, side);
    int status = 0;
    for (size_t k = 0; k < n && !status; k++) {
        uint16_t slot = codepoints[k] >= 0x1F000;
        fx_ui_atlas_entry e;
        status = fx_ui_atlas_glyph(atlas, &t->faces[slot], slot, fx_font_glyph_for(&t->faces[slot], codepoints[k]), size, &e);
        float *o = entries + k * 10;
        if (!status)
            o[0] = e.u0, o[1] = e.v0, o[2] = e.u1, o[3] = e.v1, o[4] = (float)e.width, o[5] = (float)e.height, o[6] = (float)e.left,
            o[7] = (float)e.top, o[8] = e.advance, o[9] = e.colored;
    }
    uint32_t w, h;
    if (!status) memcpy(pixels, fx_ui_atlas_pixels(atlas, &w, &h), (size_t)side * side * 4);
    fx_ui_atlas_destroy(atlas);
    return status;
}

void trace_raster_destroy(trace_raster *t) {
    fx_ui_batcher_destroy(t->batcher);
    fx_ui_raster_destroy(t->raster);
    free(t);
}
#endif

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

static uint32_t hash_of(uint32_t hash, const uint8_t *p, size_t len) {
    for (size_t k = 0; k < len; k++) hash = (hash ^ p[k]) * 16777619u;
    return hash;
}
enum { HASH_START = 0x811C9DC5 };

/* Each row of pixels as one word: a difference says which row. */
static void rows(const uint8_t *p, uint32_t width_bytes, uint32_t height, const char *what) {
    for (uint32_t y = 0; y < height; y++) {
        snprintf(where, sizeof where, "%s row %u", what, y);
        word(hash_of(HASH_START, p + (size_t)y * width_bytes, width_bytes), what);
    }
}

static void raster(trace_raster *t) {
    start("raster");
    enum { W = 320, H = 200 };
    static uint32_t pixels[W * H];
    static const fx_ui_nine_slice nine = { 0.25f, 0.25f, 0.25f, 0.25f, { 6, 6, 6, 6 } };
    static const char marked[] = "{wave|waving} {gradient|colours} {type_in|typed out} {fade_in|fading} {swing|s} {jitter|j} {pulse|p} "
                                 "{scale_in|grow} {transform|t} {shadow_color=black_offset=-0.3,0.3|shade} {wave|{swing|both}}";
    for (int f = 0; f < 4; f++) {
        begin(W, H);
        OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .wrap = true, .gap = 6, .wrap_gap = 6, .padding = FX_UI_PAD_ALL(6),
             .background_color = HEX(0x181818), .gradient = &(fx_ui_gradient){ HEX(0x283848), FX_UI_TOWARD_RIGHT });
        EMPTY(.width = FX_UI_FIXED(40), .height = FX_UI_FIXED(30), .background_color = HEX(0x336699), .corner_radius = FX_UI_RADIUS(12));
        EMPTY(.width = FX_UI_FIXED(40), .height = FX_UI_FIXED(30), .background_color = { 1, 1, 1, 0.7f },
              .gradient = &(fx_ui_gradient){ HEX(0x000000), FX_UI_TOWARD_DOWN }, .corner_radius = { 4, 20, 8, 200 });
        EMPTY(.width = FX_UI_FIXED(40), .height = FX_UI_FIXED(30), .border = FX_UI_BORDER(HEX(0xFF8800), 3), .corner_radius = FX_UI_RADIUS(8));
        EMPTY(.width = FX_UI_FIXED(40), .height = FX_UI_FIXED(30), .background_color = HEX(0x222222),
              .border = { { 0, 1, 0.5f, 0.6f }, { 1, 2, 3, 4 }, FX_UI_BORDER_OUTSIDE }, .corner_radius = FX_UI_RADIUS(6));
        EMPTY(.width = FX_UI_FIXED(40), .height = FX_UI_FIXED(30), .border = { HEX(0xFFFFFF), { 2, 2, 2, 2 }, FX_UI_BORDER_MIDDLE });
        EMPTY(.width = FX_UI_FIXED(40), .height = FX_UI_FIXED(30), .background_color = HEX(0x444444), .shadow = FX_UI_SHADOW_DEFAULT,
              .corner_radius = FX_UI_RADIUS(10));
        EMPTY(.width = FX_UI_FIXED(40), .height = FX_UI_FIXED(30), .background_color = { 0.3f, 0.3f, 0.3f, 0.5f },
              .shadow = { { 0, 0, 0, 0.6f }, 16, { 3, 5 }, 4 });
        EMPTY(.width = FX_UI_FIXED(32), .height = FX_UI_FIXED(32), .image = &(fx_ui_image){ .texture = 0 }, .corner_radius = FX_UI_RADIUS(5));
        EMPTY(.width = FX_UI_FIXED(48), .height = FX_UI_FIXED(28),
              .image = &(fx_ui_image){ .texture = 0, .source = { 0, 0, 0.5f, 0.5f }, .tint = { 1, 0.5f, 0.5f, 1 }, .nine_slice = &nine,
                                       .background_color = HEX(0x111111) });
        EMPTY(.width = FX_UI_FIXED(20), .height = FX_UI_FIXED(20), .image = &(fx_ui_image){ .texture = 1, .background_color = HEX(0x00FF00) });
        EMPTY(.width = FX_UI_FIXED(12), .height = FX_UI_FIXED(20), .image = &(fx_ui_image){ .texture = 2 });
        EMPTY(.width = FX_UI_FIXED(12), .height = FX_UI_FIXED(12), .image = &(fx_ui_image){ .texture = 5 }, .border = FX_UI_BORDER(HEX(0xFFFFFF), 1));
        OPEN(.width = FX_UI_FIXED(60), .height = FX_UI_FIXED(40), .background_color = HEX(0x993333), .rotate = &FX_UI_TURN(0.3f + 0.2f * (float)f),
             .scale = &FX_UI_SCALE(1.25f), .ink = &FX_UI_FADE(0.5f), .padding = FX_UI_PAD_ALL(4), .corner_radius = FX_UI_RADIUS(6),
             .border = FX_UI_BORDER(HEX(0xFFFFFF), 1));
        OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .background_color = HEX(0x33AA33),
             .image = &(fx_ui_image){ .texture = 0, .tint = { 1, 1, 1, 0.5f } });
        TEXT("inked", .font_size = 12, .outline = { HEX(0x0000FF), 1 });
        CLOSE();
        CLOSE();
        OPEN(.width = FX_UI_FIXED(90), .height = FX_UI_FIXED(24), .clip = FX_UI_CLIP_BOTH, .background_color = HEX(0x202040));
        TEXT("clipped words run far past the edge", .font_size = 14, .wrap = FX_UI_WRAP_NONE);
        OPEN(.width = FX_UI_FIXED(30), .height = FX_UI_FIXED(30), .clip = FX_UI_CLIP_BOTH, .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_PARENT, .offset = { 70, 10 } });
        EMPTY(.width = FX_UI_FIXED(20), .height = FX_UI_FIXED(20), .custom = 42, .background_color = HEX(0x777777));
        TEXT("in", .font_size = 12);
        CLOSE();
        CLOSE();
        TEXT("Hellö árvíztűrő 😀 🎉 fin", .font_size = 15, .letter_spacing = 1, .outline = { HEX(0x000000), 1 });
        TEXT("Tall line", .font_size = 11, .line_height = 30, .color = { 1, 0.8f, 0.2f, 0.8f });
        fx_ui_markup(ui, (fx_ui_str){ marked, sizeof marked - 1 }, &(fx_ui_text_style){ .font_size = 16 });
        CLOSE();
        const fx_ui_command *list;
        size_t count;
        snprintf(where, sizeof where, "raster frame %d", f);
        word((uint32_t)fx_ui_end(ui, &list, &count), "status");
        word((uint32_t)trace_raster_draw(t, ui, list, count, pixels, W, H, f * 0.3, f == 3), "draw");
        char what[32];
        snprintf(what, sizeof what, "raster frame %d", f);
        rows((const uint8_t *)pixels, W * 4, H, what);
        static const uint32_t textures[] = { 7, 7, 9 };
        const float *instances;
        const uint32_t *batches;
        size_t instance_count = 0, batch_count = 0;
        snprintf(where, sizeof where, "batch frame %d", f);
        word((uint32_t)trace_batch(t, ui, list, count, W, H, f * 0.3, textures, 3, &instances, &instance_count, &batches, &batch_count), "batch");
        word((uint32_t)instance_count, "instance count"), word((uint32_t)batch_count, "batch count");
        for (size_t k = 0; k < instance_count * 24; k++) {
            snprintf(where, sizeof where, "batch frame %d instance %zu", f, k / 24);
            f32(instances[k], "instance");
        }
        for (size_t k = 0; k < batch_count * 10; k++) word(batches[k], "batch word");
        fx_ui_tick(ui, 0.3f);
    }
    static const uint32_t glyphs[] = { 'A', 'g', '@', 0xE9, ' ', 'W', 0x1F600, 0x1F389, 'q' };
    static uint8_t atlas[256 * 256 * 4];
    float entries[9 * 10];
    for (int k = 0; k < 3; k++) {
        uint16_t size = k == 0 ? 14 : k == 1 ? 40 : 90;
        uint32_t side = k == 2 ? 64 : 256;
        memset(entries, 0, sizeof entries);
        snprintf(where, sizeof where, "atlas %d", k);
        int status = trace_atlas(t, glyphs, 9, size, atlas, side, entries);
        word((uint32_t)status, "atlas status");
        if (status) continue;
        for (int e = 0; e < 90; e++) f32(entries[e], "atlas entry");
        rows(atlas, side * 4, side, "atlas");
    }
}

/* ---- The edge of letters -------------------------------------------------- */

#ifndef UI_TRACE_ZIG
static void holds(bool so, const char *what) {
    if (so) return;
    failures++;
    fprintf(stderr, "letters with an edge: %s\n", what);
}

/* A line of thin letters close to each other, drawn with an edge round them
 * and without: the edge hides nothing of any letter, leaves no hole and ends
 * where it should, and the GPU renderers draw it with one quad a letter,
 * behind them all. */
static void edges(trace_raster *t) {
    enum { W = 160, H = 60, EDGE = 5, LETTERS = 8 };
    static uint32_t plain[W * H], edged[W * H];
    for (int with = 0; with < 2; with++) {
        start("edges");
        begin(W, H);
        OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .padding = FX_UI_PAD_ALL(12));
        TEXT("illinois", .font_size = 24, .outline = { HEX(0x0000FF), with ? EDGE : 0 });
        CLOSE();
        const fx_ui_command *list;
        size_t count;
        fx_ui_end(ui, &list, &count);
        holds(trace_raster_draw(t, ui, list, count, with ? edged : plain, W, H, 0, false) == 0, "drawn");
        const float *instances;
        const uint32_t *batches;
        size_t instance_count = 0, batch_count = 0;
        holds(trace_batch(t, ui, list, count, W, H, 0, NULL, 0, &instances, &instance_count, &batches, &batch_count) == 0, "batched");
        holds(instance_count == (with ? 2 * LETTERS : LETTERS), "one quad for a letter and one for its edge");
        const fx_ui_instance *quads = (const fx_ui_instance *)instances;
        for (size_t k = 0; with && k < instance_count; k++) holds((quads[k].color[0] == 0) == (k < LETTERS), "every edge is behind every letter");
    }
    size_t hidden = 0, holes = 0, beyond = 0;
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) {
            float nearest = W;
            for (int row = 0; row < H; row++)
                for (int column = 0; column < W; column++)
                    if ((plain[row * W + column] & 0xFF) > 0xC0) {
                        float away = sqrtf((float)((row - y) * (row - y) + (column - x) * (column - x)));
                        if (away < nearest) nearest = away;
                    }
            uint32_t red = edged[y * W + x] >> 16 & 0xFF, blue = edged[y * W + x] & 0xFF;
            /* Where the letter is not all of a pixel, what is behind it differs. */
            if (nearest == 0 && red + 8 < (plain[y * W + x] >> 16 & 0xFF)) hidden++;
            if (nearest <= EDGE - 1 && blue < 0xF0) holes++;
            if (nearest > EDGE + 2 && blue > 0x20) beyond++;
        }
    if (hidden || holes || beyond) fprintf(stderr, "letters with an edge: %zu pixels of letters hidden, %zu holes, %zu beyond it\n", hidden, holes, beyond);
    failures += hidden + holes + beyond;
}
#endif

/* ---- Letters between two pixels -------------------------------------------- */

#ifndef UI_TRACE_ZIG
/* The atlas's coverage at a place, in pixels of it, as a GPU blends the four
 * nearest. */
static float blended(const uint8_t *atlas, uint32_t side, float x, float y) {
    float left = floorf(x - 0.5f), top = floorf(y - 0.5f), sum = 0;
    for (int row = 0; row < 2; row++)
        for (int column = 0; column < 2; column++) {
            float across = left + (float)column, down = top + (float)row;
            if (across < 0 || down < 0 || across >= (float)side || down >= (float)side) continue;
            float part = (1 - fabsf(across + 0.5f - x)) * (1 - fabsf(down + 0.5f - y));
            sum += part * atlas[((size_t)down * side + (size_t)across) * 4 + 3];
        }
    return sum;
}

/* Wherever a letter stands, the pixels whose middles its quad covers have all
 * of it together, and nothing of the letter beside it in the atlas. */
static void between(trace_raster *t) {
    enum { W = 400, H = 60, SIZE = 17 };
    start("between");
    begin(W, H);
    OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .padding = FX_UI_PAD_ALL(12));
    TEXT("Hidden mill, dull door HH", .font_size = SIZE);
    CLOSE();
    const fx_ui_command *list;
    size_t count, instance_count = 0, batch_count = 0;
    fx_ui_end(ui, &list, &count);
    const float *instances;
    const uint32_t *batches;
    trace_batch(t, ui, list, count, W, H, 0, NULL, 0, &instances, &instance_count, &batches, &batch_count);
    uint32_t side, height;
    const uint8_t *atlas = fx_ui_atlas_pixels(fx_ui_batcher_atlas(t->batcher), &side, &height);
    const fx_ui_instance *quads = (const fx_ui_instance *)instances;
    size_t apart = 0, lost = 0;
    for (size_t k = 0; k < instance_count; k++) {
        const float *box = quads[k].rect, *uv = quads[k].uv;
        /* Its picture is what lies in the box without the half pixels round it. */
        float whole = 0, drawn = 0, from_x = uv[0] * (float)side, from_y = uv[1] * (float)side;
        for (uint32_t y = (uint32_t)ceilf(from_y); y < (uint32_t)(uv[3] * (float)side); y++)
            for (uint32_t x = (uint32_t)ceilf(from_x); x < (uint32_t)(uv[2] * (float)side); x++) whole += atlas[(y * side + x) * 4 + 3];
        for (float y = ceilf(box[1] - 0.5f) + 0.5f; y < box[1] + box[3]; y++)
            for (float x = ceilf(box[0] - 0.5f) + 0.5f; x < box[0] + box[2]; x++) drawn += blended(atlas, side, from_x + x - box[0], from_y + y - box[1]);
        apart += fabsf(box[0] + 0.5f - __builtin_roundf(box[0] + 0.5f)) > 0.1f;
        lost += fabsf(whole - drawn) > whole / 1000 + 1;
    }
    if (apart < 5 || lost) fprintf(stderr, "letters between two pixels: %zu of %zu are, %zu are not whole\n", apart, instance_count, lost), failures++;
}
#endif

/* ---- Running -------------------------------------------------------------- */

static bool open_trace(const char *path, bool writing) {
    at = 0;
    if (writing) return (out = fopen(path, "wb")) != NULL;
    free(expected);
    size_t len;
    expected = (uint32_t *)read_file(path, &len);
    expected_len = expected ? len / 4 : 0;
    return expected != NULL;
}

static size_t close_trace(const char *path) {
    if (out) return fclose(out), out = NULL, 0;
    if (at != expected_len && failures++ < 12) fprintf(stderr, "%zu words read of %zu\n", at, expected_len);
    printf("%s: %zu words checked, %zu differences\n", path, at, failures);
    return failures;
}

int main(int argc, char **argv) {
    bool writing = argc > 1 && strcmp(argv[1], "--write") == 0;
    int first = writing ? 2 : 1;
    if (argc - first < 1) {
        fprintf(stderr, "usage: %s [--write] trace.bin [raster.bin]\n", argv[0]);
        return 2;
    }
    if (!open_trace(argv[first], writing)) return perror(argv[first]), 2;
    colours();
    sizing();
    texts();
    styles();
    floats();
    scrolling();
    input();
    fields();
    pickers();
    surfaces();
    spills();
    errors();
    size_t failed = close_trace(argv[first]);
    if (argc - first > 1) {
        /* The fonts are the system's: a machine without them skips this. */
        size_t regular_len, emoji_len;
        uint8_t *regular = read_file("C:/Windows/Fonts/segoeui.ttf", &regular_len), *emoji = read_file("C:/Windows/Fonts/seguiemj.ttf", &emoji_len);
        static uint32_t image[8 * 8];
        for (uint32_t k = 0; k < 64; k++) image[k] = 0xFF000000u | (k * 37 % 256) << 16 | (k * 11 % 256) << 8 | (k % 8) * 32;
        image[9] = 0x80402010u, image[18] = 0;
        trace_raster *t = regular && emoji ? trace_raster_create(regular, regular_len, emoji, emoji_len, image, 8, 8) : NULL;
        if (!t) {
            printf("raster: skipped, no Segoe UI here\n");
        } else if (open_trace(argv[first + 1], writing)) {
            /* Another version of the system's fonts has other letters. */
            uint32_t fonts = hash_of(hash_of(HASH_START, regular, regular_len), emoji, emoji_len);
            failures = 0;
            if (writing || (expected_len > 0 && expected[0] == fonts)) {
                word(fonts, "fonts");
                raster(t);
                failed += close_trace(argv[first + 1]);
            } else {
                printf("%s: skipped, its letters are of other versions of Segoe UI\n", argv[first + 1]);
            }
#ifndef UI_TRACE_ZIG
            failures = 0;
            edges(t);
            between(t);
            failed += failures;
#endif
            trace_raster_destroy(t);
        } else {
            return perror(argv[first + 1]), 2;
        }
        free(regular), free(emoji);
    }
    fx_ui_destroy(ui);
    free(expected);
    return failed != 0;
}
