/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The kit's controls, each made of the library's own elements and dressed
 * from the theme in effect: see fluxion_ui_kit.h. */

#include "fluxion_ui_internal.h"
#include "fluxion_ui_kit.h"

#define KIT_PI 3.14159265358979f

static const fx_ui_sizes *kit_sizes(const fx_ui *ui) { return &ui->kit->sizes; }
static fx_ui_color kit_ink(const fx_ui *ui, uint8_t ink) { return ui->kit->palette.ink[ink]; }
static void kit_open(fx_ui *ui, fx_ui_declaration d) { fx_ui_open(ui, &d); }
static void kit_empty(fx_ui *ui, fx_ui_declaration d) { fx_ui_empty(ui, &d); }
static void kit_say(fx_ui *ui, fx_ui_str words, uint16_t size, fx_ui_color c) {
    fx_ui_text(ui, words, &(fx_ui_text_style){ .color = c, .font_size = size, .wrap = FX_UI_WRAP_NONE });
}
static void kit_say_strong(fx_ui *ui, fx_ui_str words, uint16_t size, fx_ui_color c) {
    fx_ui_text(ui, words, &(fx_ui_text_style){ .color = c, .font_size = size, .font = kit_sizes(ui)->strong_font, .wrap = FX_UI_WRAP_NONE });
}
static void kit_dressed(fx_ui *ui, fx_ui_declaration d, uint8_t look, uint8_t state) { kit_open(ui, fx_ui_dress(ui, d, look, state)); }
static void kit_shape_open(fx_ui *ui, fx_ui_declaration d, kit_shape s) { kit_open(ui, kit_shaped(ui, d, s)); }
static void kit_rule(fx_ui *ui, fx_ui_declaration d) { kit_empty(ui, fx_ui_dress(ui, d, FX_UI_LOOK_RULE, FX_UI_STATE_NORMAL)); }
static bool kit_down(const fx_ui *ui) { return ui->pointer.state == FX_UI_PRESSED || ui->pointer.state == FX_UI_PRESSED_THIS_FRAME; }
static float kit_scale(const fx_ui *ui) { return ui_max(ui->scale, 0.0001f); }
static uint16_t kit_px(float v) { return (uint16_t)ui_clamp(__builtin_roundf(v), 0, 65535); }
static fx_ui_color kit_lift(fx_ui_color c, float t) { return fx_ui_lerp(c, (fx_ui_color){ 1, 1, 1, c.a }, t); }
/* The light text a control's words are in under the pointer. */
static fx_ui_color kit_lit_text(const fx_ui *ui) { return kit_lift(kit_ink(ui, FX_UI_INK_ACCENT), 0.3f); }
/* A box `side` square, its content in the middle. */
static fx_ui_declaration kit_square(float side) {
    return (fx_ui_declaration){ .width = FX_UI_FIXED(side), .height = FX_UI_FIXED(side), .align_x = FX_UI_CENTER_X, .align_y = FX_UI_CENTER_Y };
}
/* The room over and under a line of words that puts it in a field's middle. */
static uint16_t kit_centred(const fx_ui *ui, uint16_t font) {
    return (uint16_t)ui_max(0, floorf((kit_sizes(ui)->field_height - (float)font * 1.25f) / 2));
}
static fx_ui_declaration kit_round(fx_ui_declaration d, float across) {
    d.corner_radius = FX_UI_RADIUS(across / 2);
    return d;
}
static const fx_ui_clip kit_popup_clip = { .vertical = true, .scroll_y = true, .scrollbar = &(const fx_ui_scrollbar){ 0 } };

FX_UI_API fx_ui_color fx_ui_tone_color(const fx_ui *ui, uint8_t tone) {
    static const uint8_t inks[] = { FX_UI_INK_DIM_TEXT, FX_UI_INK_GOOD, FX_UI_INK_WARNING, FX_UI_INK_BAD };
    return kit_ink(ui, inks[tone < 4 ? tone : 0]);
}
/* The colour a plate about it is washed in: plain is the accent. */
static fx_ui_color kit_tone_ink(const fx_ui *ui, uint8_t tone) { return tone ? fx_ui_tone_color(ui, tone) : kit_ink(ui, FX_UI_INK_ACCENT); }
static uint16_t kit_tone_mark(uint8_t tone) {
    static const uint16_t marks[] = { FX_UI_ICON_INFO, FX_UI_ICON_CHECK, FX_UI_ICON_WARNING, FX_UI_ICON_ERROR };
    return marks[tone < 4 ? tone : 0];
}

/* ---- Icons ---------------------------------------------------------------- */

FX_UI_API void fx_ui_kit_set_icon(fx_ui *ui, uint16_t icon, fx_ui_str glyph) {
    if (icon == FX_UI_ICON_NONE || icon >= FX_UI_MAX_ICONS) return;
    size_t n = glyph.len < 7 ? glyph.len : 7;
    if (n) memcpy(ui->kit->glyphs[icon], glyph.ptr, n);
    ui->kit->glyphs[icon][n] = 0;
}

/* A line from (x0, y0) to (x1, y1), in fractions of a box `side` across,
 * round at its ends. */
static void kit_stroke(fx_ui *ui, float side, float x0, float y0, float x1, float y1, float thick, fx_ui_color c) {
    float ax = x0 * side, ay = y0 * side, dx = (x1 - x0) * side, dy = (y1 - y0) * side;
    float len = sqrtf(dx * dx + dy * dy) + thick;
    kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(len), .height = FX_UI_FIXED(thick), .background_color = c,
                                       .corner_radius = FX_UI_RADIUS(thick / 2), .passthrough = true,
                                       .floating = &(fx_ui_floating){ .offset = { ax + dx / 2 - len / 2, ay + dy / 2 - thick / 2 } },
                                       .rotate = &FX_UI_TURN(ui_atan2(dy, dx)) });
}

/* A disc, or a ring `ring` thick, `d` across, its middle at (x, y). */
static void kit_disc(fx_ui *ui, float side, float x, float y, float d, float ring, fx_ui_color c, float turn, bool square) {
    float across = d * side;
    kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(across), .height = FX_UI_FIXED(across),
                                       .background_color = ring > 0 ? (fx_ui_color){ 0 } : c,
                                       .border = ring > 0 ? FX_UI_BORDER(c, kit_px(ui_max(1, ring))) : (fx_ui_border){ 0 },
                                       .corner_radius = FX_UI_RADIUS(square ? across * 0.12f : across / 2), .passthrough = true,
                                       .floating = &(fx_ui_floating){ .offset = { x * side - across / 2, y * side - across / 2 } },
                                       .rotate = turn != 0 ? &FX_UI_TURN(turn) : NULL });
}

FX_UI_API void fx_ui_icon(fx_ui *ui, uint16_t icon, float size, fx_ui_color c) {
    float side = ui_max(1, __builtin_roundf(size));
    kit_open(ui, kit_square(side));
    if (icon < FX_UI_MAX_ICONS && ui->kit->glyphs[icon][0]) {
        uint16_t px = kit_px(side);
        fx_ui_str glyph = { ui->kit->glyphs[icon], strlen(ui->kit->glyphs[icon]) };
        fx_ui_text(ui, glyph, &(fx_ui_text_style){ .color = c, .font = kit_sizes(ui)->icon_font, .font_size = px, .line_height = px, .wrap = FX_UI_WRAP_NONE });
        fx_ui_close(ui);
        return;
    }
    float t = ui_max(1, side * 0.11f);
    switch (icon) {
    case FX_UI_ICON_CHECK: kit_stroke(ui, side, 0.2f, 0.52f, 0.42f, 0.74f, t, c), kit_stroke(ui, side, 0.42f, 0.74f, 0.8f, 0.3f, t, c); break;
    case FX_UI_ICON_CHEVRON_DOWN: kit_stroke(ui, side, 0.27f, 0.4f, 0.5f, 0.63f, t, c), kit_stroke(ui, side, 0.5f, 0.63f, 0.73f, 0.4f, t, c); break;
    case FX_UI_ICON_CHEVRON_UP: kit_stroke(ui, side, 0.27f, 0.6f, 0.5f, 0.37f, t, c), kit_stroke(ui, side, 0.5f, 0.37f, 0.73f, 0.6f, t, c); break;
    case FX_UI_ICON_CHEVRON_RIGHT: kit_stroke(ui, side, 0.4f, 0.27f, 0.63f, 0.5f, t, c), kit_stroke(ui, side, 0.63f, 0.5f, 0.4f, 0.73f, t, c); break;
    case FX_UI_ICON_CHEVRON_LEFT: kit_stroke(ui, side, 0.6f, 0.27f, 0.37f, 0.5f, t, c), kit_stroke(ui, side, 0.37f, 0.5f, 0.6f, 0.73f, t, c); break;
    case FX_UI_ICON_CLOSE: kit_stroke(ui, side, 0.28f, 0.28f, 0.72f, 0.72f, t, c), kit_stroke(ui, side, 0.72f, 0.28f, 0.28f, 0.72f, t, c); break;
    case FX_UI_ICON_PLUS: kit_stroke(ui, side, 0.5f, 0.2f, 0.5f, 0.8f, t, c); /* fall through */
    case FX_UI_ICON_MINUS: kit_stroke(ui, side, 0.2f, 0.5f, 0.8f, 0.5f, t, c); break;
    case FX_UI_ICON_SEARCH: kit_disc(ui, side, 0.42f, 0.42f, 0.5f, t, c, 0, false), kit_stroke(ui, side, 0.62f, 0.62f, 0.82f, 0.82f, t, c); break;
    case FX_UI_ICON_INFO:
        kit_disc(ui, side, 0.5f, 0.5f, 0.84f, t, c, 0, false), kit_disc(ui, side, 0.5f, 0.31f, 0.12f, 0, c, 0, false);
        kit_stroke(ui, side, 0.5f, 0.47f, 0.5f, 0.7f, t, c);
        break;
    case FX_UI_ICON_WARNING:
        kit_disc(ui, side, 0.5f, 0.5f, 0.64f, t, c, KIT_PI / 4, true), kit_stroke(ui, side, 0.5f, 0.32f, 0.5f, 0.54f, t, c);
        kit_disc(ui, side, 0.5f, 0.68f, 0.12f, 0, c, 0, false);
        break;
    case FX_UI_ICON_ERROR:
        kit_disc(ui, side, 0.5f, 0.5f, 0.84f, t, c, 0, false), kit_stroke(ui, side, 0.37f, 0.37f, 0.63f, 0.63f, t, c);
        kit_stroke(ui, side, 0.63f, 0.37f, 0.37f, 0.63f, t, c);
        break;
    case FX_UI_ICON_DOT: kit_disc(ui, side, 0.5f, 0.5f, 0.5f, 0, c, 0, false); break;
    case FX_UI_ICON_MENU:
        for (int k = 0; k < 3; k++) kit_stroke(ui, side, 0.22f, 0.3f + 0.2f * (float)k, 0.78f, 0.3f + 0.2f * (float)k, t, c);
        break;
    case FX_UI_ICON_MORE:
        for (int k = 0; k < 3; k++) kit_disc(ui, side, 0.25f + 0.25f * (float)k, 0.5f, 0.16f, 0, c, 0, false);
        break;
    default: break;
    }
    fx_ui_close(ui);
}

/* ---- Text and marks ------------------------------------------------------- */

FX_UI_API void fx_ui_note(fx_ui *ui, fx_ui_str words) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .padding = FX_UI_PAD_ALL(s->wide) });
    fx_ui_text(ui, words, &(fx_ui_text_style){ .color = kit_ink(ui, FX_UI_INK_DIM_TEXT), .font_size = s->font_size });
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_message(fx_ui *ui, fx_ui_str words, uint8_t tone) {
    fx_ui_text(ui, words, &(fx_ui_text_style){ .color = fx_ui_tone_color(ui, tone), .font_size = kit_sizes(ui)->small_size });
}

/* A heading's words: small, strong, spaced and in capitals. */
static void kit_heading_words(fx_ui *ui, fx_ui_str words, fx_ui_color c) {
    char upper[64];
    size_t n = words.len < sizeof upper ? words.len : sizeof upper;
    for (size_t i = 0; i < n; i++) upper[i] = words.ptr[i] >= 'a' && words.ptr[i] <= 'z' ? (char)(words.ptr[i] - 32) : words.ptr[i];
    fx_ui_text(ui, (fx_ui_str){ upper, n },
               &(fx_ui_text_style){ .color = c, .font_size = kit_sizes(ui)->smallest_size, .font = kit_sizes(ui)->strong_font, .letter_spacing = 1,
                                    .wrap = FX_UI_WRAP_NONE });
}

FX_UI_API void fx_ui_heading(fx_ui *ui, fx_ui_str words) { kit_heading_words(ui, words, kit_ink(ui, FX_UI_INK_DIM_TEXT)); }

FX_UI_API void fx_ui_chip(fx_ui *ui, fx_ui_str words, fx_ui_color background, fx_ui_color color) {
    kit_shape_open(ui, (fx_ui_declaration){ .padding = FX_UI_PAD_XY(kit_sizes(ui)->normal, 1) }, (kit_shape){ .fill = background });
    kit_say(ui, words, kit_sizes(ui)->smaller_size, color);
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_badge(fx_ui *ui, fx_ui_str words, bool accent) {
    const fx_ui_sizes *s = kit_sizes(ui);
    if (accent) return kit_say(ui, words, s->smaller_size, kit_ink(ui, FX_UI_INK_ACCENT));
    kit_dressed(ui, (fx_ui_declaration){ .padding = FX_UI_PAD_XY(s->normal, 0), .align_y = FX_UI_CENTER_Y }, FX_UI_LOOK_CHIP, FX_UI_STATE_NORMAL);
    kit_say(ui, words, s->smallest_size, fx_ui_look_text(ui, FX_UI_LOOK_CHIP, FX_UI_STATE_NORMAL));
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_keys(fx_ui *ui, fx_ui_str keys) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_shape_open(ui, (fx_ui_declaration){ .padding = { s->tight, s->tight, 0, 1 }, .align_y = FX_UI_CENTER_Y },
                   (kit_shape){ .fill = kit_ink(ui, FX_UI_INK_FIELD), .has_edge = true, .edge = kit_ink(ui, FX_UI_INK_BORDER) });
    kit_say(ui, keys, s->smaller_size, kit_ink(ui, FX_UI_INK_DIM_TEXT));
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_dot(fx_ui *ui, float side, fx_ui_color color, const fx_ui_floating *floating) {
    kit_empty(ui, kit_shaped(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(side), .height = FX_UI_FIXED(side), .floating = floating },
                             (kit_shape){ .fill = color, .round = side }));
}

FX_UI_API void fx_ui_fold(fx_ui *ui, fx_ui_str name, bool open, float size, fx_ui_color tint) {
    float t = fx_ui_toward(ui, name, FX_UI_MOTION_TURN, open ? 1.0f : 0.0f);
    if (t <= 0 || t >= 1) return fx_ui_icon(ui, t >= 1 ? FX_UI_ICON_CHEVRON_DOWN : FX_UI_ICON_CHEVRON_RIGHT, size, tint);
    float side = ui_max(1, __builtin_roundf(size));
    fx_ui_declaration d = kit_square(side);
    d.rotate = &FX_UI_TURN(KIT_PI / 2 * t);
    kit_open(ui, d);
    fx_ui_icon(ui, FX_UI_ICON_CHEVRON_RIGHT, size, tint);
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_progress(fx_ui *ui, fx_ui_str id, float fraction) {
    float tall = ui_max(4, __builtin_roundf(kit_sizes(ui)->field_height / 4));
    kit_open(ui, kit_round(fx_ui_dress(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_FIXED(tall),
                                                                 .clip = { .horizontal = true } },
                                       FX_UI_LOOK_WELL, FX_UI_STATE_NORMAL),
                           tall));
    kit_shape bar = { .fill = kit_ink(ui, FX_UI_INK_ACCENT), .round = tall };
    fx_ui_box box;
    if (fraction >= 0 || !id.len || !fx_ui_box_of(ui, id, &box)) {
        kit_empty(ui, kit_shaped(ui, (fx_ui_declaration){ .width = FX_UI_PERCENT(ui_clamp(fraction, 0, 1)), .height = FX_UI_GROW }, bar));
    } else {
        /* One that never ends: a third of it gliding along, again and again. */
        float across = box.width / kit_scale(ui), at = fmodf((float)ui->now * 0.8f, 1.4f) - 0.4f;
        kit_empty(ui, kit_shaped(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(across * 0.35f), .height = FX_UI_GROW,
                                                          .floating = &(fx_ui_floating){ .offset = { at * across, 0 } } },
                                 bar));
        ui->kit->moving = true;
    }
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_spinner(fx_ui *ui, float side, fx_ui_color color) {
    side = ui_max(8, side);
    kit_open(ui, kit_square(side));
    float lead = fmodf((float)ui->now * 1.25f, 1) * 8;
    for (int k = 0; k < 8; k++) {
        float turn = (float)k / 8 * 2 * KIT_PI, behind = fmodf(lead - (float)k + 8, 8);
        fx_ui_color c = color;
        c.a *= 0.2f + 0.8f * (1 - behind / 8);
        kit_disc(ui, side, 0.5f + 0.38f * ui_cos(turn), 0.5f + 0.38f * ui_sin(turn), 0.18f, 0, c, 0, false);
    }
    fx_ui_close(ui);
    ui->kit->moving = true;
}

FX_UI_API void fx_ui_separator(fx_ui *ui) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .padding = FX_UI_PAD_XY(s->normal, s->tight) });
    kit_rule(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(1) });
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_bar_divider(fx_ui *ui) {
    kit_rule(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(1), .height = FX_UI_FIXED(kit_sizes(ui)->field_height - 8) });
}

FX_UI_API void fx_ui_groove(fx_ui *ui) {
    kit_empty(ui, fx_ui_dress(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(2) }, FX_UI_LOOK_GROOVE, FX_UI_STATE_NORMAL));
}

FX_UI_API void fx_ui_callout(fx_ui *ui, fx_ui_str words, uint8_t tone) {
    const fx_ui_sizes *s = kit_sizes(ui);
    fx_ui_color ink = kit_tone_ink(ui, tone);
    kit_shape_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .padding = FX_UI_PAD_XY(s->wide, s->loose + s->hair), .gap = (uint16_t)(s->loose + s->hair) },
                   (kit_shape){ .fill = kit_alpha(ink, 0.08f), .has_edge = true, .edge = kit_alpha(ink, 0.3f), .corners = FX_UI_CORNERS_LARGE });
    fx_ui_icon(ui, kit_tone_mark(tone), s->font_size + 2, ink);
    fx_ui_text(ui, words, &(fx_ui_text_style){ .color = fx_ui_lerp(ink, kit_ink(ui, FX_UI_INK_TEXT), 0.65f), .font_size = s->small_size });
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_facts(fx_ui *ui, fx_ui_str id, const fx_ui_str (*rows)[2], size_t count, float label_width) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM }, FX_UI_LOOK_INSET, FX_UI_STATE_NORMAL);
    for (size_t at = 0; at < count; at++) {
        if (at) kit_rule(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(1) });
        kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(s->row_height + 2), .padding = FX_UI_PAD_XY(s->wide, 0),
                                          .align_y = FX_UI_CENTER_Y, .clip = { .horizontal = true } });
        kit_open(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(label_width) });
        kit_say(ui, rows[at][0], s->small_size, kit_ink(ui, FX_UI_INK_DIM_TEXT));
        fx_ui_close(ui);
        kit_say(ui, rows[at][1], s->small_size, kit_ink(ui, FX_UI_INK_TEXT));
        fx_ui_close(ui);
    }
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_path_text(fx_ui *ui, fx_ui_str path, const fx_ui_text_style *given) {
    fx_ui_text_style style = given ? *given : (fx_ui_text_style){ .font_size = kit_sizes(ui)->small_size };
    if (style.color.r == 0 && style.color.g == 0 && style.color.b == 0 && style.color.a == 0) style.color = kit_ink(ui, FX_UI_INK_TEXT);
    style.wrap = FX_UI_WRAP_NONE;
    size_t cut = path.len;
    while (cut && path.ptr[cut - 1] != '/') cut--;
    fx_ui_str name = { path.ptr + cut, path.len - cut };
    size_t dot = name.len;
    while (dot && name.ptr[dot - 1] != '.') dot--;
    size_t stem = dot <= 1 ? name.len : dot - 1;
    kit_open(ui, (fx_ui_declaration){ .gap = kit_sizes(ui)->normal, .align_y = FX_UI_CENTER_Y, .clip = { .horizontal = true } });
    kit_open(ui, (fx_ui_declaration){ .align_y = FX_UI_CENTER_Y, .clip = { .horizontal = true } });
    fx_ui_text(ui, (fx_ui_str){ name.ptr, stem }, &style);
    fx_ui_text_style quieter = style;
    quieter.color.a *= 0.65f;
    if (stem < name.len) fx_ui_text(ui, (fx_ui_str){ name.ptr + stem, name.len - stem }, &quieter);
    fx_ui_close(ui);
    quieter.color.a = style.color.a * 0.4f;
    if (cut) fx_ui_text(ui, (fx_ui_str){ path.ptr, cut }, &quieter);
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_empty_state(fx_ui *ui, uint16_t icon, fx_ui_str title, fx_ui_str hint) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM, .align_x = FX_UI_CENTER_X,
                                      .align_y = FX_UI_CENTER_Y, .gap = s->normal, .padding = FX_UI_PAD_ALL(s->wide) });
    if (icon) fx_ui_icon(ui, icon, (float)s->title_size * 2, kit_ink(ui, FX_UI_INK_DISABLED_TEXT));
    fx_ui_text(ui, title, &(fx_ui_text_style){ .color = kit_ink(ui, FX_UI_INK_DIM_TEXT), .font_size = s->name_size, .font = s->strong_font,
                                               .wrap = FX_UI_WRAP_NONE, .alignment = FX_UI_CENTER_X });
    if (hint.len) {
        kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW_BETWEEN(0, 440), .align_x = FX_UI_CENTER_X });
        fx_ui_text(ui, hint, &(fx_ui_text_style){ .color = kit_ink(ui, FX_UI_INK_DISABLED_TEXT), .font_size = s->small_size, .alignment = FX_UI_CENTER_X });
        fx_ui_close(ui);
    }
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_tooltip(fx_ui *ui, fx_ui_str words) {
    const fx_ui_sizes *s = kit_sizes(ui);
    bool low = ui->pointer.position.y > ui->surface.height * 0.75f;
    fx_ui_floating f = { .anchor = low ? (fx_ui_anchor){ FX_UI_LEFT, FX_UI_BOTTOM, FX_UI_LEFT, FX_UI_TOP }
                                       : (fx_ui_anchor){ FX_UI_LEFT, FX_UI_TOP, FX_UI_LEFT, FX_UI_BOTTOM },
                         .offset = { 0, low ? -4.0f : 4.0f }, .z_index = FX_UI_LAYER_DRAGGED, .keep_on_screen = true };
    kit_dressed(ui, (fx_ui_declaration){ .id = FX_UI_STR("tooltip"), .width = FX_UI_FIT_BETWEEN(0, 300), .padding = FX_UI_PAD_XY(s->loose, s->tight),
                                         .floating = &f, .passthrough = true },
                FX_UI_LOOK_TOOLTIP, FX_UI_STATE_NORMAL);
    fx_ui_text(ui, words, &(fx_ui_text_style){ .color = fx_ui_look_text(ui, FX_UI_LOOK_TOOLTIP, FX_UI_STATE_NORMAL), .font_size = s->small_size });
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_indent_guides(fx_ui *ui, uint32_t depth, float from, float step, float line_at) {
    for (uint32_t level = 0; level < depth; level++)
        kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(1), .height = FX_UI_GROW, .background_color = kit_ink(ui, FX_UI_INK_GUIDE),
                                           .passthrough = true,
                                           .floating = &(fx_ui_floating){ .offset = { from + (float)level * step + line_at, 0 }, .clip = FX_UI_CUT_TARGET } });
}

/* Days since 1970 as a year, month and day: Howard Hinnant's. */
static void kit_civil(int64_t days, int64_t *y, unsigned *m, unsigned *d) {
    days += 719468;
    int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    unsigned doe = (unsigned)(days - era * 146097), yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    *d = doy - (153 * mp + 2) / 5 + 1;
    *m = mp < 10 ? mp + 3 : mp - 9;
    *y = (int64_t)yoe + era * 400 + (*m <= 2);
}

FX_UI_API size_t fx_ui_ago(char out[32], int64_t then, int64_t now) {
    int64_t seconds = now > then ? now - then : 0, minute = 60, hour = 3600, day = 86400;
    kit_text t = { out, 0, 32 };
    if (seconds < minute) kit_adds(&t, "just now");
    else if (seconds < 2 * minute) kit_adds(&t, "a minute ago");
    else if (seconds < hour) kit_addi(&t, seconds / minute, 0), kit_adds(&t, " minutes ago");
    else if (seconds < 2 * hour) kit_adds(&t, "an hour ago");
    else if (seconds < day) kit_addi(&t, seconds / hour, 0), kit_adds(&t, " hours ago");
    else if (seconds < 2 * day) kit_adds(&t, "yesterday");
    else if (seconds < 7 * day) kit_addi(&t, seconds / day, 0), kit_adds(&t, " days ago");
    else {
        int64_t y;
        unsigned m, d;
        kit_civil((then > 0 ? then : 0) / day, &y, &m, &d);
        kit_addi(&t, y, 0), kit_adds(&t, "-"), kit_addi(&t, m, 2), kit_adds(&t, "-"), kit_addi(&t, d, 2);
    }
    return kit_end(&t);
}

FX_UI_API size_t fx_ui_number_text(char out[48], double value, bool whole, uint8_t places) {
    kit_text t = { out, 0, 48 };
    unsigned p = places ? (places < 9 ? places : 9) : 3;
    double scale = 1;
    for (unsigned k = 0; k < p; k++) scale *= 10;
    if (!__builtin_isfinite(value)) value = 0;
    if (whole || __builtin_fabs(value) * scale >= 9.0e18) {
        double v = __builtin_round(value);
        kit_addi(&t, (int64_t)(v < -9.0e18 ? -9.0e18 : v > 9.0e18 ? 9.0e18 : v), 0);
        return kit_end(&t);
    }
    int64_t r = (int64_t)__builtin_round(value * scale), unit = (int64_t)scale;
    if (r < 0) kit_adds(&t, "-"), r = -r;
    kit_addi(&t, r / unit, 0);
    int64_t fraction = r % unit;
    if (fraction) {
        unsigned digits = p;
        while (fraction % 10 == 0) fraction /= 10, digits--;
        kit_adds(&t, ".");
        kit_addi(&t, fraction, (int)digits);
    }
    return kit_end(&t);
}

/* ---- Buttons and switches ------------------------------------------------- */

static const fx_ui_button_options kit_no_button;

FX_UI_API bool fx_ui_button(fx_ui *ui, fx_ui_str id, fx_ui_str label, const fx_ui_button_options *o) {
    if (!o) o = &kit_no_button;
    const fx_ui_sizes *s = kit_sizes(ui);
    uint8_t look = o->look ? o->look : o->danger ? FX_UI_LOOK_DANGER : o->primary ? FX_UI_LOOK_PRIMARY : FX_UI_LOOK_BUTTON;
    bool over = fx_ui_is_pointer_over(ui, id);
    uint8_t state = fx_ui_state_of(!o->disabled, over, fx_ui_is_element_pressed(ui, id), false, false);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = o->width, .height = FX_UI_FIXED(s->field_height), .padding = FX_UI_PAD_XY(label.len ? s->wide : s->tight, 0),
                                         .gap = s->normal, .align_x = FX_UI_CENTER_X, .align_y = FX_UI_CENTER_Y,
                                         .focus = o->disabled ? NULL : &(fx_ui_focus){ 0 } },
                look, state);
    fx_ui_color ink = fx_ui_look_text(ui, look, state);
    if (o->icon) fx_ui_icon(ui, o->icon, s->small_size + 1, ink);
    if (label.len) kit_say(ui, label, s->small_size, ink);
    if (o->tip.len && over) fx_ui_tooltip(ui, o->tip);
    bool hit = !o->disabled && fx_ui_just_released(ui);
    fx_ui_close(ui);
    return hit;
}

FX_UI_API bool fx_ui_icon_button(fx_ui *ui, fx_ui_str id, uint16_t icon, bool on, const fx_ui_button_options *o) {
    if (!o) o = &kit_no_button;
    const fx_ui_sizes *s = kit_sizes(ui);
    uint8_t look = o->look ? o->look : FX_UI_LOOK_GHOST;
    bool over = fx_ui_is_pointer_over(ui, id);
    uint8_t state = fx_ui_state_of(!o->disabled, over, fx_ui_is_element_pressed(ui, id), on, false);
    fx_ui_declaration d = kit_square(s->field_height);
    d.id = id;
    kit_dressed(ui, d, look, state);
    fx_ui_icon(ui, icon, s->small_size + 1, on ? kit_ink(ui, FX_UI_INK_TEXT) : fx_ui_look_text(ui, look, state));
    if (o->tip.len && over) fx_ui_tooltip(ui, o->tip);
    bool hit = !o->disabled && fx_ui_just_released(ui);
    fx_ui_close(ui);
    return hit;
}

FX_UI_API bool fx_ui_strip_button(fx_ui *ui, fx_ui_str id, fx_ui_str label, bool on, uint16_t icon, fx_ui_str keys) {
    const fx_ui_sizes *s = kit_sizes(ui);
    uint8_t state = fx_ui_state_of(true, fx_ui_is_pointer_over(ui, id), false, on, false);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .height = FX_UI_FIXED(s->field_height), .padding = FX_UI_PAD_XY(s->loose, 0), .gap = s->tight,
                                         .align_y = FX_UI_CENTER_Y },
                FX_UI_LOOK_GHOST, state);
    fx_ui_color ink = fx_ui_look_text(ui, FX_UI_LOOK_GHOST, state);
    if (icon) fx_ui_icon(ui, icon, s->small_size + 1, ink);
    if (label.len) kit_say(ui, label, s->small_size, ink);
    if (keys.len) kit_say(ui, keys, s->smaller_size, kit_ink(ui, FX_UI_INK_DISABLED_TEXT));
    bool hit = fx_ui_just_pressed(ui);
    fx_ui_close(ui);
    return hit;
}

static bool kit_starts(fx_ui_str s, const char *prefix) {
    size_t n = strlen(prefix);
    if (s.len < n) return false;
    for (size_t i = 0; i < n; i++) {
        char c = s.ptr[i];
        if ((c >= 'A' && c <= 'Z' ? c + 32 : c) != prefix[i]) return false;
    }
    return true;
}

FX_UI_API bool fx_ui_link(fx_ui *ui, fx_ui_str id, fx_ui_str words, fx_ui_str url) {
    const fx_ui_sizes *s = kit_sizes(ui);
    if (!kit_starts(url, "https://") && !kit_starts(url, "http://")) {
        kit_say(ui, words, s->small_size, kit_ink(ui, FX_UI_INK_TEXT));
        return false;
    }
    bool lit = fx_ui_is_pointer_over(ui, id);
    fx_ui_color ink = lit ? kit_lit_text(ui) : kit_ink(ui, FX_UI_INK_ACCENT);
    kit_open(ui, (fx_ui_declaration){ .id = id, .direction = FX_UI_TOP_TO_BOTTOM, .focus = &(fx_ui_focus){ 0 }, .cursor = FX_UI_CURSOR_POINTING_HAND });
    kit_say(ui, words, s->small_size, ink);
    kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(1), .background_color = kit_alpha(ink, lit ? 0.9f : 0.45f) });
    if (lit) fx_ui_tooltip(ui, url);
    bool hit = fx_ui_just_released(ui);
    fx_ui_close(ui);
    return hit;
}

/* A tick box's side, and a radio's: a field's height less a little. */
static float kit_box_side(const fx_ui *ui) { return ui_max(12, kit_sizes(ui)->field_height - 6); }

static void kit_tick(fx_ui *ui, bool on, bool lit) {
    float side = kit_box_side(ui);
    kit_dressed(ui, kit_square(side), FX_UI_LOOK_WELL, fx_ui_state_of(true, lit, false, on, false));
    if (on) fx_ui_icon(ui, FX_UI_ICON_CHECK, __builtin_roundf(side * 0.8f), kit_lift(kit_ink(ui, FX_UI_INK_ACCENT), 0.25f));
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_tick_box(fx_ui *ui, bool on) { kit_tick(ui, on, false); }

FX_UI_API bool fx_ui_checkbox(fx_ui *ui, fx_ui_str id, bool *on, fx_ui_str word) {
    const fx_ui_sizes *s = kit_sizes(ui);
    bool lit = fx_ui_is_pointer_over(ui, id);
    kit_open(ui, (fx_ui_declaration){ .id = id, .height = FX_UI_FIXED(s->field_height), .gap = s->normal, .align_y = FX_UI_CENTER_Y,
                                      .focus = &(fx_ui_focus){ 0 } });
    kit_tick(ui, *on, lit);
    if (word.len) kit_say(ui, word, s->small_size, kit_ink(ui, *on ? FX_UI_INK_TEXT : FX_UI_INK_DIM_TEXT));
    bool hit = fx_ui_just_released(ui);
    fx_ui_close(ui);
    if (hit) *on = !*on;
    return hit;
}

FX_UI_API bool fx_ui_radio(fx_ui *ui, fx_ui_str id, uint32_t *chosen, uint32_t value, fx_ui_str word, bool disabled) {
    const fx_ui_sizes *s = kit_sizes(ui);
    bool on = *chosen == value, lit = !disabled && fx_ui_is_pointer_over(ui, id);
    float side = kit_box_side(ui);
    kit_open(ui, (fx_ui_declaration){ .id = id, .height = FX_UI_FIXED(s->field_height), .gap = s->normal, .align_y = FX_UI_CENTER_Y,
                                      .focus = disabled ? NULL : &(fx_ui_focus){ 0 } });
    kit_open(ui, kit_round(fx_ui_dress(ui, kit_square(side), FX_UI_LOOK_WELL, fx_ui_state_of(!disabled, lit, false, on, false)), side));
    if (on) fx_ui_dot(ui, __builtin_roundf(side * 0.4f), kit_lift(kit_ink(ui, FX_UI_INK_ACCENT), 0.25f), NULL);
    fx_ui_close(ui);
    if (word.len) kit_say(ui, word, s->small_size, kit_ink(ui, disabled ? FX_UI_INK_DISABLED_TEXT : FX_UI_INK_TEXT));
    bool hit = !disabled && fx_ui_just_released(ui) && !on;
    fx_ui_close(ui);
    if (hit) *chosen = value;
    return hit;
}

FX_UI_API bool fx_ui_toggle(fx_ui *ui, fx_ui_str id, bool *on, fx_ui_str word) {
    const fx_ui_sizes *s = kit_sizes(ui);
    bool lit = fx_ui_is_pointer_over(ui, id);
    float tall = ui_max(12, s->field_height - 8), wide = __builtin_roundf(tall * 1.75f), knob = tall - 6;
    float t = fx_ui_toward(ui, id, FX_UI_MOTION_SLIDE, *on ? 1.0f : 0.0f);
    kit_open(ui, (fx_ui_declaration){ .id = id, .height = FX_UI_FIXED(s->field_height), .gap = s->normal, .align_y = FX_UI_CENTER_Y,
                                      .focus = &(fx_ui_focus){ 0 } });
    /* Off a well, on the accent's plate: a pill either way, the colour going
     * across with the knob. */
    uint8_t state = fx_ui_state_of(true, lit, false, false, false);
    fx_ui_dressing off = fx_ui_kit_surface(ui, FX_UI_LOOK_WELL, state), onto = fx_ui_kit_surface(ui, FX_UI_LOOK_PRIMARY, state);
    fx_ui_color edge = kit_fade(off.edge, onto.edge, t);
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(wide), .height = FX_UI_FIXED(tall), .padding = FX_UI_PAD_ALL(3), .align_y = FX_UI_CENTER_Y,
                                      .background_color = kit_fade(off.fill, onto.fill, t), .corner_radius = FX_UI_RADIUS(tall / 2),
                                      .border = edge.a > 0 ? FX_UI_BORDER(edge, 1) : (fx_ui_border){ 0 } });
    kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(__builtin_roundf((wide - 6 - knob) * t)) });
    fx_ui_dot(ui, knob, fx_ui_lerp(kit_ink(ui, FX_UI_INK_DIM_TEXT), (fx_ui_color){ 1, 1, 1, 1 }, t), NULL);
    fx_ui_close(ui);
    if (word.len) kit_say(ui, word, s->small_size, kit_ink(ui, *on ? FX_UI_INK_TEXT : FX_UI_INK_DIM_TEXT));
    bool hit = fx_ui_just_released(ui);
    fx_ui_close(ui);
    if (hit) *on = !*on;
    return hit;
}

/* ---- Fields --------------------------------------------------------------- */

static const fx_ui_text_field_options kit_no_field;

FX_UI_API void fx_ui_text_field(fx_ui *ui, fx_ui_str id, const fx_ui_text_field_options *o) {
    if (!o) o = &kit_no_field;
    const fx_ui_sizes *s = kit_sizes(ui);
    uint16_t font = o->roomy ? s->font_size : s->small_size;
    fx_ui_declaration well = fx_ui_dress(ui,
                                         (fx_ui_declaration){ .id = id, .width = FX_UI_GROW_BETWEEN(o->least_width, 0),
                                                              .height = o->roomy || o->multiline ? (fx_ui_sizing){ 0 } : FX_UI_FIXED(s->field_height),
                                                              .padding = o->roomy ? FX_UI_PAD_XY(s->loose, s->normal) : FX_UI_PAD_XY(s->loose, kit_centred(ui, font)),
                                                              .focus = o->keeps_tab ? &(fx_ui_focus){ .keys = FX_UI_KEYS_ALL } : NULL,
                                                              .cursor = FX_UI_CURSOR_IBEAM },
                                         FX_UI_LOOK_WELL, fx_ui_state_of(true, fx_ui_is_pointer_over(ui, id), fx_ui_is_focused(ui, id), false, false));
    if (o->bad) well.border = FX_UI_BORDER(kit_ink(ui, FX_UI_INK_BAD), 1);
    fx_ui_color text = kit_ink(ui, FX_UI_INK_TEXT);
    fx_ui_text_input(ui, &well,
                     &(fx_ui_field){ .placeholder = o->placeholder, .max_length = o->max_length, .password = o->password, .multiline = o->multiline,
                                     .font_size = font, .text_color = text, .cursor_color = text,
                                     .placeholder_color = kit_ink(ui, FX_UI_INK_DISABLED_TEXT),
                                     .selection_color = kit_alpha(kit_ink(ui, FX_UI_INK_ACCENT), 0.4f) });
}

FX_UI_API void fx_ui_search_field(fx_ui *ui, fx_ui_str id, fx_ui_str placeholder, float least_width) {
    const fx_ui_sizes *s = kit_sizes(ui);
    fx_ui_str well = kit_part(ui, id, "well"), clear = kit_part(ui, id, "clear");
    bool focused = fx_ui_is_focused(ui, id);
    kit_dressed(ui, (fx_ui_declaration){ .id = well, .width = FX_UI_GROW_BETWEEN(least_width, 0), .height = FX_UI_FIXED(s->field_height),
                                         .padding = { s->normal, s->hair, 0, 0 }, .gap = s->tight, .align_y = FX_UI_CENTER_Y },
                FX_UI_LOOK_WELL, fx_ui_state_of(true, fx_ui_is_pointer_over(ui, well), focused, false, false));
    fx_ui_icon(ui, FX_UI_ICON_SEARCH, s->small_size, kit_ink(ui, focused ? FX_UI_INK_TEXT : FX_UI_INK_DIM_TEXT));
    fx_ui_color text = kit_ink(ui, FX_UI_INK_TEXT);
    fx_ui_text_input(ui, &(fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_GROW, .padding = FX_UI_PAD_XY(0, kit_centred(ui, s->small_size)),
                                               .cursor = FX_UI_CURSOR_IBEAM },
                     &(fx_ui_field){ .placeholder = placeholder.len ? placeholder : FX_UI_STR("Search"), .font_size = s->small_size, .text_color = text,
                                     .cursor_color = text, .placeholder_color = kit_ink(ui, FX_UI_INK_DISABLED_TEXT),
                                     .selection_color = kit_alpha(kit_ink(ui, FX_UI_INK_ACCENT), 0.4f) });
    fx_ui_str typed;
    if (fx_ui_text_value_of(ui, id, &typed) && typed.len) {
        bool lit = fx_ui_is_pointer_over(ui, clear);
        fx_ui_declaration d = kit_square(s->field_height - 4);
        d.id = clear;
        kit_dressed(ui, d, FX_UI_LOOK_GHOST, fx_ui_state_of(true, lit, false, false, false));
        fx_ui_icon(ui, FX_UI_ICON_CLOSE, s->small_size - 2, kit_ink(ui, lit ? FX_UI_INK_TEXT : FX_UI_INK_DIM_TEXT));
        if (fx_ui_just_pressed(ui)) fx_ui_set_text_value(ui, id, (fx_ui_str){ "", 0 });
        fx_ui_close(ui);
    }
    fx_ui_close(ui);
}

FX_UI_API bool fx_ui_rename_field(fx_ui *ui, fx_ui_str id, bool *first, fx_ui_str name, fx_ui_str *typed, bool *submitted) {
    fx_ui_text_field(ui, id, NULL);
    if (*first) {
        *first = false;
        fx_ui_set_text_value(ui, id, name);
        fx_ui_set_focus(ui, id);
        fx_ui_text_action(ui, (fx_ui_action){ .kind = FX_UI_EDIT_SELECT_ALL });
        return false;
    }
    bool done = fx_ui_text_submitted(ui, id);
    if (!done && fx_ui_is_focused(ui, id)) return false;
    if (!fx_ui_text_value_of(ui, id, typed)) *typed = (fx_ui_str){ "", 0 };
    if (submitted) *submitted = done;
    return true;
}

enum { KIT_IDLE = 0, KIT_PRESSED, KIT_DRAGGING, KIT_CLICKED, KIT_SLIDING, KIT_TYPING };

static double kit_snap(double v, double min, double step) { return step > 0 ? min + __builtin_round((v - min) / step) * step : v; }
static double kit_clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static float kit_share(double v, double min, double max) { return max <= min ? 0 : (float)kit_clampd((v - min) / (max - min), 0, 1); }
/* A slider's handle: even in an even field and odd in an odd one, so that
 * it sits on whole pixels in the middle. */
static float kit_handle(const fx_ui *ui) { return ((int)__builtin_roundf(kit_sizes(ui)->field_height) % 2) == 0 ? 8 : 7; }

/* A line `filled` of the way along in `ink`, the rest faint, its handle there. */
static void kit_slider_line(fx_ui *ui, fx_ui_str id, float filled, fx_ui_color ink, bool read_only, bool sliding, bool vertical) {
    bool over = !read_only && (fx_ui_is_pointer_over(ui, id) || sliding);
    float fade = read_only ? 0.4f : 1, along = ui_clamp(filled, 0, 1);
    /* A weight at nought is one: the smallest that is not. */
    float done = ui_max(along, 1e-4f), left = ui_max(1 - along, 1e-4f);
    kit_open(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_GROW, .align_x = FX_UI_CENTER_X, .align_y = FX_UI_CENTER_Y,
                                      .direction = vertical ? FX_UI_TOP_TO_BOTTOM : FX_UI_LEFT_TO_RIGHT });
    fx_ui_sizing thin = FX_UI_FIXED(2);
    kit_shape rest = { .fill = kit_alpha(ink, ink.a * 0.22f * fade), .round = 2 }, full = { .fill = kit_alpha(ink, ink.a * 0.8f * fade), .round = 2 };
    if (vertical) kit_empty(ui, kit_shaped(ui, (fx_ui_declaration){ .width = thin, .height = FX_UI_GROW_WEIGHTED(left) }, rest));
    else kit_empty(ui, kit_shaped(ui, (fx_ui_declaration){ .width = FX_UI_GROW_WEIGHTED(done), .height = thin }, full));
    fx_ui_dot(ui, kit_handle(ui), kit_alpha(kit_ink(ui, over ? FX_UI_INK_HANDLE_HOVER : FX_UI_INK_TEXT), fade), NULL);
    if (vertical) kit_empty(ui, kit_shaped(ui, (fx_ui_declaration){ .width = thin, .height = FX_UI_GROW_WEIGHTED(done) }, full));
    else kit_empty(ui, kit_shaped(ui, (fx_ui_declaration){ .width = FX_UI_GROW_WEIGHTED(left), .height = thin }, rest));
    fx_ui_close(ui);
}

/* Where along `track` the pointer is, nought to one. */
static double kit_along(fx_ui *ui, fx_ui_str track, bool vertical, bool *found) {
    fx_ui_box box;
    *found = fx_ui_box_of(ui, track, &box);
    if (!*found) return 0;
    float handle = kit_handle(ui) * ui->scale;
    if (vertical) return 1 - ui_clamp((ui->pointer.position.y - box.y - handle / 2) / ui_max(box.height - handle, 1), 0, 1);
    return ui_clamp((ui->pointer.position.x - box.x - handle / 2) / ui_max(box.width - handle, 1), 0, 1);
}

static const fx_ui_number_options kit_no_number;

/* What a number dragged `moved` units across from `start` becomes: faster
 * for a bigger number, a tenth as fast with Shift, whole with Ctrl. */
static double kit_dragged(const fx_ui *ui, double start, float moved, const fx_ui_number_options *o) {
    double per = o->speed > 0 ? o->speed
               : o->has_range ? (o->max - o->min) / 200
               : o->angle     ? KIT_PI / 180
               : o->whole     ? 0.25
                              : ui_max(1, sqrtf((float)__builtin_fabs(start))) * 0.03;
    if (ui->shift) per *= 0.1;
    double v = start + (double)moved * per;
    if (ui->control) v = o->angle ? __builtin_round(v * 180 / KIT_PI) * KIT_PI / 180 : __builtin_round(v);
    if (o->has_range) v = kit_clampd(kit_snap(v, o->min, o->step), o->min, o->max);
    return o->whole ? __builtin_round(v) : v;
}

static bool kit_set(double *value, double v) {
    if (*value == v) return false;
    *value = v;
    return true;
}

static bool kit_typing(fx_ui *ui, fx_ui_str id, kit_slot *slot, double *value, const fx_ui_number_options *o, double shown) {
    fx_ui_str typing = kit_part(ui, id, "typing");
    fx_ui_text_field(ui, typing, NULL);
    if (slot->first) {
        char text[48];
        fx_ui_set_text_value(ui, typing, (fx_ui_str){ text, fx_ui_number_text(text, shown, o->whole, o->places) });
        fx_ui_set_focus(ui, typing);
        fx_ui_text_action(ui, (fx_ui_action){ .kind = FX_UI_EDIT_SELECT_ALL });
        slot->first = false;
        return false;
    }
    if (ui->escape) {
        slot->mode = KIT_IDLE;
        fx_ui_clear_focus(ui);
        return false;
    }
    bool submitted = fx_ui_text_submitted(ui, typing);
    if (!submitted && fx_ui_is_focused(ui, typing)) return false;
    slot->mode = KIT_IDLE;
    if (submitted) fx_ui_clear_focus(ui);
    fx_ui_str typed;
    if (!fx_ui_text_value_of(ui, typing, &typed)) return false;
    typed = kit_trim(typed);
    double v;
    if (!kit_parse_number(typed, &v)) return false;
    if (o->angle) v = v * KIT_PI / 180;
    if (o->has_range) v = kit_clampd(v, o->min, o->max);
    if (o->whole) v = __builtin_round(v);
    return kit_set(value, v);
}

FX_UI_API bool fx_ui_number(fx_ui *ui, fx_ui_str id, double *value, const fx_ui_number_options *o) {
    if (!o) o = &kit_no_number;
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_slot *slot = kit_slot_of(ui, fx_ui_identify(id));
    double shown = o->angle ? *value * 180 / KIT_PI : *value;
    if (slot->mode == KIT_TYPING) return kit_typing(ui, id, slot, value, o, shown);
    fx_ui_str field = kit_part(ui, id, "field"), grab = kit_part(ui, id, "grab"), number = kit_part(ui, id, "number"), track = kit_part(ui, id, "track");
    bool active = slot->mode != KIT_IDLE, ro = o->read_only;
    bool lit = !ro && (fx_ui_is_pointer_within(ui, field) || active);
    kit_dressed(ui, (fx_ui_declaration){ .id = field, .width = FX_UI_GROW, .height = FX_UI_FIXED(s->field_height), .padding = { 2, 2, 0, 0 },
                                         .gap = s->hair, .align_y = FX_UI_CENTER_Y },
                FX_UI_LOOK_WELL, fx_ui_state_of(true, lit, active, false, false));
    fx_ui_color ink = kit_ink(ui, o->tint ? o->tint : o->letter.len ? FX_UI_INK_DIM_TEXT : o->whole ? FX_UI_INK_Z_AXIS : FX_UI_INK_Y_AXIS);
    bool over = !ro && (fx_ui_is_pointer_over(ui, grab) || slot->mode == KIT_DRAGGING);
    float side = s->field_height - 4;
    /* The letter's box, washed in its colour, which a drag along changes the
     * number by. */
    kit_shape_open(ui, (fx_ui_declaration){ .id = grab, .width = FX_UI_AT_LEAST(side), .height = FX_UI_FIXED(side), .padding = FX_UI_PAD_XY(3, 0),
                                            .align_x = FX_UI_CENTER_X, .align_y = FX_UI_CENTER_Y, .cursor = ro ? FX_UI_CURSOR_NONE : FX_UI_CURSOR_RESIZE_EW },
                   (kit_shape){ .fill = kit_alpha(fx_ui_lerp(kit_ink(ui, FX_UI_INK_FIELD), ink, over ? 0.32f : 0.18f), ro ? 0.5f : 1) });
    char letter[8];
    fx_ui_str shown_letter = o->letter.len ? o->letter : (fx_ui_str){ o->whole ? "i" : "f", 1 };
    if (shown_letter.len == 1 && shown_letter.ptr[0] >= 'a' && shown_letter.ptr[0] <= 'z' && o->letter.len)
        letter[0] = (char)(shown_letter.ptr[0] - 32), shown_letter = (fx_ui_str){ letter, 1 };
    kit_say_strong(ui, shown_letter, s->smaller_size, over ? kit_lift(ink, 0.25f) : kit_alpha(ink, ro ? 0.5f : 1));
    fx_ui_close(ui);
    if (o->has_range) kit_slider_line(ui, track, kit_share(*value, o->min, o->max), ink, ro, slot->mode == KIT_SLIDING, false);
    float most = 60 * (float)s->font_size / 13;
    kit_open(ui, (fx_ui_declaration){ .id = number, .width = o->has_range ? FX_UI_GROW_BETWEEN(0, most) : FX_UI_GROW,
                                      .align_x = o->has_range ? FX_UI_RIGHT : FX_UI_LEFT, .height = FX_UI_GROW, .padding = FX_UI_PAD_XY(s->normal, 0),
                                      .gap = s->hair, .align_y = FX_UI_CENTER_Y, .cursor = ro ? FX_UI_CURSOR_NONE : FX_UI_CURSOR_IBEAM });
    char text[48];
    kit_say(ui, (fx_ui_str){ text, fx_ui_number_text(text, shown, o->whole, o->places) }, s->small_size, kit_ink(ui, ro ? FX_UI_INK_DIM_TEXT : FX_UI_INK_TEXT));
    if (o->angle) kit_say(ui, FX_UI_STR("\xC2\xB0"), s->smaller_size, kit_ink(ui, FX_UI_INK_DIM_TEXT));
    if (o->unit.len) kit_say(ui, o->unit, s->smaller_size, kit_ink(ui, FX_UI_INK_DIM_TEXT));
    fx_ui_close(ui);
    fx_ui_close(ui);
    if (ro) return false;
    bool down = kit_down(ui);
    if (slot->mode == KIT_IDLE) {
        if (fx_ui_is_element_pressed(ui, grab)) slot->mode = KIT_PRESSED, slot->start = *value, slot->start_x = ui->pointer.position.x;
        else if (fx_ui_is_element_pressed(ui, number)) slot->mode = KIT_CLICKED;
        else if (o->has_range && fx_ui_is_element_pressed(ui, track)) slot->mode = KIT_SLIDING;
    }
    switch (slot->mode) {
    case KIT_PRESSED:
    case KIT_DRAGGING:
        if (!down) {
            slot->first = slot->mode == KIT_PRESSED;
            slot->mode = slot->first ? KIT_TYPING : KIT_IDLE;
            return false;
        }
        float moved = (ui->pointer.position.x - slot->start_x) / kit_scale(ui);
        if (slot->mode == KIT_PRESSED && ui_abs(moved) >= 3) slot->mode = KIT_DRAGGING;
        if (slot->mode != KIT_DRAGGING) return false;
        fx_ui_set_cursor(ui, FX_UI_CURSOR_RESIZE_EW);
        return kit_set(value, kit_dragged(ui, slot->start, moved, o));
    case KIT_CLICKED:
        if (!down) slot->mode = KIT_TYPING, slot->first = true;
        return false;
    case KIT_SLIDING: {
        if (!down) return slot->mode = KIT_IDLE, false;
        bool found;
        double along = kit_along(ui, track, false, &found);
        if (!found) return false;
        double v = kit_clampd(kit_snap(o->min + along * (o->max - o->min), o->min, o->step), o->min, o->max);
        return kit_set(value, o->whole ? __builtin_round(v) : v);
    }
    default: return false;
    }
}

FX_UI_API bool fx_ui_vector(fx_ui *ui, fx_ui_str id, float *values, uint32_t count, const fx_ui_number_options *o) {
    static const char *const letters[] = { "X", "Y", "Z", "W" };
    static const uint8_t axes[] = { FX_UI_INK_X_AXIS, FX_UI_INK_Y_AXIS, FX_UI_INK_Z_AXIS, FX_UI_INK_W_AXIS };
    fx_ui_number_options each = o ? *o : kit_no_number;
    bool changed = false;
    kit_open(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .gap = kit_sizes(ui)->hair, .align_y = FX_UI_CENTER_Y });
    for (uint32_t k = 0; k < count && k < 4; k++) {
        fx_ui_str name = kit_numbered(ui, id, "", k);
        each.letter = (fx_ui_str){ letters[k], 1 };
        each.tint = axes[k];
        double v = values[k];
        if (fx_ui_number(ui, name, &v, &each)) values[k] = (float)v, changed = true;
    }
    fx_ui_close(ui);
    return changed;
}

static const fx_ui_slider_options kit_no_slider;

FX_UI_API bool fx_ui_slider(fx_ui *ui, fx_ui_str id, double *value, double min, double max, const fx_ui_slider_options *o) {
    if (!o) o = &kit_no_slider;
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_slot *slot = kit_slot_of(ui, fx_ui_identify(id));
    fx_ui_str track = kit_part(ui, id, "track");
    float length = o->length > 0 ? o->length : 0;
    kit_open(ui, (fx_ui_declaration){ .id = id, .width = o->vertical ? FX_UI_FIXED(s->field_height) : length ? FX_UI_FIXED(length) : FX_UI_GROW,
                                      .height = o->vertical ? (length ? FX_UI_FIXED(length) : FX_UI_GROW) : FX_UI_FIXED(s->field_height),
                                      .gap = s->normal, .align_y = FX_UI_CENTER_Y, .direction = o->vertical ? FX_UI_TOP_TO_BOTTOM : FX_UI_LEFT_TO_RIGHT,
                                      .cursor = FX_UI_CURSOR_POINTING_HAND, .focus = &(fx_ui_focus){ 0 } });
    kit_slider_line(ui, track, kit_share(*value, min, max), kit_ink(ui, FX_UI_INK_ACCENT), false, slot->mode == KIT_SLIDING, o->vertical);
    if (o->show_value && !o->vertical) {
        char text[48];
        kit_open(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(48 * (float)s->font_size / 13), .align_x = FX_UI_RIGHT });
        kit_say(ui, (fx_ui_str){ text, fx_ui_number_text(text, *value, o->whole, o->places) }, s->small_size, kit_ink(ui, FX_UI_INK_TEXT));
        fx_ui_close(ui);
    }
    fx_ui_close(ui);
    if (slot->mode == KIT_IDLE && fx_ui_is_element_pressed(ui, track)) slot->mode = KIT_SLIDING;
    if (slot->mode != KIT_SLIDING) return false;
    if (!kit_down(ui)) return slot->mode = KIT_IDLE, false;
    bool found;
    double along = kit_along(ui, track, o->vertical, &found);
    if (!found) return false;
    double v = kit_clampd(kit_snap(min + along * (max - min), min, o->step), min < max ? min : max, min < max ? max : min);
    return kit_set(value, o->whole ? __builtin_round(v) : v);
}

/* Whether a list open from `id` closes this frame: Escape, or a press on
 * neither it nor what opened it. */
static bool kit_dismissed(fx_ui *ui, fx_ui_str opener, fx_ui_str list) {
    if (ui->escape) return true;
    return ui->pointer.state == FX_UI_PRESSED_THIS_FRAME && !fx_ui_is_pointer_within(ui, opener) && !fx_ui_is_pointer_within(ui, list);
}

FX_UI_API bool fx_ui_color_field(fx_ui *ui, fx_ui_str id, fx_ui_color *color, bool alpha) {
    const fx_ui_sizes *s = kit_sizes(ui);
    uint32_t key = fx_ui_identify(id);
    kit_slot *slot = kit_slot_of(ui, key);
    fx_ui_str list = kit_part(ui, id, "list");
    bool open = slot->open, changed = false;
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_FIXED(s->field_height), .padding = FX_UI_PAD_ALL(3),
                                         .gap = s->normal, .align_y = FX_UI_CENTER_Y, .focus = &(fx_ui_focus){ 0 } },
                FX_UI_LOOK_WELL, fx_ui_state_of(true, fx_ui_is_pointer_over(ui, id), open, false, false));
    kit_shape_open(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(s->field_height * 1.6f), .height = FX_UI_GROW },
                   (kit_shape){ .fill = *color, .has_edge = true, .edge = kit_ink(ui, FX_UI_INK_BORDER) });
    fx_ui_close(ui);
    char hex[10];
    kit_say(ui, (fx_ui_str){ hex, fx_ui_hex_of(hex, *color) }, s->small_size, kit_ink(ui, FX_UI_INK_TEXT));
    if (fx_ui_just_released(ui) && !fx_ui_is_pointer_within(ui, list)) {
        open = !open;
        if (open) slot->picker = fx_ui_picker_state_of(*color);
    } else if (open && kit_dismissed(ui, id, list)) open = false;
    if (open) {
        fx_ui_popup(ui, list, &(fx_ui_popup_options){ .width = { 0 }, .from_left = true });
        fx_ui_picker_options picker = fx_ui_picker_options_default();
        picker.id = kit_part(ui, id, "picker");
        picker.alpha = alpha;
        picker.style = (fx_ui_picker_style){ s->small_size, kit_ink(ui, FX_UI_INK_TEXT), kit_ink(ui, FX_UI_INK_DIM_TEXT), kit_ink(ui, FX_UI_INK_FIELD),
                                             kit_ink(ui, FX_UI_INK_BORDER), kit_ink(ui, FX_UI_INK_ACCENT), kit_ink(ui, FX_UI_INK_CHIP), s->radius };
        slot = kit_slot_find(ui, key);
        if (slot && fx_ui_picker(ui, &slot->picker, &picker)) *color = fx_ui_picker_color(&slot->picker), changed = true;
        fx_ui_close(ui);
    }
    fx_ui_close(ui);
    if ((slot = kit_slot_find(ui, key))) slot->open = open;
    return changed;
}

/* ---- Lists that open ------------------------------------------------------ */

FX_UI_API bool fx_ui_dropdown(fx_ui *ui, fx_ui_str id, fx_ui_str shown, bool dim, bool open, fx_ui_sizing width) {
    const fx_ui_sizes *s = kit_sizes(ui);
    bool lit = fx_ui_is_pointer_over(ui, id) || open;
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = width.kind == FX_UI_FIT && width.min == 0 && width.max == 0 ? FX_UI_GROW : width,
                                         .height = FX_UI_FIXED(s->field_height), .padding = { s->loose, s->normal, 0, 0 }, .gap = s->tight,
                                         .align_y = FX_UI_CENTER_Y, .focus = &(fx_ui_focus){ 0 } },
                FX_UI_LOOK_WELL, fx_ui_state_of(true, lit, false, false, false));
    fx_ui_color c = lit ? kit_lit_text(ui) : kit_ink(ui, dim ? FX_UI_INK_DIM_TEXT : FX_UI_INK_TEXT);
    kit_say(ui, shown, s->small_size, c);
    kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_GROW });
    fx_ui_icon(ui, open ? FX_UI_ICON_CHEVRON_UP : FX_UI_ICON_CHEVRON_DOWN, s->small_size, lit ? c : kit_ink(ui, FX_UI_INK_DIM_TEXT));
    return fx_ui_just_pressed(ui);
}

static char kit_lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* Whether `text` holds `word`, letters of either case alike. */
static bool kit_holds(fx_ui_str text, const char *word, size_t n) {
    for (size_t at = 0; at + n <= text.len; at++) {
        size_t k = 0;
        while (k < n && kit_lower(text.ptr[at + k]) == kit_lower(word[k])) k++;
        if (k == n) return true;
    }
    return false;
}

/* Whether `text` holds every word of `filter`. */
static bool kit_matches(fx_ui_str text, fx_ui_str filter) {
    for (size_t at = 0; at < filter.len;) {
        while (at < filter.len && filter.ptr[at] == ' ') at++;
        size_t end = at;
        while (end < filter.len && filter.ptr[end] != ' ') end++;
        if (end > at && !kit_holds(text, filter.ptr + at, end - at)) return false;
        at = end;
    }
    return true;
}

static const fx_ui_combo_options kit_no_combo;

FX_UI_API bool fx_ui_combo(fx_ui *ui, fx_ui_str id, uint32_t *chosen, const fx_ui_str *items, uint32_t count, const fx_ui_combo_options *o) {
    if (!o) o = &kit_no_combo;
    uint32_t key = fx_ui_identify(id);
    bool open = kit_slot_of(ui, key)->open, changed = false;
    fx_ui_str list = kit_part(ui, id, "list"), search = kit_part(ui, id, "search");
    bool has = *chosen < count;
    bool pressed = fx_ui_dropdown(ui, id, has ? items[*chosen] : o->placeholder, !has, open, o->width);
    if (pressed && !fx_ui_is_pointer_within(ui, list)) {
        open = !open;
        if (open && o->search) fx_ui_set_text_value(ui, search, (fx_ui_str){ "", 0 }), fx_ui_set_focus(ui, search);
    } else if (open && kit_dismissed(ui, id, list)) open = false;
    if (open) {
        fx_ui_popup(ui, list, &(fx_ui_popup_options){ .max_height = o->max_height > 0 ? o->max_height : 320 });
        fx_ui_str filter = { 0 };
        if (o->search) {
            fx_ui_search_field(ui, search, FX_UI_STR("Filter"), 0);
            if (!fx_ui_text_value_of(ui, search, &filter)) filter = (fx_ui_str){ 0 };
        }
        for (uint32_t i = 0; i < count; i++) {
            if (filter.len && !kit_matches(items[i], filter)) continue;
            if (fx_ui_entry(ui, kit_numbered(ui, id, "item", i), items[i],
                            &(fx_ui_entry_options){ .checkable = true, .checked = i == *chosen })) {
                changed = *chosen != i;
                *chosen = i;
                open = false;
            }
        }
        fx_ui_close(ui);
    }
    fx_ui_close(ui);
    kit_slot_of(ui, key)->open = open;
    return changed;
}

FX_UI_API void fx_ui_popup(fx_ui *ui, fx_ui_str id, const fx_ui_popup_options *o) {
    static const fx_ui_popup_options none;
    if (!o) o = &none;
    const fx_ui_sizes *s = kit_sizes(ui);
    fx_ui_anchor anchor = o->above      ? (fx_ui_anchor){ FX_UI_RIGHT, FX_UI_BOTTOM, FX_UI_RIGHT, FX_UI_TOP }
                        : o->from_left  ? (fx_ui_anchor){ FX_UI_LEFT, FX_UI_TOP, FX_UI_LEFT, FX_UI_BOTTOM }
                                        : (fx_ui_anchor){ FX_UI_RIGHT, FX_UI_TOP, FX_UI_RIGHT, FX_UI_BOTTOM };
    fx_ui_floating f = { .attach = o->to.ptr ? FX_UI_ATTACH_ID : FX_UI_ATTACH_PARENT, .to = o->to, .anchor = anchor,
                         .offset = { 0, o->above ? -3.0f : 2.0f }, .z_index = o->z_index ? o->z_index : FX_UI_LAYER_POPUP, .keep_on_screen = true };
    bool sized = o->width.kind || o->width.min > 0 || o->width.max > 0;
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = sized ? o->width : FX_UI_AT_LEAST(160), .height = o->max_height > 0 ? FX_UI_FIT_BETWEEN(0, o->max_height) : (fx_ui_sizing){ 0 },
                                         .direction = FX_UI_TOP_TO_BOTTOM, .padding = FX_UI_PAD_ALL(s->tight), .gap = s->hair, .clip = kit_popup_clip,
                                         .floating = &f, .capture = true },
                FX_UI_LOOK_POPUP, FX_UI_STATE_NORMAL);
}

FX_UI_API fx_math_vec2 fx_ui_menu_place(const fx_ui *ui, float x, float y, float width, float height) {
    float scale = kit_scale(ui), gap = 2 * scale, left = x + gap, top = y + gap;
    if (left + width > ui->surface.width) left = ui_max(0, ui->surface.width - width);
    if (top + height > ui->surface.height) top = y - gap - height >= 0 ? y - gap - height : ui_max(0, ui->surface.height - height);
    return (fx_math_vec2){ left / scale, top / scale };
}

FX_UI_API void fx_ui_context_menu(fx_ui *ui, fx_ui_str id, float x, float y, float width) {
    fx_ui_box laid = { 0 };
    fx_ui_box_of(ui, id, &laid);
    fx_math_vec2 at = fx_ui_menu_place(ui, x, y, width * ui->scale, laid.height);
    fx_ui_floating f = { .attach = FX_UI_ATTACH_ROOT, .offset = at, .z_index = FX_UI_LAYER_CONTEXT_MENU, .keep_on_screen = true };
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_FIXED(width), .direction = FX_UI_TOP_TO_BOTTOM, .padding = FX_UI_PAD_ALL(kit_sizes(ui)->tight),
                                         .clip = kit_popup_clip, .floating = &f, .capture = true },
                FX_UI_LOOK_POPUP, FX_UI_STATE_NORMAL);
}

static const fx_ui_entry_options kit_no_entry;

/* An entry's line opened: the look of an item, under the pointer or not. */
static void kit_line(fx_ui *ui, fx_ui_str id, bool lit) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_AT_LEAST(s->tree_row), .padding = FX_UI_PAD_XY(s->wide, s->hair),
                                         .gap = s->wide, .align_y = FX_UI_CENTER_Y },
                FX_UI_LOOK_ITEM, fx_ui_state_of(true, lit, false, false, false));
}

FX_UI_API bool fx_ui_entry(fx_ui *ui, fx_ui_str id, fx_ui_str label, const fx_ui_entry_options *o) {
    if (!o) o = &kit_no_entry;
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_line(ui, id, !o->disabled && fx_ui_is_pointer_over(ui, id));
    fx_ui_color c = kit_ink(ui, o->disabled ? FX_UI_INK_DISABLED_TEXT : o->danger ? FX_UI_INK_BAD : FX_UI_INK_TEXT);
    float icon_side = s->small_size + 1;
    if (o->checkable) {
        kit_open(ui, kit_square(icon_side));
        float side = __builtin_roundf((float)s->small_size * 0.8f);
        fx_ui_color accent = kit_ink(ui, FX_UI_INK_ACCENT);
        kit_shape_open(ui, kit_square(side),
                       (kit_shape){ .fill = o->checked ? accent : (fx_ui_color){ 0 }, .has_edge = true,
                                    .edge = o->checked ? accent : kit_ink(ui, FX_UI_INK_DIM_TEXT) });
        if (o->checked) fx_ui_icon(ui, FX_UI_ICON_CHECK, side, kit_ink(ui, FX_UI_INK_TEXT));
        fx_ui_close(ui);
        fx_ui_close(ui);
    } else if (o->icon) fx_ui_icon(ui, o->icon, icon_side, kit_ink(ui, o->disabled ? FX_UI_INK_DISABLED_TEXT : FX_UI_INK_DIM_TEXT));
    else if (o->icon_room) kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(icon_side) });
    kit_say(ui, label, s->small_size, c);
    if (o->keys.len) {
        kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_GROW });
        kit_say(ui, o->keys, s->small_size, kit_ink(ui, FX_UI_INK_DISABLED_TEXT));
    }
    bool hit = !o->disabled && fx_ui_just_released(ui);
    fx_ui_close(ui);
    return hit;
}

#define KIT_SUBMENU_GRACE 0.5

/* Whether the submenu whose line is `id` is open this frame. */
static bool kit_submenu_open(fx_ui *ui, fx_ui_str id) {
    ui_kit *k = ui->kit;
    __typeof__(k->submenus[0]) *slot = &k->submenus[k->submenu_depth < 4 ? k->submenu_depth : 3];
    uint32_t key = fx_ui_identify(id);
    double now = ui->now;
    bool within = fx_ui_is_pointer_within(ui, id), clicked = fx_ui_is_pointer_over(ui, id) && ui->pointer.state == FX_UI_PRESSED_THIS_FRAME;
    fx_ui_box box;
    bool other_open = false;
    if (slot->line) {
        bool drawn = slot->line == key ? fx_ui_box_of(ui, id, &box) : true;
        if (slot->line == key) {
            if (!drawn) *slot = (__typeof__(*slot)){ 0 };
            else {
                if (within) slot->left_at = now;
                if (clicked) slot->held = true;
                return within || slot->held || now - slot->left_at <= KIT_SUBMENU_GRACE;
            }
        } else other_open = slot->held || now - slot->left_at <= KIT_SUBMENU_GRACE;
    }
    if (!within) {
        if (slot->resting == key) slot->resting = 0;
        return false;
    }
    if (clicked || !other_open) {
        *slot = (__typeof__(*slot)){ key, 0, now, 0, clicked };
        return true;
    }
    if (slot->resting != key) slot->resting = key, slot->resting_since = now;
    if (now - slot->resting_since < KIT_SUBMENU_GRACE) return false;
    *slot = (__typeof__(*slot)){ key, 0, now, 0, false };
    return true;
}

FX_UI_API bool fx_ui_submenu(fx_ui *ui, fx_ui_str id, fx_ui_str list_id, fx_ui_str label, int16_t z_index) {
    const fx_ui_sizes *s = kit_sizes(ui);
    bool open = kit_submenu_open(ui, id);
    kit_line(ui, id, open || fx_ui_is_pointer_over(ui, id));
    kit_say(ui, label, s->small_size, kit_ink(ui, FX_UI_INK_TEXT));
    kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_GROW });
    fx_ui_icon(ui, FX_UI_ICON_CHEVRON_RIGHT, s->small_size, kit_ink(ui, FX_UI_INK_DIM_TEXT));
    if (!open) {
        fx_ui_close(ui);
        return false;
    }
    fx_ui_box box;
    bool leftward = fx_ui_box_of(ui, id, &box) && box.x + box.width + (210 + 8) * ui->scale > ui->surface.width;
    fx_ui_floating f = { .anchor = leftward ? (fx_ui_anchor){ FX_UI_RIGHT, FX_UI_TOP, FX_UI_LEFT, FX_UI_TOP } : (fx_ui_anchor){ FX_UI_LEFT, FX_UI_TOP, FX_UI_RIGHT, FX_UI_TOP },
                         .offset = { leftward ? -6.0f : 6.0f, -5 }, .z_index = z_index ? z_index : FX_UI_LAYER_MENU + 1, .keep_on_screen = true };
    kit_dressed(ui, (fx_ui_declaration){ .id = list_id, .width = FX_UI_FIXED(210), .direction = FX_UI_TOP_TO_BOTTOM, .padding = FX_UI_PAD_ALL(s->tight),
                                         .gap = s->hair, .floating = &f, .capture = true },
                FX_UI_LOOK_POPUP, FX_UI_STATE_NORMAL);
    ui->kit->submenu_depth++;
    return true;
}

FX_UI_API void fx_ui_submenu_end(fx_ui *ui) {
    fx_ui_close(ui);
    fx_ui_close(ui);
    if (ui->kit->submenu_depth) ui->kit->submenu_depth--;
}

/* ---- Dialogs, cards and bars ---------------------------------------------- */

static const fx_ui_dialog_options kit_no_dialog;

FX_UI_API bool fx_ui_dialog(fx_ui *ui, fx_ui_str id, fx_ui_str title, const fx_ui_dialog_options *o) {
    if (!o) o = &kit_no_dialog;
    const fx_ui_sizes *s = kit_sizes(ui);
    fx_ui_floating veil = { .attach = FX_UI_ATTACH_ROOT, .z_index = (int16_t)(FX_UI_LAYER_DIALOG + o->depth) };
    kit_shape_open(ui, (fx_ui_declaration){ .id = kit_part(ui, id, "veil"), .width = FX_UI_GROW, .height = FX_UI_GROW, .padding = FX_UI_PAD_ALL(16),
                                            .align_x = FX_UI_CENTER_X, .align_y = FX_UI_CENTER_Y, .floating = &veil, .capture = true },
                   (kit_shape){ .fill = kit_ink(ui, FX_UI_INK_BACKDROP), .moves = FX_UI_MOVES_SHOWS });
    kit_dressed(ui, (fx_ui_declaration){ .id = kit_part(ui, id, "box"), .width = FX_UI_GROW_BETWEEN(0, o->width > 0 ? o->width : 360),
                                         .direction = FX_UI_TOP_TO_BOTTOM },
                FX_UI_LOOK_DIALOG, FX_UI_STATE_NORMAL);
    uint16_t inset = (uint16_t)(s->section + s->tight);
    bool closed = ui->escape;
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .gap = s->wide, .align_y = FX_UI_CENTER_Y,
                                      .padding = { inset, (uint16_t)(inset - s->normal), inset, s->wide } });
    float side = (float)s->title_size + (o->about.len ? 20 : 12);
    if (o->picture) kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(side), .height = FX_UI_FIXED(side), .image = &(fx_ui_image){ .texture = o->picture - 1 } });
    else if (o->icon) fx_ui_icon_tile(ui, o->icon, side, o->tone);
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM, .gap = s->hair });
    kit_open(ui, (fx_ui_declaration){ .gap = s->normal, .align_y = FX_UI_CENTER_Y });
    fx_ui_text(ui, title, &(fx_ui_text_style){ .color = kit_ink(ui, FX_UI_INK_TEXT), .font_size = s->title_size, .font = s->strong_font });
    if (o->badge.len) fx_ui_chip(ui, o->badge, kit_alpha(kit_ink(ui, FX_UI_INK_WARNING), 0.14f), kit_ink(ui, FX_UI_INK_WARNING));
    fx_ui_close(ui);
    if (o->about.len) fx_ui_text(ui, o->about, &(fx_ui_text_style){ .color = kit_ink(ui, FX_UI_INK_DIM_TEXT), .font_size = s->small_size });
    fx_ui_close(ui);
    if (o->closable && fx_ui_icon_button(ui, kit_part(ui, id, "close"), FX_UI_ICON_CLOSE, false, NULL)) closed = true;
    fx_ui_close(ui);
    kit_open(ui, (fx_ui_declaration){ .id = kit_part(ui, id, "body"), .width = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM,
                                      .padding = { inset, inset, 0, inset }, .gap = s->wide, .clip = kit_popup_clip });
    return closed;
}

FX_UI_API void fx_ui_dialog_foot(fx_ui *ui, fx_ui_str id) {
    const fx_ui_sizes *s = kit_sizes(ui);
    fx_ui_close(ui);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .padding = FX_UI_PAD_XY(s->section + s->tight, s->wide), .gap = s->normal,
                                         .align_y = FX_UI_CENTER_Y },
                FX_UI_LOOK_DIALOG_FOOT, FX_UI_STATE_NORMAL);
}

FX_UI_API void fx_ui_dialog_end(fx_ui *ui) {
    fx_ui_close(ui);
    fx_ui_close(ui);
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_card(fx_ui *ui, fx_ui_str id, fx_ui_str title) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM }, FX_UI_LOOK_SHEET, FX_UI_STATE_NORMAL);
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(s->header_height + 2), .padding = FX_UI_PAD_XY(s->wide, 0), .gap = s->normal,
                                      .align_y = FX_UI_CENTER_Y, .clip = { .horizontal = true } });
    kit_say_strong(ui, title, s->small_size, kit_ink(ui, FX_UI_INK_TEXT));
    fx_ui_close(ui);
    kit_rule(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(1) });
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM, .gap = s->normal, .padding = FX_UI_PAD_ALL(s->loose + s->hair) });
}

FX_UI_API void fx_ui_card_end(fx_ui *ui, fx_ui_str note) {
    const fx_ui_sizes *s = kit_sizes(ui);
    fx_ui_close(ui);
    if (note.len) {
        kit_rule(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(1) });
        kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .padding = FX_UI_PAD_XY(s->wide, s->loose + s->hair), .gap = s->normal });
        fx_ui_icon(ui, FX_UI_ICON_INFO, s->small_size + 1, kit_ink(ui, FX_UI_INK_DIM_TEXT));
        fx_ui_text(ui, note, &(fx_ui_text_style){ .color = kit_ink(ui, FX_UI_INK_DIM_TEXT), .font_size = s->small_size });
        fx_ui_close(ui);
    }
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_section_head(fx_ui *ui, fx_ui_str id, fx_ui_str words) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_open(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .padding = { s->wide, s->wide, s->wide, s->tight }, .gap = s->normal,
                                      .align_y = FX_UI_CENTER_Y });
    kit_heading_words(ui, words, kit_ink(ui, FX_UI_INK_DIM_TEXT));
    kit_rule(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(1) });
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_nav_heading(fx_ui *ui, fx_ui_str words) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .padding = { s->loose, 0, s->loose, s->hair } });
    kit_heading_words(ui, words, kit_ink(ui, FX_UI_INK_ACCENT));
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_list_head(fx_ui *ui, fx_ui_str words, fx_ui_str count) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(s->header_height), .padding = FX_UI_PAD_XY(s->loose, 0), .gap = s->normal,
                                      .align_y = FX_UI_CENTER_Y });
    kit_heading_words(ui, words, kit_ink(ui, FX_UI_INK_DIM_TEXT));
    kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_GROW });
    if (count.len) fx_ui_badge(ui, count, false);
    fx_ui_close(ui);
}

FX_UI_API bool fx_ui_nav_row(fx_ui *ui, fx_ui_str id, fx_ui_str label, uint16_t icon, bool on, fx_ui_str badge, bool accent_badge) {
    const fx_ui_sizes *s = kit_sizes(ui);
    uint8_t state = fx_ui_state_of(true, fx_ui_is_pointer_over(ui, id), false, on, false);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_FIXED(s->tree_row + 2), .padding = FX_UI_PAD_XY(s->loose, 0),
                                         .gap = s->loose, .align_y = FX_UI_CENTER_Y },
                FX_UI_LOOK_ROW, state);
    fx_ui_color c = kit_ink(ui, on ? FX_UI_INK_TEXT : FX_UI_INK_DIM_TEXT);
    if (icon) fx_ui_icon(ui, icon, s->font_size + 2, c);
    kit_say(ui, label, s->font_size, c);
    if (badge.len) {
        kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_GROW });
        fx_ui_badge(ui, badge, accent_badge);
    }
    bool hit = fx_ui_just_released(ui);
    fx_ui_close(ui);
    return hit;
}

FX_UI_API void fx_ui_icon_tile(fx_ui *ui, uint16_t icon, float side, uint8_t tone) {
    fx_ui_declaration box = kit_square(side);
    fx_ui_color tint;
    if (tone == FX_UI_TONE_PLAIN) {
        kit_dressed(ui, box, FX_UI_LOOK_ICON_TILE, FX_UI_STATE_NORMAL);
        tint = fx_ui_look_text(ui, FX_UI_LOOK_ICON_TILE, FX_UI_STATE_NORMAL);
    } else {
        fx_ui_color ink = kit_tone_ink(ui, tone);
        kit_shape_open(ui, box, (kit_shape){ .fill = kit_alpha(ink, 0.14f), .has_edge = true, .edge = kit_alpha(ink, 0.4f), .corners = FX_UI_CORNERS_LARGE });
        tint = fx_ui_lerp(ink, kit_ink(ui, FX_UI_INK_TEXT), 0.2f);
    }
    fx_ui_icon(ui, icon, __builtin_roundf(side * 0.55f), tint);
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_icon_plate(fx_ui *ui, uint16_t icon, float side, fx_ui_color tint) {
    kit_dressed(ui, kit_square(side), FX_UI_LOOK_PLATE, FX_UI_STATE_NORMAL);
    fx_ui_icon(ui, icon, __builtin_roundf(side * 0.55f), tint);
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_washed_plate(fx_ui *ui, float side, fx_ui_color tint) {
    kit_shape_open(ui, kit_square(side), (kit_shape){ .fill = kit_alpha(tint, 0.14f) });
}

static const fx_ui_toolbar_options kit_no_toolbar;

FX_UI_API void fx_ui_toolbar(fx_ui *ui, const fx_ui_toolbar_options *o) {
    if (!o) o = &kit_no_toolbar;
    const fx_ui_sizes *s = kit_sizes(ui);
    uint16_t gap = o->gap ? o->gap : s->tight;
    fx_ui_color fill = o->background ? fx_ui_kit_surface(ui, o->background, FX_UI_STATE_NORMAL).fill : (fx_ui_color){ 0 };
    kit_shape_open(ui, (fx_ui_declaration){ .id = o->id, .width = FX_UI_GROW, .height = FX_UI_AT_LEAST(o->least_height),
                                            .padding = o->has_padding ? o->padding : FX_UI_PAD_XY(s->normal, s->hair), .gap = gap, .wrap = true,
                                            .wrap_gap = gap, .align_y = FX_UI_CENTER_Y },
                   (kit_shape){ .fill = fill, .has_edge = o->line_above, .edge = kit_ink(ui, FX_UI_INK_BORDER), .sides = FX_UI_SIDES_HEAD,
                                .corners = FX_UI_CORNERS_SHARP });
}

FX_UI_API void fx_ui_panel_bar(fx_ui *ui, fx_ui_str id) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_FIXED(s->header_height), .padding = FX_UI_PAD_XY(s->normal, 0),
                                         .gap = s->tight, .align_y = FX_UI_CENTER_Y, .clip = { .horizontal = true, .scroll_x = true } },
                FX_UI_LOOK_TOOLBAR, FX_UI_STATE_NORMAL);
}

FX_UI_API void fx_ui_footer(fx_ui *ui, fx_ui_str id) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_FIXED(s->row_height), .padding = FX_UI_PAD_XY(s->wide, 0),
                                         .gap = s->wide, .align_y = FX_UI_CENTER_Y },
                FX_UI_LOOK_PANEL, FX_UI_STATE_NORMAL);
}

FX_UI_API void fx_ui_segmented(fx_ui *ui, fx_ui_str id) {
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .padding = FX_UI_PAD_ALL(2), .gap = 2, .align_y = FX_UI_CENTER_Y }, FX_UI_LOOK_SEGMENT, FX_UI_STATE_NORMAL);
}

FX_UI_API void fx_ui_tool_strip(fx_ui *ui, fx_ui_str id, float room, const fx_ui_floating *floating) {
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_FIT_BETWEEN(0, ui_max(room, 0)), .padding = FX_UI_PAD_ALL(3), .gap = 2, .wrap = true,
                                         .wrap_gap = 2, .align_y = FX_UI_CENTER_Y, .floating = floating, .capture = true },
                FX_UI_LOOK_POPUP, FX_UI_STATE_NORMAL);
}

FX_UI_API void fx_ui_tool_column(fx_ui *ui, fx_ui_str id, const fx_ui_floating *floating) {
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .direction = FX_UI_TOP_TO_BOTTOM, .padding = FX_UI_PAD_ALL(3), .gap = 2, .align_x = FX_UI_CENTER_X,
                                         .floating = floating, .capture = true },
                FX_UI_LOOK_POPUP, FX_UI_STATE_NORMAL);
}

FX_UI_API bool fx_ui_status_item(fx_ui *ui, fx_ui_str id, fx_ui_str words, uint16_t icon, const fx_ui_color *color, fx_ui_str tip) {
    const fx_ui_sizes *s = kit_sizes(ui);
    fx_ui_color c = color ? *color : kit_ink(ui, FX_UI_INK_DIM_TEXT);
    bool lit = id.len && fx_ui_is_pointer_over(ui, id);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .height = FX_UI_GROW, .padding = FX_UI_PAD_XY(s->normal, 0), .gap = s->tight, .align_y = FX_UI_CENTER_Y },
                FX_UI_LOOK_GHOST, fx_ui_state_of(true, lit, false, false, false));
    if (icon) fx_ui_icon(ui, icon, s->small_size, c);
    kit_say(ui, words, s->small_size, lit ? kit_ink(ui, FX_UI_INK_TEXT) : c);
    if (lit && tip.len) fx_ui_tooltip(ui, tip);
    bool hit = id.len && fx_ui_just_pressed(ui);
    fx_ui_close(ui);
    return hit;
}

static const fx_ui_scroll_area_options kit_no_scroll;

FX_UI_API void fx_ui_scroll_area(fx_ui *ui, fx_ui_str id, const fx_ui_scroll_area_options *o) {
    if (!o) o = &kit_no_scroll;
    bool sized_x = o->width.kind || o->width.max > 0 || o->width.min > 0, sized_y = o->height.kind || o->height.max > 0 || o->height.min > 0;
    fx_ui_declaration box = { .id = id, .width = sized_x ? o->width : FX_UI_GROW, .height = sized_y ? o->height : FX_UI_GROW,
                              .direction = FX_UI_TOP_TO_BOTTOM, .padding = o->padding, .gap = o->gap,
                              .clip = { .vertical = true, .horizontal = o->across, .scroll_x = o->across, .scroll_y = true, .no_drag_scroll = !o->drag,
                                        .scrollbar = &(const fx_ui_scrollbar){ .thumb_color = kit_ink(ui, FX_UI_INK_SCROLLBAR) } } };
    if (o->look == FX_UI_LOOK_MAX) kit_open(ui, box);
    else kit_dressed(ui, box, o->look ? o->look : FX_UI_LOOK_SUNK, FX_UI_STATE_NORMAL);
}

FX_UI_API uint8_t fx_ui_stripe(size_t index) { return index % 2 ? FX_UI_LOOK_STRIPE : FX_UI_LOOK_ROW; }

FX_UI_API bool fx_ui_fold_body(fx_ui *ui, fx_ui_str id, bool open) {
    float t = fx_ui_toward(ui, id, FX_UI_MOTION_FOLD, open ? 1.0f : 0.0f);
    if (t <= 0) return false;
    fx_ui_str inner = kit_part(ui, id, "inner");
    fx_ui_box box;
    float whole = fx_ui_box_of(ui, inner, &box) ? box.height / kit_scale(ui) : 0;
    kit_open(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = t < 1 ? FX_UI_FIXED(__builtin_roundf(whole * t)) : (fx_ui_sizing){ 0 },
                                      .direction = FX_UI_TOP_TO_BOTTOM, .clip = { .vertical = t < 1 } });
    kit_open(ui, (fx_ui_declaration){ .id = inner, .width = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM });
    return true;
}

FX_UI_API void fx_ui_fold_body_end(fx_ui *ui) {
    fx_ui_close(ui);
    fx_ui_close(ui);
}

FX_UI_API bool fx_ui_collapsing(fx_ui *ui, fx_ui_str id, fx_ui_str title, bool *open) {
    const fx_ui_sizes *s = kit_sizes(ui);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_FIXED(s->header_height), .padding = FX_UI_PAD_XY(s->normal, 0),
                                         .gap = s->tight, .align_y = FX_UI_CENTER_Y, .focus = &(fx_ui_focus){ 0 } },
                FX_UI_LOOK_CARD_HEADER, fx_ui_state_of(true, fx_ui_is_pointer_over(ui, id), false, false, false));
    fx_ui_fold(ui, kit_part(ui, id, "turn"), *open, s->small_size, kit_ink(ui, FX_UI_INK_DIM_TEXT));
    kit_say_strong(ui, title, s->small_size, kit_ink(ui, FX_UI_INK_TEXT));
    if (fx_ui_just_released(ui)) *open = !*open;
    fx_ui_close(ui);
    return fx_ui_fold_body(ui, kit_part(ui, id, "body"), *open);
}

FX_UI_API void fx_ui_drop_preview(fx_ui *ui, fx_ui_str id, fx_ui_box box, uint8_t how) {
    float scale = kit_scale(ui);
    fx_ui_box at = fx_ui_follow(ui, id, FX_UI_MOTION_SLIDE, box);
    fx_ui_floating f = { .attach = FX_UI_ATTACH_ROOT, .offset = { at.x / scale, at.y / scale }, .z_index = FX_UI_LAYER_DROP };
    kit_shape shape = how == FX_UI_DROP_BETWEEN
                        ? (kit_shape){ .fill = kit_ink(ui, FX_UI_INK_ACCENT), .moves = FX_UI_MOVES_SHOWS }
                        : (kit_shape){ .fill = kit_ink(ui, FX_UI_INK_DROP), .has_edge = true, .edge = kit_ink(ui, FX_UI_INK_ACCENT), .edge_width = 2,
                                       .corners = FX_UI_CORNERS_NORMAL, .moves = FX_UI_MOVES_SHOWS };
    kit_empty(ui, kit_shaped(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_FIXED(at.width / scale), .height = FX_UI_FIXED(at.height / scale),
                                                      .floating = &f, .passthrough = true },
                             shape));
}

FX_UI_API size_t fx_ui_breadcrumbs(fx_ui *ui, fx_ui_str prefix, fx_ui_str path, fx_ui_str scheme) {
    const fx_ui_sizes *s = kit_sizes(ui);
    size_t chosen = SIZE_MAX, end = scheme.len;
    for (uint32_t part = 0;; part++) {
        fx_ui_str label = scheme;
        if (part > 0) {
            size_t from = end < path.len && path.ptr[end] == '/' ? end + 1 : end;
            if (from >= path.len) break;
            size_t stop = from;
            while (stop < path.len && path.ptr[stop] != '/') stop++;
            label = (fx_ui_str){ path.ptr + from, stop - from };
            end = stop;
            fx_ui_icon(ui, FX_UI_ICON_CHEVRON_RIGHT, s->smaller_size, kit_ink(ui, FX_UI_INK_DISABLED_TEXT));
        }
        size_t here = part ? end : scheme.len;
        bool last = here >= path.len;
        fx_ui_str id = kit_numbered(ui, prefix, "", part);
        uint8_t state = fx_ui_state_of(true, !last && fx_ui_is_pointer_over(ui, id), false, false, false);
        kit_dressed(ui, (fx_ui_declaration){ .id = id, .padding = FX_UI_PAD_XY(s->tight, s->hair) }, FX_UI_LOOK_GHOST, state);
        kit_say(ui, label, s->small_size, last ? kit_ink(ui, FX_UI_INK_TEXT) : fx_ui_look_text(ui, FX_UI_LOOK_GHOST, state));
        if (!last && fx_ui_just_pressed(ui)) chosen = here;
        fx_ui_close(ui);
        if (last) break;
    }
    return chosen;
}

/* ---- Tabs ----------------------------------------------------------------- */

FX_UI_API void fx_ui_tab_bar(fx_ui *ui, fx_ui_str id) {
    const fx_ui_sizes *s = kit_sizes(ui);
    ui_kit *k = ui->kit;
    size_t n = id.len < sizeof k->tab_bar - 1 ? id.len : sizeof k->tab_bar - 1;
    memcpy(k->tab_bar, id.ptr, n);
    k->tab_bar[n] = 0;
    k->tab_chosen[0] = 0;
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_FIXED(s->header_height), .padding = FX_UI_PAD_XY(s->normal, 0),
                                         .gap = s->hair, .align_y = FX_UI_BOTTOM, .clip = { .horizontal = true, .scroll_x = true } },
                FX_UI_LOOK_HEADER, FX_UI_STATE_NORMAL);
}

FX_UI_API uint8_t fx_ui_tab(fx_ui *ui, fx_ui_str id, fx_ui_str label, bool selected, bool closable) {
    const fx_ui_sizes *s = kit_sizes(ui);
    bool over = fx_ui_is_pointer_over(ui, id), within = fx_ui_is_pointer_within(ui, id);
    uint8_t state = fx_ui_state_of(true, over, false, selected, false), happened = FX_UI_TAB_NONE;
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .height = FX_UI_FIXED(s->field_height + 2), .padding = { s->loose, closable ? s->tight : s->loose, 0, 0 },
                                         .gap = s->tight, .align_y = FX_UI_CENTER_Y },
                FX_UI_LOOK_TAB, state);
    kit_say(ui, label, s->small_size, fx_ui_look_text(ui, FX_UI_LOOK_TAB, state));
    if (closable) {
        fx_ui_str x = kit_part(ui, id, "close");
        if (selected || within) {
            if (fx_ui_icon_button(ui, x, FX_UI_ICON_CLOSE, false, &(fx_ui_button_options){ 0 })) happened = FX_UI_TAB_CLOSED;
        } else kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(s->field_height), .height = FX_UI_FIXED(1) });
    }
    if (!happened && fx_ui_just_pressed(ui) && !fx_ui_is_pointer_over(ui, kit_part(ui, id, "close"))) happened = FX_UI_TAB_CLICKED;
    fx_ui_close(ui);
    if (selected) {
        ui_kit *k = ui->kit;
        size_t n = id.len < sizeof k->tab_chosen - 1 ? id.len : sizeof k->tab_chosen - 1;
        memcpy(k->tab_chosen, id.ptr, n);
        k->tab_chosen[n] = 0;
    }
    return happened;
}

FX_UI_API void fx_ui_tab_bar_end(fx_ui *ui) {
    ui_kit *k = ui->kit;
    fx_ui_str bar = { k->tab_bar, strlen(k->tab_bar) }, chosen = { k->tab_chosen, strlen(k->tab_chosen) };
    fx_ui_box tab, whole;
    if (chosen.len && fx_ui_box_of(ui, chosen, &tab) && fx_ui_box_of(ui, bar, &whole)) {
        float scale = kit_scale(ui);
        fx_ui_box at = fx_ui_follow(ui, kit_part(ui, bar, "line"), FX_UI_MOTION_SLIDE, ui_box(tab.x - whole.x, 0, tab.width, 0));
        fx_ui_floating f = { .anchor = { FX_UI_LEFT, FX_UI_BOTTOM, FX_UI_LEFT, FX_UI_BOTTOM }, .offset = { at.x / scale, 0 } };
        kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(at.width / scale), .height = FX_UI_FIXED(2), .background_color = kit_ink(ui, FX_UI_INK_ACCENT),
                                           .floating = &f, .passthrough = true });
    }
    fx_ui_close(ui);
}

FX_UI_API bool fx_ui_tabs(fx_ui *ui, fx_ui_str id, uint32_t *selected, const fx_ui_str *labels, uint32_t count) {
    bool changed = false;
    fx_ui_tab_bar(ui, id);
    for (uint32_t i = 0; i < count; i++)
        if (fx_ui_tab(ui, kit_numbered(ui, id, "tab", i), labels[i], i == *selected, false) == FX_UI_TAB_CLICKED && *selected != i) *selected = i, changed = true;
    fx_ui_tab_bar_end(ui);
    return changed;
}

/* ---- Trees ---------------------------------------------------------------- */

static const fx_ui_tree_options kit_no_tree;
#define KIT_INDENT 16.0f

FX_UI_API uint8_t fx_ui_tree_node(fx_ui *ui, fx_ui_str id, fx_ui_str label, bool *open, const fx_ui_tree_options *o) {
    if (!o) o = &kit_no_tree;
    const fx_ui_sizes *s = kit_sizes(ui);
    ui_kit *k = ui->kit;
    uint8_t happened = 0;
    uint8_t state = fx_ui_state_of(true, fx_ui_is_pointer_over(ui, id), false, o->selected, false);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_FIXED(s->tree_row),
                                         .padding = { (uint16_t)(s->loose + KIT_INDENT * (float)o->depth), s->normal, 0, 0 }, .gap = s->tight,
                                         .align_y = FX_UI_CENTER_Y },
                FX_UI_LOOK_ROW, state);
    if (o->guides) fx_ui_indent_guides(ui, o->depth, s->loose, KIT_INDENT, 7);
    fx_ui_str fold = kit_part(ui, id, "fold");
    if (o->has_children && open) {
        fx_ui_declaration d = kit_square(KIT_INDENT);
        d.id = fold;
        kit_open(ui, d);
        fx_ui_fold(ui, kit_part(ui, id, "turn"), *open, s->small_size, kit_ink(ui, FX_UI_INK_DIM_TEXT));
        if (fx_ui_just_released(ui)) *open = !*open, happened |= FX_UI_NODE_TOGGLED;
        fx_ui_close(ui);
    } else kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(KIT_INDENT) });
    if (o->icon) fx_ui_icon(ui, o->icon, s->small_size + 1, o->icon_color.a > 0 ? o->icon_color : kit_ink(ui, FX_UI_INK_DIM_TEXT));
    kit_say(ui, label, s->small_size, fx_ui_look_text(ui, FX_UI_LOOK_ROW, state));
    if (!happened && fx_ui_just_released(ui)) {
        uint32_t key = fx_ui_identify(id);
        happened |= FX_UI_NODE_CLICKED;
        if (k->last_click == key && ui->now - k->last_click_at <= 0.4) {
            happened |= FX_UI_NODE_DOUBLE;
            if (o->has_children && open) *open = !*open, happened |= FX_UI_NODE_TOGGLED;
            k->last_click = 0;
        } else k->last_click = key, k->last_click_at = ui->now;
    }
    fx_ui_close(ui);
    return happened;
}

/* ---- Tables --------------------------------------------------------------- */

FX_UI_API bool fx_ui_table(fx_ui *ui, fx_ui_str id, const fx_ui_column *columns, uint32_t count, fx_ui_sort *sort) {
    const fx_ui_sizes *s = kit_sizes(ui);
    ui_kit *k = ui->kit;
    uint32_t key = fx_ui_identify(id);
    count = count < 16 ? count : 16;
    kit_slot *slot = kit_slot_of(ui, key);
    if (!slot->open) {
        for (uint32_t c = 0; c < count; c++) slot->widths[c] = columns[c].width > 0 ? columns[c].width : 120;
        slot->open = true;
    }
    size_t n = id.len < sizeof k->table_id - 1 ? id.len : sizeof k->table_id - 1;
    memcpy(k->table_id, id.ptr, n);
    k->table_id[n] = 0;
    k->table = key, k->table_columns = count, k->table_cell = 0, k->columns = columns;
    bool changed = false;
    kit_open(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM });
    kit_shape_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(s->header_height), .align_y = FX_UI_CENTER_Y },
                   (kit_shape){ .fill = kit_ink(ui, FX_UI_INK_COMPONENT_BAR), .has_edge = true, .edge = kit_ink(ui, FX_UI_INK_BORDER),
                                .sides = FX_UI_SIDES_FOOT, .corners = FX_UI_CORNERS_SHARP });
    for (uint32_t c = 0; c < count; c++) {
        fx_ui_str head = kit_numbered(ui, id, "head", c), edge = kit_numbered(ui, id, "edge", c);
        bool sortable = sort && columns[c].sortable, lit = sortable && fx_ui_is_pointer_over(ui, head);
        slot = kit_slot_of(ui, key);
        kit_dressed(ui, (fx_ui_declaration){ .id = head, .width = columns[c].grow ? FX_UI_GROW : FX_UI_FIXED(slot->widths[c]), .height = FX_UI_GROW,
                                             .padding = FX_UI_PAD_XY(s->normal, 0), .gap = s->tight, .align_y = FX_UI_CENTER_Y,
                                             .clip = { .horizontal = true } },
                    FX_UI_LOOK_GHOST, fx_ui_state_of(true, lit, false, false, false));
        kit_heading_words(ui, columns[c].title, kit_ink(ui, lit ? FX_UI_INK_TEXT : FX_UI_INK_DIM_TEXT));
        if (sort && sort->sorted && sort->column == c) fx_ui_icon(ui, sort->descending ? FX_UI_ICON_CHEVRON_DOWN : FX_UI_ICON_CHEVRON_UP, s->smaller_size, kit_ink(ui, FX_UI_INK_ACCENT));
        if (sortable && fx_ui_just_released(ui)) {
            *sort = (fx_ui_sort){ c, sort->sorted && sort->column == c && !sort->descending, true };
            changed = true;
        }
        fx_ui_close(ui);
        if (columns[c].grow) continue;
        bool held = slot->mode == c + 1;
        kit_empty(ui, (fx_ui_declaration){ .id = edge, .width = FX_UI_FIXED(4), .height = FX_UI_GROW, .cursor = FX_UI_CURSOR_RESIZE_EW,
                                           .background_color = held || fx_ui_is_pointer_over(ui, edge) ? kit_ink(ui, FX_UI_INK_ACCENT) : (fx_ui_color){ 0 } });
        if (!slot->mode && fx_ui_is_element_pressed(ui, edge) && ui->pointer.state == FX_UI_PRESSED_THIS_FRAME)
            slot->mode = (uint8_t)(c + 1), slot->start_x = ui->pointer.position.x, slot->start = slot->widths[c];
        if (slot->mode == c + 1) {
            if (!kit_down(ui)) slot->mode = 0;
            else slot->widths[c] = ui_max(24, (float)slot->start + (ui->pointer.position.x - slot->start_x) / kit_scale(ui));
            fx_ui_set_cursor(ui, FX_UI_CURSOR_RESIZE_EW);
        }
    }
    fx_ui_close(ui);
    return changed;
}

FX_UI_API bool fx_ui_table_row(fx_ui *ui, uint32_t index, bool selected) {
    ui_kit *k = ui->kit;
    fx_ui_str id = kit_numbered(ui, (fx_ui_str){ k->table_id, strlen(k->table_id) }, "row", index);
    uint8_t look = fx_ui_stripe(index), state = fx_ui_state_of(true, fx_ui_is_pointer_over(ui, id), false, selected, false);
    kit_dressed(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_FIXED(kit_sizes(ui)->tree_row), .align_y = FX_UI_CENTER_Y },
                look, state);
    k->table_cell = 0;
    return fx_ui_just_released(ui);
}

FX_UI_API void fx_ui_table_cell(fx_ui *ui) {
    ui_kit *k = ui->kit;
    uint32_t c = k->table_cell++;
    kit_slot *slot = k->table == UI_NONE ? NULL : kit_slot_find(ui, k->table);
    bool grow = !slot || c >= k->table_columns || k->columns[c].grow;
    /* Under the head's cell, and the edge after it. */
    float width = slot && c < 16 ? slot->widths[c] + (grow ? 0 : 4) : 0;
    kit_open(ui, (fx_ui_declaration){ .width = grow ? FX_UI_GROW : FX_UI_FIXED(width), .height = FX_UI_GROW, .padding = FX_UI_PAD_XY(kit_sizes(ui)->normal, 0),
                                      .gap = kit_sizes(ui)->tight, .align_y = FX_UI_CENTER_Y, .clip = { .horizontal = true } });
}

FX_UI_API void fx_ui_table_cell_end(fx_ui *ui) { fx_ui_close(ui); }
FX_UI_API void fx_ui_table_row_end(fx_ui *ui) { fx_ui_close(ui); }
FX_UI_API void fx_ui_table_end(fx_ui *ui) {
    ui->kit->table = UI_NONE;
    fx_ui_close(ui);
}

FX_UI_API void fx_ui_table_text(fx_ui *ui, fx_ui_str words) {
    fx_ui_table_cell(ui);
    kit_say(ui, words, kit_sizes(ui)->small_size, kit_ink(ui, FX_UI_INK_TEXT));
    fx_ui_close(ui);
}

/* ---- Long lists ----------------------------------------------------------- */

FX_UI_API void fx_ui_virtual_list(fx_ui *ui, fx_ui_str id, uint32_t count, float row_height, uint32_t *first, uint32_t *end) {
    ui_kit *k = ui->kit;
    float scale = kit_scale(ui), row = ui_max(row_height, 1);
    fx_ui_scroll scroll;
    uint32_t from = 0, shown = count < 64 ? count : 64;
    if (fx_ui_scroll_of(ui, id, &scroll)) {
        float top = ui_max(0, -scroll.position.y) / scale, high = scroll.viewport.height / scale;
        if (scroll.position.y > 0) top = scroll.position.y / scale;
        from = (uint32_t)ui_min((float)count, floorf(top / row));
        shown = (uint32_t)ceilf(high / row) + 2;
    }
    *first = from;
    *end = from + shown < count ? from + shown : count;
    fx_ui_scroll_area(ui, id, &(fx_ui_scroll_area_options){ .look = FX_UI_LOOK_MAX });
    if (from) kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED((float)from * row) });
    if (k->tails < 4) k->tail[k->tails] = (float)(count - *end) * row;
    k->tails++;
}

FX_UI_API void fx_ui_virtual_list_end(fx_ui *ui) {
    ui_kit *k = ui->kit;
    if (k->tails && --k->tails < 4 && k->tail[k->tails] > 0) kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_FIXED(k->tail[k->tails]) });
    fx_ui_close(ui);
}

/* ---- Splitters and properties --------------------------------------------- */

FX_UI_API bool fx_ui_splitter(fx_ui *ui, fx_ui_str id, float *size, float min, float max, bool vertical) {
    kit_slot *slot = kit_slot_of(ui, fx_ui_identify(id));
    bool lit = slot->mode || fx_ui_is_pointer_over(ui, id);
    float t = fx_ui_toward(ui, id, FX_UI_MOTION_HOVER, lit ? 1.0f : 0.0f);
    fx_ui_color line = kit_fade(kit_ink(ui, FX_UI_INK_BORDER), kit_ink(ui, FX_UI_INK_ACCENT), t);
    kit_open(ui, (fx_ui_declaration){ .id = id, .width = vertical ? FX_UI_GROW : FX_UI_FIXED(5), .height = vertical ? FX_UI_FIXED(5) : FX_UI_GROW,
                                      .align_x = FX_UI_CENTER_X, .align_y = FX_UI_CENTER_Y, .direction = vertical ? FX_UI_TOP_TO_BOTTOM : FX_UI_LEFT_TO_RIGHT,
                                      .cursor = vertical ? FX_UI_CURSOR_RESIZE_NS : FX_UI_CURSOR_RESIZE_EW, .capture = true });
    float thick = 1 + t;
    kit_empty(ui, (fx_ui_declaration){ .width = vertical ? FX_UI_GROW : FX_UI_FIXED(thick), .height = vertical ? FX_UI_FIXED(thick) : FX_UI_GROW,
                                       .background_color = line });
    fx_ui_close(ui);
    slot = kit_slot_of(ui, fx_ui_identify(id));
    float along = vertical ? ui->pointer.position.y : ui->pointer.position.x;
    if (!slot->mode && fx_ui_is_element_pressed(ui, id) && ui->pointer.state == FX_UI_PRESSED_THIS_FRAME) slot->mode = 1, slot->start = *size, slot->start_x = along;
    if (!slot->mode) return false;
    if (!kit_down(ui)) return slot->mode = 0, false;
    fx_ui_set_cursor(ui, vertical ? FX_UI_CURSOR_RESIZE_NS : FX_UI_CURSOR_RESIZE_EW);
    float next = ui_clamp((float)slot->start + (along - slot->start_x) / kit_scale(ui), min, max > min ? max : UI_FLOAT_MAX);
    if (next == *size) return false;
    *size = next;
    return true;
}

FX_UI_API void fx_ui_property(fx_ui *ui, fx_ui_str label, bool changed, fx_ui_str tip) {
    const fx_ui_sizes *s = kit_sizes(ui);
    fx_ui_str name = kit_part(ui, label, "label");
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_AT_LEAST(s->row_height), .padding = { 0, s->normal, 0, 0 }, .gap = s->normal,
                                      .align_y = FX_UI_CENTER_Y });
    kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(2), .height = FX_UI_FIXED(s->field_height - 8),
                                       .background_color = changed ? kit_ink(ui, FX_UI_INK_ACCENT) : (fx_ui_color){ 0 } });
    kit_open(ui, (fx_ui_declaration){ .id = name, .width = FX_UI_PERCENT(0.4f), .align_y = FX_UI_CENTER_Y, .clip = { .horizontal = true } });
    kit_say(ui, label, s->small_size, kit_ink(ui, changed ? FX_UI_INK_TEXT : FX_UI_INK_DIM_TEXT));
    if (tip.len && fx_ui_is_pointer_over(ui, name)) fx_ui_tooltip(ui, tip);
    fx_ui_close(ui);
    kit_open(ui, (fx_ui_declaration){ .width = FX_UI_GROW, .gap = s->hair, .align_y = FX_UI_CENTER_Y });
}

FX_UI_API void fx_ui_property_end(fx_ui *ui) {
    fx_ui_close(ui);
    fx_ui_close(ui);
}

/* ---- Toasts --------------------------------------------------------------- */

FX_UI_API void fx_ui_toast(fx_ui *ui, fx_ui_str words, uint8_t tone, float seconds) {
    ui_kit *k = ui->kit;
    if (k->toast_count == 6) memmove(k->toasts, k->toasts + 1, 5 * sizeof *k->toasts), k->toast_count--;
    kit_toast *t = &k->toasts[k->toast_count++];
    t->len = (uint32_t)(words.len < sizeof t->words ? words.len : sizeof t->words);
    if (t->len) memcpy(t->words, words.ptr, t->len);
    t->tone = tone;
    t->whole = t->left = seconds > 0 ? seconds : 4;
    t->serial = ++k->toast_serial;
}

FX_UI_API void fx_ui_toasts(fx_ui *ui) {
    ui_kit *k = ui->kit;
    const fx_ui_sizes *s = kit_sizes(ui);
    uint32_t kept = 0;
    for (uint32_t i = 0; i < k->toast_count; i++) {
        k->toasts[i].left -= k->frame_delta;
        if (k->toasts[i].left > 0) k->toasts[kept++] = k->toasts[i];
    }
    k->toast_count = kept;
    if (!kept) return;
    k->moving = true;
    fx_ui_floating corner = { .attach = FX_UI_ATTACH_ROOT, .anchor = { FX_UI_RIGHT, FX_UI_BOTTOM, FX_UI_RIGHT, FX_UI_BOTTOM }, .offset = { -16, -16 },
                              .z_index = FX_UI_LAYER_TOAST };
    kit_open(ui, (fx_ui_declaration){ .id = FX_UI_STR("fx-toasts"), .direction = FX_UI_TOP_TO_BOTTOM, .gap = s->normal, .align_x = FX_UI_RIGHT,
                                      .floating = &corner, .passthrough = true });
    for (uint32_t i = 0; i < k->toast_count; i++) {
        kit_toast *t = &k->toasts[i];
        fx_ui_str id = kit_numbered(ui, FX_UI_STR("fx-toast"), "", t->serial);
        fx_ui_color ink = kit_tone_ink(ui, t->tone);
        float in = fx_ui_reveal(ui, id, FX_UI_MOTION_REVEAL), out = ui_clamp(t->left / 0.3f, 0, 1);
        fx_ui_ink fade = FX_UI_FADE(in * out);
        kit_open(ui, (fx_ui_declaration){ .id = id, .width = FX_UI_FIT_BETWEEN(0, 360), .padding = FX_UI_PAD_XY(s->wide, s->loose), .gap = s->normal,
                                          .align_y = FX_UI_CENTER_Y, .background_color = kit_ink(ui, FX_UI_INK_MENU),
                                          .border = FX_UI_BORDER(kit_ink(ui, FX_UI_INK_BORDER), 1), .corner_radius = FX_UI_RADIUS(s->radius + 2),
                                          .shadow = kit_shadow(FX_UI_ELEVATION_RAISED), .ink = &fade, .capture = true,
                                          .cursor = FX_UI_CURSOR_POINTING_HAND });
        kit_empty(ui, (fx_ui_declaration){ .width = FX_UI_FIXED(3), .height = FX_UI_FIXED(s->field_height - 4), .background_color = ink,
                                           .corner_radius = FX_UI_RADIUS(1.5f) });
        fx_ui_icon(ui, kit_tone_mark(t->tone), s->font_size + 2, ink);
        fx_ui_text(ui, (fx_ui_str){ t->words, t->len }, &(fx_ui_text_style){ .color = kit_ink(ui, FX_UI_INK_TEXT), .font_size = s->small_size });
        if (fx_ui_just_released(ui)) t->left = ui_min(t->left, 0.3f);
        fx_ui_close(ui);
    }
    fx_ui_close(ui);
}
