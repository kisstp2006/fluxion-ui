/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A colour picker made of the library's own elements: a saturation and value
 * square with a hue bar, or a hue wheel with a value bar, an alpha bar, the
 * colour before and after, hex and channel fields, and swatches. */

#include "fluxion_ui_internal.h"

#define UI_BAR_WIDTH 16.0f
#define UI_TAU 6.28318530717958647692f

enum { UI_PART_NONE, UI_PART_SQUARE, UI_PART_HUE, UI_PART_WHEEL, UI_PART_VALUE, UI_PART_ALPHA };

FX_UI_API fx_ui_picker_style fx_ui_picker_style_default(void) {
    return (fx_ui_picker_style){ 13, fx_ui_hex(0xDADADA), fx_ui_hex(0x9A9A9A), fx_ui_hex(0x1C1C1C), fx_ui_hex(0x505050),
                                 fx_ui_hex(0x4C9AFF), fx_ui_hex(0x6A6A6A), 3 };
}

FX_UI_API fx_ui_picker_options fx_ui_picker_options_default(void) {
    return (fx_ui_picker_options){ .id = FX_UI_STR("color-picker"), .size = 180, .alpha = true, .style = fx_ui_picker_style_default() };
}

FX_UI_API void fx_ui_picker_set(fx_ui_picker_state *state, fx_ui_color c) {
    float hsv[3];
    fx_ui_to_hsv(c, hsv);
    if (hsv[1] > 0 && hsv[2] > 0) state->hue = hsv[0];
    if (hsv[2] > 0) state->saturation = hsv[1];
    state->value = hsv[2];
    state->alpha = ui_clamp(c.a, 0, 1);
}

FX_UI_API fx_ui_picker_state fx_ui_picker_state_of(fx_ui_color c) {
    fx_ui_picker_state made = { 0, 0, 1, 1, FX_UI_PICK_SQUARE, UI_PART_NONE, c };
    fx_ui_picker_set(&made, c);
    return made;
}

FX_UI_API fx_ui_color fx_ui_picker_color(const fx_ui_picker_state *state) {
    return fx_ui_hsv(state->hue, state->saturation, state->value, state->alpha);
}

static uint8_t ui_byte(float v) { return (uint8_t)__builtin_roundf(ui_clamp(v, 0, 1) * 255); }

FX_UI_API size_t fx_ui_hex_of(char out[10], fx_ui_color c) {
    static const char digits[] = "0123456789ABCDEF";
    uint8_t bytes[4] = { ui_byte(c.r), ui_byte(c.g), ui_byte(c.b), ui_byte(c.a) };
    size_t count = bytes[3] == 255 ? 3 : 4, len = 0;
    out[len++] = '#';
    for (size_t k = 0; k < count; k++) out[len++] = digits[bytes[k] >> 4], out[len++] = digits[bytes[k] & 15];
    out[len] = 0;
    return len;
}

FX_UI_API bool fx_ui_parse_hex(fx_ui_str text, fx_ui_color *out) {
    const char *s = text.ptr;
    size_t len = s ? text.len : 0;
    while (len && *s == ' ') s++, len--;
    while (len && s[len - 1] == ' ') len--;
    while (len && *s == '#') s++, len--;
    while (len && *s == ' ') s++, len--;
    uint32_t n;
    if (!ui_parse_hex_digits(s, len, &n)) return false;
    switch (len) {
    case 3: *out = fx_ui_bytes((uint8_t)(((n >> 8) & 0xF) * 17), (uint8_t)(((n >> 4) & 0xF) * 17), (uint8_t)((n & 0xF) * 17), 255); return true;
    case 6: *out = fx_ui_bytes((uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n, 255); return true;
    case 8: *out = fx_ui_bytes((uint8_t)(n >> 24), (uint8_t)(n >> 16), (uint8_t)(n >> 8), (uint8_t)n); return true;
    default: return false;
    }
}

FX_UI_API void fx_ui_wheel_pixels(uint32_t side, uint8_t *into) {
    float half = (float)side / 2;
    for (uint32_t y = 0; y < side; y++)
        for (uint32_t x = 0; x < side; x++) {
            float dx = (float)x + 0.5f - half, dy = (float)y + 0.5f - half, distance = sqrtf(dx * dx + dy * dy);
            float turn = ui_atan2(dy, dx) / UI_TAU;
            turn = fmodf(turn, 1);
            if (turn < 0) turn += 1;
            fx_ui_color c = fx_ui_hsv(turn, ui_clamp(distance / half, 0, 1), 1, 1);
            uint8_t *at = into + ((size_t)y * side + x) * 4;
            at[0] = ui_byte(c.r), at[1] = ui_byte(c.g), at[2] = ui_byte(c.b), at[3] = ui_byte(ui_clamp(half - distance + 0.5f, 0, 1));
        }
}

/* ---- Names ---------------------------------------------------------------- */

/* "<id>-<part>", each in a buffer of its own, eight kept at once. */
typedef struct ui_names { fx_ui_str base; char buffer[8][96]; uint32_t next; } ui_names;

static fx_ui_str ui_name_of(ui_names *names, const char *part) {
    char *into = names->buffer[names->next++ % 8];
    size_t len = 0, base = names->base.len < 64 ? names->base.len : 64;
    memcpy(into, names->base.ptr, base);
    len = base;
    into[len++] = '-';
    while (*part && len < 95) into[len++] = *part++;
    return (fx_ui_str){ into, len };
}

/* ---- Following the pointer ------------------------------------------------ */

static const char *const ui_part_names[] = { "", "square", "hue", "wheel", "value", "alpha" };

static bool ui_inside(fx_ui_box b, fx_math_vec2 at) { return at.x >= b.x && at.x < b.x + b.width && at.y >= b.y && at.y < b.y + b.height; }

static bool ui_on_wheel(fx_ui_box b, fx_math_vec2 at) {
    float radius = ui_min(b.width, b.height) / 2, dx = at.x - (b.x + b.width / 2), dy = at.y - (b.y + b.height / 2);
    return dx * dx + dy * dy <= radius * radius;
}

static bool ui_follow(fx_ui *ui, fx_ui_picker_state *state, ui_names *names) {
    fx_ui_pointer p = ui->pointer;
    fx_ui_box box;
    if (p.state == FX_UI_PRESSED_THIS_FRAME) {
        state->held = UI_PART_NONE;
        for (uint8_t part = UI_PART_SQUARE; part <= UI_PART_ALPHA; part++) {
            if (!fx_ui_box_of(ui, ui_name_of(names, ui_part_names[part]), &box) || !ui_inside(box, p.position)) continue;
            if (part == UI_PART_WHEEL && !ui_on_wheel(box, p.position)) continue;
            state->held = part;
        }
    }
    if (p.state != FX_UI_PRESSED && p.state != FX_UI_PRESSED_THIS_FRAME) {
        state->held = UI_PART_NONE;
        return false;
    }
    if (state->held == UI_PART_NONE || state->held > UI_PART_ALPHA || !fx_ui_box_of(ui, ui_name_of(names, ui_part_names[state->held]), &box)) return false;
    float fx = ui_clamp((p.position.x - box.x) / ui_max(box.width, 1), 0, 1), fy = ui_clamp((p.position.y - box.y) / ui_max(box.height, 1), 0, 1);
    switch (state->held) {
    case UI_PART_SQUARE: state->saturation = fx, state->value = 1 - fy; break;
    case UI_PART_HUE: state->hue = ui_min(fy, 0.9999f); break;
    case UI_PART_VALUE: state->value = 1 - fy; break;
    case UI_PART_ALPHA: state->alpha = 1 - fy; break;
    default: {
        float radius = ui_min(box.width, box.height) / 2, dx = p.position.x - (box.x + box.width / 2), dy = p.position.y - (box.y + box.height / 2);
        float turn = fmodf(ui_atan2(dy, dx) / UI_TAU, 1);
        state->hue = turn < 0 ? turn + 1 : turn;
        state->saturation = ui_clamp(sqrtf(dx * dx + dy * dy) / ui_max(radius, 1), 0, 1);
    }
    }
    return true;
}

/* ---- Parts ---------------------------------------------------------------- */

static inline fx_ui_color ui_with_alpha(fx_ui_color c, float a) { return c.a = a, c; }
static inline uint16_t ui_smaller(uint16_t size) { return size > 1 ? (uint16_t)(size - 1) : size; }
static const fx_ui_floating ui_on_parent = { .attach = FX_UI_ATTACH_PARENT };
static const fx_ui_floating ui_on_parent_above = { .attach = FX_UI_ATTACH_PARENT, .z_index = 1 };

static void ui_swatch(fx_ui *ui, fx_ui_str id, fx_ui_color c, const fx_ui_picker_style *style) {
    fx_ui_open(ui, &(fx_ui_declaration){ .id = id, .width = FX_UI_GROW, .height = FX_UI_GROW, .background_color = style->checker });
    fx_ui_empty(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_GROW, .background_color = c });
    fx_ui_close(ui);
}

static bool ui_mode_button(fx_ui *ui, fx_ui_str id, fx_ui_str label, bool on, const fx_ui_picker_style *style) {
    bool pressed = fx_ui_is_element_released(ui, id);
    fx_ui_open(ui, &(fx_ui_declaration){ .id = id, .padding = FX_UI_PAD_XY(8, 2), .corner_radius = FX_UI_RADIUS(style->radius),
                                          .background_color = on ? ui_with_alpha(style->accent, 0.35f)
                                                             : fx_ui_is_pointer_over(ui, id) ? style->border : UI_CLEAR });
    fx_ui_text(ui, label,
               &(fx_ui_text_style){ .font_size = ui_smaller(style->font_size), .color = on ? style->text : style->dim });
    fx_ui_close(ui);
    return pressed;
}

static void ui_marker(fx_ui *ui, float x, float y, fx_ui_color c) {
    const float r = 6;
    bool light = c.r * 0.3f + c.g * 0.59f + c.b * 0.11f > 0.5f;
    fx_ui_empty(ui, &(fx_ui_declaration){
                        .width = FX_UI_FIXED(2 * r), .height = FX_UI_FIXED(2 * r), .corner_radius = FX_UI_RADIUS(r),
                        .background_color = ui_with_alpha(c, 1), .border = FX_UI_BORDER(light ? fx_ui_hex(0) : UI_WHITE, 2),
                        .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_PARENT, .offset = { x - r, y - r }, .z_index = 2 } });
}

static void ui_notch(fx_ui *ui, float width, float y) {
    fx_ui_empty(ui, &(fx_ui_declaration){
                        .width = FX_UI_FIXED(width + 4), .height = FX_UI_FIXED(3), .background_color = UI_WHITE,
                        .border = FX_UI_BORDER(fx_ui_hex(0), 1),
                        .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_PARENT, .offset = { -2, y - 1.5f }, .z_index = 2 } });
}

static void ui_square(fx_ui *ui, const fx_ui_picker_state *state, const fx_ui_picker_options *options, fx_ui_str id) {
    float side = options->size;
    fx_ui_open(ui, &(fx_ui_declaration){ .id = id, .width = FX_UI_FIXED(side), .height = FX_UI_FIXED(side),
                                          .corner_radius = FX_UI_RADIUS(options->style.radius), .background_color = UI_WHITE,
                                          .gradient = &(fx_ui_gradient){ fx_ui_hsv(state->hue, 1, 1, 1), FX_UI_TOWARD_RIGHT } });
    fx_ui_empty(ui, &(fx_ui_declaration){ .width = FX_UI_FIXED(side), .height = FX_UI_FIXED(side), .corner_radius = FX_UI_RADIUS(options->style.radius),
                                           .gradient = &(fx_ui_gradient){ fx_ui_hex(0), FX_UI_TOWARD_DOWN }, .floating = &ui_on_parent_above });
    ui_marker(ui, state->saturation * side, (1 - state->value) * side, fx_ui_picker_color(state));
    fx_ui_close(ui);
}

static void ui_hue_bar(fx_ui *ui, const fx_ui_picker_state *state, const fx_ui_picker_options *options, fx_ui_str id) {
    static const uint32_t stops[] = { 0xFF0000, 0xFFFF00, 0x00FF00, 0x00FFFF, 0x0000FF, 0xFF00FF, 0xFF0000 };
    float height = options->size;
    fx_ui_open(ui, &(fx_ui_declaration){ .id = id, .width = FX_UI_FIXED(UI_BAR_WIDTH), .height = FX_UI_FIXED(height), .direction = FX_UI_TOP_TO_BOTTOM });
    for (int k = 0; k < 6; k++)
        fx_ui_empty(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_GROW, .background_color = fx_ui_hex(stops[k]),
                                               .gradient = &(fx_ui_gradient){ fx_ui_hex(stops[k + 1]), FX_UI_TOWARD_DOWN } });
    ui_notch(ui, UI_BAR_WIDTH, state->hue * height);
    fx_ui_close(ui);
}

static void ui_value_bar(fx_ui *ui, const fx_ui_picker_state *state, const fx_ui_picker_options *options, fx_ui_str id) {
    float height = options->size;
    fx_ui_open(ui, &(fx_ui_declaration){ .id = id, .width = FX_UI_FIXED(UI_BAR_WIDTH), .height = FX_UI_FIXED(height),
                                          .corner_radius = FX_UI_RADIUS(options->style.radius),
                                          .background_color = fx_ui_hsv(state->hue, state->saturation, 1, 1),
                                          .gradient = &(fx_ui_gradient){ fx_ui_hex(0), FX_UI_TOWARD_DOWN } });
    ui_notch(ui, UI_BAR_WIDTH, (1 - state->value) * height);
    fx_ui_close(ui);
}

static void ui_alpha_bar(fx_ui *ui, const fx_ui_picker_state *state, const fx_ui_picker_options *options, fx_ui_str id) {
    float height = options->size, cell = UI_BAR_WIDTH / 2;
    fx_ui_open(ui, &(fx_ui_declaration){ .id = id, .width = FX_UI_FIXED(UI_BAR_WIDTH), .height = FX_UI_FIXED(height),
                                          .direction = FX_UI_TOP_TO_BOTTOM, .background_color = UI_WHITE });
    uint32_t rows = (uint32_t)ceilf(height / cell);
    for (uint32_t row = 0; row < rows; row++)
        fx_ui_empty(ui, &(fx_ui_declaration){
                            .width = FX_UI_FIXED(cell), .height = FX_UI_FIXED(ui_min(cell, height - (float)row * cell)),
                            .background_color = options->style.checker,
                            .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_PARENT, .offset = { row % 2 ? cell : 0, (float)row * cell } } });
    fx_ui_color c = fx_ui_picker_color(state);
    fx_ui_empty(ui, &(fx_ui_declaration){ .width = FX_UI_FIXED(UI_BAR_WIDTH), .height = FX_UI_FIXED(height), .background_color = ui_with_alpha(c, 1),
                                           .gradient = &(fx_ui_gradient){ ui_with_alpha(c, 0), FX_UI_TOWARD_DOWN }, .floating = &ui_on_parent_above });
    ui_notch(ui, UI_BAR_WIDTH, (1 - state->alpha) * height);
    fx_ui_close(ui);
}

static void ui_spokes(fx_ui *ui, const fx_ui_picker_options *options, float side) {
    enum { COUNT = 120 };
    float radius = side / 2, thickness = UI_TAU * radius / COUNT * 1.6f;
    for (int i = 0; i < COUNT; i++) {
        float turn = (float)i / COUNT;
        fx_ui_empty(ui, &(fx_ui_declaration){
                            .width = FX_UI_FIXED(radius), .height = FX_UI_FIXED(thickness), .background_color = UI_WHITE,
                            .gradient = &(fx_ui_gradient){ fx_ui_hsv(turn, 1, 1, 1), FX_UI_TOWARD_RIGHT },
                            .rotate = &(fx_ui_rotation){ .radians = turn * UI_TAU, .pivot = { 0, 0.5f } },
                            .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_PARENT, .offset = { radius, radius - thickness / 2 } } });
    }
    fx_ui_empty(ui, &(fx_ui_declaration){ .width = FX_UI_FIXED(side + 4), .height = FX_UI_FIXED(side + 4), .corner_radius = FX_UI_RADIUS(radius + 2),
                                           .border = FX_UI_BORDER(options->style.field, 3),
                                           .floating = &(fx_ui_floating){ .attach = FX_UI_ATTACH_PARENT, .offset = { -2, -2 }, .z_index = 1 } });
}

static void ui_wheel(fx_ui *ui, const fx_ui_picker_state *state, const fx_ui_picker_options *options, fx_ui_str id) {
    float side = options->size, radius = side / 2;
    fx_ui_open(ui, &(fx_ui_declaration){ .id = id, .width = FX_UI_FIXED(side), .height = FX_UI_FIXED(side) });
    if (options->has_wheel_image)
        fx_ui_empty(ui, &(fx_ui_declaration){ .width = FX_UI_FIXED(side), .height = FX_UI_FIXED(side),
                                               .image = &(fx_ui_image){ .texture = options->wheel_image }, .floating = &ui_on_parent });
    else
        ui_spokes(ui, options, side);
    fx_ui_empty(ui, &(fx_ui_declaration){ .width = FX_UI_FIXED(side), .height = FX_UI_FIXED(side), .corner_radius = FX_UI_RADIUS(radius),
                                           .background_color = { 0, 0, 0, 1 - state->value }, .floating = &ui_on_parent_above });
    float angle = state->hue * 2 * 3.14159265358979323846f;
    ui_marker(ui, radius + ui_cos(angle) * state->saturation * radius, radius + ui_sin(angle) * state->saturation * radius, fx_ui_picker_color(state));
    fx_ui_close(ui);
}

static void ui_field_box(fx_ui *ui, const fx_ui_picker_style *style, fx_ui_str id, float width) {
    fx_ui_text_input(ui,
                     &(fx_ui_declaration){ .id = id, .width = FX_UI_FIXED(width), .height = FX_UI_FIXED((float)style->font_size + 8),
                                           .padding = FX_UI_PAD_XY(4, 2), .corner_radius = FX_UI_RADIUS(style->radius),
                                           .background_color = style->field,
                                           .border = FX_UI_BORDER(fx_ui_is_focused(ui, id) ? style->accent : style->border, 1) },
                     &(fx_ui_field){ .font_size = style->font_size, .text_color = style->text, .cursor_color = style->text });
}

static bool ui_hex_field(fx_ui *ui, fx_ui_picker_state *state, const fx_ui_picker_style *style, fx_ui_str id) {
    ui_field_box(ui, style, id, 84);
    if (!fx_ui_is_focused(ui, id)) {
        char hex[10];
        fx_ui_set_text_value(ui, id, (fx_ui_str){ hex, fx_ui_hex_of(hex, fx_ui_picker_color(state)) });
        return false;
    }
    fx_ui_str typed = { "", 0 };
    fx_ui_color c;
    if ((!fx_ui_text_changed(ui, id) && !fx_ui_text_submitted(ui, id)) || !fx_ui_text_value_of(ui, id, &typed) || !fx_ui_parse_hex(typed, &c)) return false;
    fx_ui_picker_set(state, c);
    return true;
}

/* A whole number written out, as the Zig library's {d} of a rounded one. */
static size_t ui_print_whole(char out[16], float v) {
    float rounded = __builtin_roundf(v);
    long long n = (long long)ui_clamp(rounded, -1e15f, 1e15f);
    char digits[20];
    size_t count = 0, len = 0;
    unsigned long long u = n < 0 ? (unsigned long long)-n : (unsigned long long)n;
    do digits[count++] = (char)('0' + u % 10), u /= 10;
    while (u);
    if (n < 0) out[len++] = '-';
    while (count) out[len++] = digits[--count];
    return len;
}

static bool ui_number_field(fx_ui *ui, const fx_ui_picker_style *style, ui_names *names, const char *letter, float shown, float most, float *typed) {
    fx_ui_str id = ui_name_of(names, letter);
    fx_ui_text(ui, (fx_ui_str){ letter, strlen(letter) }, &(fx_ui_text_style){ .font_size = ui_smaller(style->font_size), .color = style->dim });
    ui_field_box(ui, style, id, 38);
    if (!fx_ui_is_focused(ui, id)) {
        char buffer[16];
        fx_ui_set_text_value(ui, id, (fx_ui_str){ buffer, ui_print_whole(buffer, shown) });
        return false;
    }
    fx_ui_str value;
    if ((!fx_ui_text_changed(ui, id) && !fx_ui_text_submitted(ui, id)) || !fx_ui_text_value_of(ui, id, &value)) return false;
    const char *s = value.ptr;
    size_t len = value.len;
    while (len && *s == ' ') s++, len--;
    while (len && s[len - 1] == ' ') len--;
    if (!ui_read_number(s, len, typed)) return false;
    *typed = ui_clamp(*typed, 0, most);
    return true;
}

static inline void ui_row(fx_ui *ui, uint16_t gap, bool centred) {
    fx_ui_open(ui, &(fx_ui_declaration){ .direction = FX_UI_LEFT_TO_RIGHT, .gap = gap, .align_y = centred ? FX_UI_CENTER_Y : FX_UI_TOP });
}

FX_UI_API bool fx_ui_picker(fx_ui *ui, fx_ui_picker_state *state, const fx_ui_picker_options *options) {
    ui_names names = { .base = options->id };
    const fx_ui_picker_style *style = &options->style;
    bool changed = ui_follow(ui, state, &names);
    fx_ui_open(ui, &(fx_ui_declaration){ .direction = FX_UI_TOP_TO_BOTTOM, .gap = 8 });

    ui_row(ui, 6, true);
    fx_ui_open(ui, &(fx_ui_declaration){ .id = ui_name_of(&names, "swatches"), .width = FX_UI_FIXED(48), .height = FX_UI_FIXED(22),
                                          .direction = FX_UI_LEFT_TO_RIGHT, .corner_radius = FX_UI_RADIUS(style->radius),
                                          .border = FX_UI_BORDER(style->border, 1), .clip = FX_UI_CLIP_BOTH });
    fx_ui_str before = ui_name_of(&names, "before");
    ui_swatch(ui, before, state->before, style);
    ui_swatch(ui, ui_name_of(&names, "after"), fx_ui_picker_color(state), style);
    fx_ui_close(ui);
    if (fx_ui_is_element_released(ui, before)) fx_ui_picker_set(state, state->before), changed = true;
    changed = ui_hex_field(ui, state, style, ui_name_of(&names, "hex")) || changed;
    fx_ui_open(ui, &(fx_ui_declaration){ .direction = FX_UI_LEFT_TO_RIGHT, .gap = 2, .padding = FX_UI_PAD_ALL(2),
                                          .corner_radius = FX_UI_RADIUS(style->radius + 1), .background_color = style->field,
                                          .border = FX_UI_BORDER(style->border, 1) });
    if (ui_mode_button(ui, ui_name_of(&names, "square-mode"), options->square_name.len ? options->square_name : FX_UI_STR("Square"), state->mode == FX_UI_PICK_SQUARE, style)) state->mode = FX_UI_PICK_SQUARE;
    if (ui_mode_button(ui, ui_name_of(&names, "wheel-mode"), options->wheel_name.len ? options->wheel_name : FX_UI_STR("Wheel"), state->mode == FX_UI_PICK_WHEEL, style)) state->mode = FX_UI_PICK_WHEEL;
    fx_ui_close(ui);
    fx_ui_close(ui);

    ui_row(ui, 8, false);
    if (state->mode == FX_UI_PICK_WHEEL) {
        ui_wheel(ui, state, options, ui_name_of(&names, "wheel"));
        ui_value_bar(ui, state, options, ui_name_of(&names, "value"));
    } else {
        ui_square(ui, state, options, ui_name_of(&names, "square"));
        ui_hue_bar(ui, state, options, ui_name_of(&names, "hue"));
    }
    if (options->alpha) ui_alpha_bar(ui, state, options, ui_name_of(&names, "alpha"));
    fx_ui_close(ui);

    if (options->swatch_count > 0) {
        fx_ui_open(ui, &(fx_ui_declaration){ .direction = FX_UI_LEFT_TO_RIGHT, .gap = 4, .wrap = true, .wrap_gap = 4 });
        for (size_t i = 0; i < options->swatch_count; i++) {
            char part[16] = "swatch-";
            char digits[16];
            size_t n = ui_print_whole(digits, (float)i);
            memcpy(part + 7, digits, n);
            part[7 + n] = 0;
            fx_ui_str id = ui_name_of(&names, part);
            fx_ui_color offered = options->swatches[i];
            fx_ui_empty(ui, &(fx_ui_declaration){ .id = id, .width = FX_UI_FIXED(18), .height = FX_UI_FIXED(18), .corner_radius = FX_UI_RADIUS(style->radius),
                                                   .background_color = ui_with_alpha(offered, 1),
                                                   .border = FX_UI_BORDER(fx_ui_is_pointer_over(ui, id) ? style->text : style->border, 1) });
            if (fx_ui_is_element_released(ui, id)) {
                float kept = state->alpha;
                fx_ui_picker_set(state, offered);
                state->alpha = kept;
                changed = true;
            }
        }
        fx_ui_close(ui);
    }

    static const char *const channel_names[4] = { "R", "G", "B", "A" };
    fx_ui_color rgba = fx_ui_picker_color(state);
    float channels[4] = { rgba.r, rgba.g, rgba.b, rgba.a }, typed;
    ui_row(ui, 4, true);
    for (int i = 0; i < (options->alpha ? 4 : 3); i++) {
        if (!ui_number_field(ui, style, &names, channel_names[i], channels[i] * 255, 255, &typed)) continue;
        fx_ui_color c = fx_ui_picker_color(state);
        float *slot[4] = { &c.r, &c.g, &c.b, &c.a };
        *slot[i] = typed / 255;
        fx_ui_picker_set(state, c);
        changed = true;
    }
    fx_ui_close(ui);

    ui_row(ui, 4, true);
    if (ui_number_field(ui, style, &names, "H", state->hue * 360, 360, &typed)) {
        float turn = fmodf(typed / 360, 1);
        state->hue = turn < 0 ? turn + 1 : turn;
        changed = true;
    }
    if (ui_number_field(ui, style, &names, "S", state->saturation * 100, 100, &typed)) state->saturation = typed / 100, changed = true;
    if (ui_number_field(ui, style, &names, "V", state->value * 100, 100, &typed)) state->value = typed / 100, changed = true;
    fx_ui_close(ui);

    fx_ui_close(ui);
    return changed;
}
