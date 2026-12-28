/* SPDX-License-Identifier: MIT OR Apache-2.0 */
#ifndef FLUXION_UI_H
#define FLUXION_UI_H

/* Fluxion UI: an immediate-mode interface, laid out in three passes - fit on
 * close, grow and shrink one axis and then the other, place and emit - into a
 * list of draw commands any renderer can follow (fluxion_ui_render.h has a
 * GPU one over Fluxion RHI and one into a picture in memory).
 *
 *   fx_ui *ui = fx_ui_create();
 *   fx_ui_set_monospace(ui, 0.5f, 1.25f);
 *   fx_ui_begin(ui, FX_UI_SURFACE(1280, 720));
 *   fx_ui_open(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .padding = FX_UI_PAD_ALL(8) });
 *   fx_ui_text(ui, FX_UI_STR("hello"), &(fx_ui_text_style){ .font_size = 16 });
 *   fx_ui_close(ui);
 *   const fx_ui_command *drawn; size_t count;
 *   fx_ui_end(ui, &drawn, &count);
 *
 * A declaration left at zero is the default everywhere: a size that fits, no
 * padding, nothing drawn. What has a default other than nothing - a shadow, a
 * turn about the middle, a scroll bar - is a pointer, null for none, and a
 * macro here gives it its defaults. A colour left at zero where white or grey
 * is the default (a text style's, a field's) is that default. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "fluxion_basics.h"
#include "fluxion_math.h"

#ifdef __cplusplus
extern "C" {
#endif

#if !defined(FX_UI_SHARED)
# define FX_UI_API
#elif defined(FX_UI_BUILD)
# define FX_UI_API FX_EXPORT
#else
# define FX_UI_API FX_IMPORT
#endif

#define FX_UI_ABI_VERSION 1u
typedef struct fx_ui fx_ui;
FX_UI_API uint32_t fx_ui_abi_version(void);

typedef enum fx_ui_status {
    FX_UI_OK = 0,
    FX_UI_OUT_OF_MEMORY = 1,
    /* fx_ui_end with an element still open. */
    FX_UI_ELEMENT_LEFT_OPEN = 2,
    /* fx_ui_close with nothing open. */
    FX_UI_NOTHING_TO_CLOSE = 3,
    /* More than FX_UI_MAX_DEPTH elements inside one another. */
    FX_UI_TOO_DEEP = 4,
    /* An element whose width and height are both a ratio of the other. */
    FX_UI_RATIO_ON_BOTH_AXES = 5,
} fx_ui_status;

#define FX_UI_MAX_DEPTH 256

FX_UI_API const char *fx_ui_status_name(int status);

/* ---- Geometry ------------------------------------------------------------- */

/* A run of bytes, UTF-8, not necessarily ended by a nought. */
typedef struct fx_ui_str { const char *ptr; size_t len; } fx_ui_str;
#define FX_UI_STR(literal) ((fx_ui_str){ (literal), sizeof(literal) - 1 })
/* The same, as an initializer of a static table. */
#define FX_UI_STR_INIT(literal) { (literal), sizeof(literal) - 1 }

typedef struct fx_ui_color { float r, g, b, a; } fx_ui_color;
typedef struct fx_ui_box { float x, y, width, height; } fx_ui_box;
typedef struct fx_ui_size { float width, height; } fx_ui_size;
/* Where (x, y) goes: x_axis * x + y_axis * y + origin. */
typedef struct fx_ui_transform { fx_math_vec2 x_axis, y_axis, origin; } fx_ui_transform;
typedef struct fx_ui_padding { uint16_t left, right, top, bottom; } fx_ui_padding;
typedef struct fx_ui_corners { float top_left, top_right, bottom_right, bottom_left; } fx_ui_corners;

#define FX_UI_IDENTITY ((fx_ui_transform){ { 1, 0 }, { 0, 1 }, { 0, 0 } })
#define FX_UI_PAD_ALL(n) ((fx_ui_padding){ (n), (n), (n), (n) })
#define FX_UI_PAD_XY(x, y) ((fx_ui_padding){ (x), (x), (y), (y) })
#define FX_UI_RADIUS(r) ((fx_ui_corners){ (r), (r), (r), (r) })

enum { FX_UI_LEFT = 0, FX_UI_CENTER_X = 1, FX_UI_RIGHT = 2 };
enum { FX_UI_TOP = 0, FX_UI_CENTER_Y = 1, FX_UI_BOTTOM = 2 };

/* ---- Colour --------------------------------------------------------------- */

/* 0xRRGGBB, opaque. */
FX_UI_API fx_ui_color fx_ui_hex(uint32_t rgb);
/* 0xRRGGBBAA, the alpha last as CSS writes it. */
FX_UI_API fx_ui_color fx_ui_hexa(uint32_t rgba);
FX_UI_API fx_ui_color fx_ui_bytes(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
/* Oklab's lightness, chroma and hue in degrees; out of gamut clipped. */
FX_UI_API fx_ui_color fx_ui_oklch(float l, float c, float h_degrees);
/* Hue, saturation and value from nought to one, and an alpha. */
FX_UI_API fx_ui_color fx_ui_hsv(float h, float s, float v, float a);
/* Its hue, saturation and value; a grey's hue is nought. */
FX_UI_API void fx_ui_to_hsv(fx_ui_color color, float hsv[3]);
FX_UI_API fx_ui_color fx_ui_lerp(fx_ui_color from, fx_ui_color to, float t);

/* ---- What an element asks for --------------------------------------------- */

enum { FX_UI_FIT = 0, FX_UI_GROW_KIND = 1, FX_UI_FIXED_KIND = 2, FX_UI_PERCENT_KIND = 3, FX_UI_RATIO_KIND = 4 };

/* How an element decides its size on one axis. A max at or below nought is
 * none, but for a fixed size; a grow's weight at or below nought is one. */
typedef struct fx_ui_sizing {
    uint8_t kind;
    float min, max;
    /* A percent's share of the parent's inner size, a ratio's multiple of the
     * other axis. */
    float fraction;
    /* A percent's pixels more, or fewer below nought. */
    float extra;
    /* A grow's share of what is spare, beside its siblings'. */
    float weight;
} fx_ui_sizing;

#define FX_UI_GROW ((fx_ui_sizing){ .kind = FX_UI_GROW_KIND })
#define FX_UI_FIXED(size) ((fx_ui_sizing){ .kind = FX_UI_FIXED_KIND, .min = (size), .max = (size) })
/* This many where the parent has room, down to `least` where it has not. */
#define FX_UI_FIXED_DOWN_TO(size, least) ((fx_ui_sizing){ .kind = FX_UI_FIXED_KIND, .min = (least) < (size) ? (least) : (size), .max = (size) })
#define FX_UI_PERCENT(of) ((fx_ui_sizing){ .kind = FX_UI_PERCENT_KIND, .fraction = (of) })
#define FX_UI_PERCENT_PLUS(of, pixels) ((fx_ui_sizing){ .kind = FX_UI_PERCENT_KIND, .fraction = (of), .extra = (pixels) })
#define FX_UI_FIT_BETWEEN(lo, hi) ((fx_ui_sizing){ .kind = FX_UI_FIT, .min = (lo), .max = (hi) })
#define FX_UI_GROW_BETWEEN(lo, hi) ((fx_ui_sizing){ .kind = FX_UI_GROW_KIND, .min = (lo), .max = (hi) })
#define FX_UI_GROW_WEIGHTED(share) ((fx_ui_sizing){ .kind = FX_UI_GROW_KIND, .weight = (share) })
#define FX_UI_AT_LEAST(size) ((fx_ui_sizing){ .kind = FX_UI_FIT, .min = (size) })
#define FX_UI_RATIO(of_other) ((fx_ui_sizing){ .kind = FX_UI_RATIO_KIND, .fraction = (of_other) })

enum { FX_UI_LEFT_TO_RIGHT = 0, FX_UI_TOP_TO_BOTTOM = 1 };

/* A fill from the background colour at the left or top to `to`. */
enum { FX_UI_TOWARD_RIGHT = 0, FX_UI_TOWARD_DOWN = 1 };
typedef struct fx_ui_gradient { fx_ui_color to; uint8_t toward; } fx_ui_gradient;

enum { FX_UI_BORDER_INSIDE = 0, FX_UI_BORDER_MIDDLE = 1, FX_UI_BORDER_OUTSIDE = 2 };
/* A line around an element: none while its colour or its widths are nought. */
typedef struct fx_ui_border {
    fx_ui_color color;
    fx_ui_padding width;
    uint8_t position;
} fx_ui_border;
#define FX_UI_BORDER(colour, w) ((fx_ui_border){ (colour), FX_UI_PAD_ALL(w), FX_UI_BORDER_INSIDE })

/* A soft shadow outside an element: none while its colour is clear. */
typedef struct fx_ui_shadow {
    fx_ui_color color;
    /* CSS's blur radius. */
    float blur;
    fx_math_vec2 offset;
    float spread;
} fx_ui_shadow;
#define FX_UI_SHADOW_DEFAULT ((fx_ui_shadow){ { 0, 0, 0, 0.25f }, 8, { 0, 0 }, 0 })

/* A scroll bar; zeros are 6 wide, corners of 3, a half-clear grey thumb at
 * least 20 long, no track, never hidden. */
typedef struct fx_ui_scrollbar {
    float width, corner_radius;
    fx_ui_color thumb_color, track_color;
    float min_thumb_size;
    /* Fades out after this long untouched; nought or less never. */
    float hide_after_seconds;
} fx_ui_scrollbar;

/* What happens to content larger than the element. */
typedef struct fx_ui_clip {
    bool horizontal, vertical;
    /* A press and drag on the content does not scroll it (but for touch). */
    bool no_drag_scroll;
    bool scroll_x, scroll_y;
    const fx_ui_scrollbar *scrollbar;
} fx_ui_clip;
#define FX_UI_CLIP_BOTH ((fx_ui_clip){ .horizontal = true, .vertical = true })
#define FX_UI_SCROLL_X ((fx_ui_clip){ .horizontal = true, .scroll_x = true })
#define FX_UI_SCROLL_Y ((fx_ui_clip){ .vertical = true, .scroll_y = true })
#define FX_UI_SCROLL ((fx_ui_clip){ .horizontal = true, .vertical = true, .scroll_x = true, .scroll_y = true })

enum {
    FX_UI_CURSOR_NONE = 0,
    FX_UI_CURSOR_ARROW, FX_UI_CURSOR_IBEAM, FX_UI_CURSOR_CROSSHAIR, FX_UI_CURSOR_POINTING_HAND,
    FX_UI_CURSOR_RESIZE_EW, FX_UI_CURSOR_RESIZE_NS, FX_UI_CURSOR_RESIZE_NWSE, FX_UI_CURSOR_RESIZE_NESW,
    FX_UI_CURSOR_RESIZE_ALL, FX_UI_CURSOR_NOT_ALLOWED,
};

enum { FX_UI_ATTACH_PARENT = 0, FX_UI_ATTACH_ROOT = 1, FX_UI_ATTACH_ID = 2 };
enum { FX_UI_CUT_NONE = 0, FX_UI_CUT_TARGET = 1, FX_UI_CUT_LIKE_CHILDREN = 2 };
typedef struct fx_ui_anchor { uint8_t element_x, element_y, parent_x, parent_y; } fx_ui_anchor;
/* Where a floating element sits on its target, in fractions of both. */
typedef struct fx_ui_fractions { float element_x, element_y, target_x, target_y; } fx_ui_fractions;

/* Out of the flow, hung off its parent, the root or a named element. */
typedef struct fx_ui_floating {
    uint8_t attach;
    /* The element it hangs off, for FX_UI_ATTACH_ID. Read as declared. */
    fx_ui_str to;
    fx_ui_anchor anchor;
    /* Instead of the anchor, when not null. */
    const fx_ui_fractions *fractions;
    fx_math_vec2 offset;
    int16_t z_index;
    uint8_t clip;
    bool keep_on_screen;
} fx_ui_floating;

/* Called when the frame ends, from fx_ui_end; none while `call` is null. */
typedef struct fx_ui_pointer {
    fx_math_vec2 position;
    uint8_t state;
} fx_ui_pointer;
enum { FX_UI_IDLE = 0, FX_UI_PRESSED_THIS_FRAME = 1, FX_UI_PRESSED = 2, FX_UI_RELEASED_THIS_FRAME = 3 };

typedef struct fx_ui_event {
    uint32_t id;
    fx_ui_pointer pointer;
    /* For a release: whether it came up on the element it went down on. */
    bool on_target;
} fx_ui_event;
typedef void (*fx_ui_callback_fn)(void *context, const fx_ui_event *event);
typedef struct fx_ui_callback { fx_ui_callback_fn call; void *context; } fx_ui_callback;

/* A turn, of an element and what is in it or of its own box alone; the pivot
 * in fractions of the box. Changes nothing about the layout. */
typedef struct fx_ui_rotation {
    float radians;
    fx_math_vec2 pivot;
    bool flip_x, flip_y;
} fx_ui_rotation;
#define FX_UI_TURN(rad) ((fx_ui_rotation){ (rad), { 0.5f, 0.5f }, false, false })

/* A size about a point of the box, of an element and what is in it. */
typedef struct fx_ui_scale { float factor; fx_math_vec2 pivot; } fx_ui_scale;
#define FX_UI_SCALE(by) ((fx_ui_scale){ (by), { 0.5f, 0.5f } })

/* How much of an element and what is in it shows, and what it is seen
 * through; a tint left at zero is white. */
typedef struct fx_ui_ink { float opacity; fx_ui_color tint; } fx_ui_ink;
#define FX_UI_FADE(o) ((fx_ui_ink){ (o), { 1, 1, 1, 1 } })

/* Four fixed borders around a stretchable centre: the source's in fractions
 * of the image's source, the destination's in interface pixels. */
typedef struct fx_ui_nine_slice {
    float source_left, source_right, source_top, source_bottom;
    fx_ui_padding border;
} fx_ui_nine_slice;

/* A picture in the element's box: the texture is a number the renderer was
 * given a table for. A source left at zero is the whole texture, a tint left
 * at zero white. */
typedef struct fx_ui_image {
    uint32_t texture;
    fx_ui_color background_color;
    fx_ui_box source;
    fx_ui_color tint;
    const fx_ui_nine_slice *nine_slice;
} fx_ui_image;

/* How an element takes the focus from the keyboard or a pad. */
enum { FX_UI_KEYS_NAVIGATION = 0, FX_UI_KEYS_ALL = 1 };
typedef struct fx_ui_focus {
    bool numbered;
    int16_t tab_index;
    /* Where the arrows, Tab and Shift+Tab go from here, by name. */
    fx_ui_str up, down, left, right, next, previous;
    /* Taken only from a press or fx_ui_set_focus, never from Tab. */
    bool not_a_tab_stop;
    uint8_t keys;
} fx_ui_focus;

/* Everything an element is. */
typedef struct fx_ui_declaration {
    /* A name, so hover, focus, scroll and typing follow it between frames.
     * Unnamed elements are numbered by their parent and place. */
    fx_ui_str id;
    fx_ui_sizing width, height;
    fx_ui_padding padding;
    uint16_t gap;
    uint8_t align_x, align_y, direction;
    /* Children that do not fit start a new line, `wrap_gap` apart. */
    bool wrap;
    uint16_t wrap_gap;
    /* Held to this aspect ratio inside (contain) or past (cover) its room. */
    float contain, cover;
    fx_ui_color background_color;
    const fx_ui_gradient *gradient;
    fx_ui_corners corner_radius;
    fx_ui_border border;
    fx_ui_shadow shadow;
    fx_ui_clip clip;
    uint8_t cursor;
    const fx_ui_floating *floating;
    fx_ui_callback on_hover, on_press, on_release, on_focus, on_unfocus;
    const fx_ui_image *image;
    /* A box the program draws itself, known by this number: nought is none. */
    uint32_t custom;
    const fx_ui_rotation *rotate, *rotate_shape;
    const fx_ui_scale *scale;
    const fx_ui_ink *ink;
    /* The pointer stops here rather than reaching what is behind. */
    bool capture;
    /* The pointer goes through to what is behind. */
    bool passthrough;
    /* A press here leaves the keyboard where it is. */
    bool preserve_focus;
    const fx_ui_focus *focus;
    int16_t z_index;
} fx_ui_declaration;

/* The surface an interface is laid out on: its size in real pixels, what to
 * multiply every length by (nought or less is one), and how far in from each
 * edge the interface keeps. */
typedef struct fx_ui_surface {
    float width, height;
    float scale;
    fx_ui_padding safe_area;
} fx_ui_surface;
#define FX_UI_SURFACE(w, h) ((fx_ui_surface){ (w), (h), 1, { 0, 0, 0, 0 } })

/* ---- Text ----------------------------------------------------------------- */

enum { FX_UI_WRAP_WORDS = 0, FX_UI_WRAP_NEWLINE = 1, FX_UI_WRAP_NONE = 2 };

/* An edge round every letter, behind them all, as wide as `width` pixels. */
typedef struct fx_ui_outline { fx_ui_color color; uint16_t width; } fx_ui_outline;
enum { FX_UI_MOST_OUTLINE = 64 }; /* a wider one is drawn as wide as this */

/* A colour left at zero is white, a font size at nought sixteen; a null
 * style is every default. */
typedef struct fx_ui_text_style {
    fx_ui_color color;
    /* None while its width is nought. */
    fx_ui_outline outline;
    uint16_t font_size, letter_spacing, line_height, font;
    uint8_t wrap, alignment;
} fx_ui_text_style;

/* How wide a run of text is and how tall a line: whoever answers. */
typedef fx_ui_size (*fx_ui_measure_fn)(void *context, const char *text, size_t len, const fx_ui_text_style *style);
typedef float (*fx_ui_line_height_fn)(void *context, const fx_ui_text_style *style);
FX_UI_API void fx_ui_set_measurer(fx_ui *ui, fx_ui_measure_fn measure, fx_ui_line_height_fn line_height, void *context);
/* Every character `advance` em wide, every line `line_spacing` em tall. */
FX_UI_API void fx_ui_set_monospace(fx_ui *ui, float advance, float line_spacing);

/* Markup effects, as fx_ui_text_command carries them. */
enum { FX_UI_WAVE = 0, FX_UI_PULSE, FX_UI_SWING, FX_UI_JITTER, FX_UI_TRANSFORM, FX_UI_GRADIENT, FX_UI_REVEAL };
enum { FX_UI_REVEAL_TYPE = 0, FX_UI_REVEAL_FADE, FX_UI_REVEAL_SCALE };
#define FX_UI_MAX_STOPS 12
typedef struct fx_ui_cycle { float width, frequency, amplitude, phase; } fx_ui_cycle;
typedef struct fx_ui_stop { float at; fx_ui_color color; } fx_ui_stop;
typedef struct fx_ui_effect {
    uint8_t kind;
    union {
        struct { fx_ui_cycle cycle; float direction; } wave;
        fx_ui_cycle pulse, swing;
        struct { fx_math_vec2 radius; float rotation; } jitter;
        struct { fx_math_vec2 translate, scale; float rotate; } transform;
        struct { float speed; uint8_t count; fx_ui_stop stops[FX_UI_MAX_STOPS]; } gradient;
        struct { uint8_t kind; bool out; float speed, trail, delay; uint32_t clock; } reveal;
    } as;
} fx_ui_effect;

FX_UI_API float fx_ui_cycle_at(fx_ui_cycle cycle, double seconds, float index);
FX_UI_API fx_ui_color fx_ui_gradient_sample(const fx_ui_effect *gradient, float position);

/* ---- Draw commands -------------------------------------------------------- */

enum {
    FX_UI_COMMAND_NONE = 0, FX_UI_COMMAND_SHADOW, FX_UI_COMMAND_RECTANGLE, FX_UI_COMMAND_BORDER,
    FX_UI_COMMAND_TEXT, FX_UI_COMMAND_IMAGE, FX_UI_COMMAND_CUSTOM, FX_UI_COMMAND_SCISSOR_START,
    FX_UI_COMMAND_SCISSOR_END,
};

typedef struct fx_ui_rectangle_command {
    fx_ui_color color;
    /* Fading to `gradient.to` when `has_gradient`. */
    bool has_gradient;
    fx_ui_gradient gradient;
    fx_ui_corners corner_radius;
} fx_ui_rectangle_command;

typedef struct fx_ui_shadow_command {
    fx_ui_color color;
    float blur;
    fx_ui_corners corner_radius;
    /* The element casting it, where nothing is drawn. */
    fx_ui_box caster;
    fx_ui_corners caster_radius;
} fx_ui_shadow_command;

typedef struct fx_ui_border_command {
    fx_ui_color color;
    fx_ui_padding width;
    fx_ui_corners corner_radius;
    uint8_t position;
} fx_ui_border_command;

typedef struct fx_ui_text_command {
    const char *text;
    uint32_t len;
    /* The characters before this piece in its run, for effects. */
    uint32_t first;
    fx_ui_color color;
    uint16_t font_size, letter_spacing, line_height, font;
    bool has_outline;
    /* Drawn as a shadow behind the text. */
    bool silhouette;
    fx_ui_outline outline;
    const fx_ui_effect *effects;
    uint32_t effect_count;
} fx_ui_text_command;

typedef struct fx_ui_image_command {
    fx_ui_color background_color;
    fx_ui_corners corner_radius;
    uint32_t texture;
    fx_ui_box source;
    fx_ui_color tint;
    bool has_nine_slice;
    fx_ui_nine_slice nine_slice;
} fx_ui_image_command;

typedef struct fx_ui_custom_command { uint32_t data; fx_ui_color tint; } fx_ui_custom_command;

typedef struct fx_ui_command {
    fx_ui_box box;
    fx_ui_transform transform;
    uint32_t id;
    int16_t z_index;
    uint8_t kind;
    union {
        fx_ui_shadow_command shadow;
        fx_ui_rectangle_command rectangle;
        fx_ui_border_command border;
        fx_ui_text_command text;
        fx_ui_image_command image;
        fx_ui_custom_command custom;
    } as;
} fx_ui_command;

/* Whether a command draws anything at all. */
FX_UI_API bool fx_ui_command_visible(const fx_ui_command *command);

/* ---- The interface -------------------------------------------------------- */


FX_UI_API fx_ui *fx_ui_create(void);
FX_UI_API void fx_ui_destroy(fx_ui *ui);

/* A frame: begin, declare, end. The commands stay until the next begin. */
FX_UI_API void fx_ui_begin(fx_ui *ui, fx_ui_surface surface);
FX_UI_API void fx_ui_open(fx_ui *ui, const fx_ui_declaration *declaration);
FX_UI_API void fx_ui_close(fx_ui *ui);
/* An element with nothing in it: open and close. */
FX_UI_API void fx_ui_empty(fx_ui *ui, const fx_ui_declaration *declaration);
FX_UI_API void fx_ui_text(fx_ui *ui, fx_ui_str text, const fx_ui_text_style *style);
/* Text with {color=red|...}, {b|...}, {wave|...} and the rest in it. */
FX_UI_API void fx_ui_markup(fx_ui *ui, fx_ui_str markup, const fx_ui_text_style *style);

/* Markup laid out a piece at a time, pictures among the words. */
typedef bool (*fx_ui_picture_fn)(void *context, const char *name, size_t len, fx_ui_image *out);
typedef struct fx_ui_rich {
    /* The font bold words are drawn in; without one they are drawn twice. */
    bool has_bold_font;
    uint16_t bold_font;
    /* Only the first `visible` characters show, when `limited`. */
    bool limited;
    size_t visible;
    fx_ui_picture_fn find_picture;
    void *picture_context;
} fx_ui_rich;
FX_UI_API void fx_ui_rich_text(fx_ui *ui, fx_ui_str markup, const fx_ui_text_style *style, const fx_ui_rich *options);

/* A text field. Colours left at zero are white, a grey placeholder and a
 * half-clear blue selection; a font size at nought is sixteen. */
typedef struct fx_ui_field {
    fx_ui_str placeholder;
    /* The most characters it holds; nought is no limit. */
    size_t max_length;
    bool password, multiline, drag_select, markup;
    uint16_t font_size, line_height;
    fx_ui_color text_color, placeholder_color, cursor_color, selection_color;
    const fx_ui_scrollbar *scrollbar;
} fx_ui_field;
FX_UI_API void fx_ui_text_input(fx_ui *ui, const fx_ui_declaration *declaration, const fx_ui_field *field);

/* The frame laid out and drawn: FX_UI_OK and the commands, or what went
 * wrong first. */
FX_UI_API int fx_ui_end(fx_ui *ui, const fx_ui_command **commands, size_t *count);

/* A name hashed, as elements are known by it. */
FX_UI_API uint32_t fx_ui_identify(fx_ui_str name);

/* ---- Input ---------------------------------------------------------------- */

/* Time passed since the last tick: caret blink, scroll momentum, fading. */
FX_UI_API void fx_ui_tick(fx_ui *ui, float dt);
FX_UI_API void fx_ui_set_pointer(fx_ui *ui, float x, float y, bool down);
FX_UI_API fx_ui_pointer fx_ui_pointer_state(const fx_ui *ui);
FX_UI_API void fx_ui_set_touch(fx_ui *ui, bool touch);
FX_UI_API void fx_ui_set_shift(fx_ui *ui, bool held);
/* The innermost element under the pointer that scrolls that way, scrolled. */
FX_UI_API bool fx_ui_scroll_hovered(fx_ui *ui, float dx, float dy);
FX_UI_API void fx_ui_scroll_by(fx_ui *ui, fx_ui_str name, float dx, float dy);
FX_UI_API void fx_ui_scroll_to(fx_ui *ui, fx_ui_str name, float x, float y);

typedef struct fx_ui_scroll {
    fx_math_vec2 position;
    fx_ui_size content, viewport;
    bool scroll_x, scroll_y;
} fx_ui_scroll;
FX_UI_API bool fx_ui_scroll_of(const fx_ui *ui, fx_ui_str name, fx_ui_scroll *out);
FX_UI_API bool fx_ui_dragging_content(const fx_ui *ui);
FX_UI_API bool fx_ui_dragging_scrollbar(const fx_ui *ui);

/* Of the element open now. */
FX_UI_API bool fx_ui_hovered(const fx_ui *ui);
FX_UI_API bool fx_ui_pressed(const fx_ui *ui);
FX_UI_API bool fx_ui_just_pressed(const fx_ui *ui);
FX_UI_API bool fx_ui_just_released(const fx_ui *ui);
FX_UI_API bool fx_ui_focused(const fx_ui *ui);
/* Of a named element. */
FX_UI_API bool fx_ui_is_pointer_over(const fx_ui *ui, fx_ui_str name);
FX_UI_API bool fx_ui_is_pointer_within(const fx_ui *ui, fx_ui_str name);
FX_UI_API bool fx_ui_is_element_pressed(const fx_ui *ui, fx_ui_str name);
FX_UI_API bool fx_ui_is_element_released(const fx_ui *ui, fx_ui_str name);
FX_UI_API bool fx_ui_is_focused(const fx_ui *ui, fx_ui_str name);
/* Last frame's box of a named element. */
FX_UI_API bool fx_ui_box_of(const fx_ui *ui, fx_ui_str name, fx_ui_box *out);

/* Whether the pointer is over something of the interface's, rather than the
 * game behind it. */
FX_UI_API bool fx_ui_wants_pointer(const fx_ui *ui);
FX_UI_API bool fx_ui_wants_keyboard(const fx_ui *ui);
FX_UI_API bool fx_ui_holds_every_key(const fx_ui *ui);
/* The elements under the pointer, outermost first. */
FX_UI_API const uint32_t *fx_ui_pointer_over(const fx_ui *ui, size_t *count);
/* The pointer's shape over what it is over, or what fx_ui_set_cursor asked. */
FX_UI_API uint8_t fx_ui_cursor(const fx_ui *ui);
FX_UI_API void fx_ui_set_cursor(fx_ui *ui, uint8_t shape);
/* Where the focused field's caret was drawn last frame. */
FX_UI_API bool fx_ui_caret(const fx_ui *ui, fx_ui_box *out);

/* ---- Focus ---------------------------------------------------------------- */

enum { FX_UI_NEXT = 0, FX_UI_PREVIOUS, FX_UI_UP, FX_UI_DOWN, FX_UI_LEFT_WAY, FX_UI_RIGHT_WAY, FX_UI_NO_WAY = 255 };

FX_UI_API void fx_ui_set_focus(fx_ui *ui, fx_ui_str name);
FX_UI_API void fx_ui_clear_focus(fx_ui *ui);
FX_UI_API uint32_t fx_ui_focus_id(const fx_ui *ui);
/* The focus moved by Tab or an arrow: whether it moved. */
FX_UI_API bool fx_ui_navigate(fx_ui *ui, uint8_t way);
FX_UI_API bool fx_ui_navigable(const fx_ui *ui);
/* A way held (FX_UI_NO_WAY for none), each frame: stepped once, then again
 * after the repeat's delay and every interval. */
FX_UI_API void fx_ui_hold_navigation(fx_ui *ui, uint8_t way);
FX_UI_API uint8_t fx_ui_stepped(const fx_ui *ui);
FX_UI_API void fx_ui_set_repeat(fx_ui *ui, float delay, float interval);
/* Enter or a pad's button, on the focused element. */
FX_UI_API void fx_ui_set_activate(fx_ui *ui, bool down);

/* ---- Typing --------------------------------------------------------------- */

enum {
    FX_UI_EDIT_MOVE = 0, FX_UI_EDIT_BACKSPACE, FX_UI_EDIT_DELETE, FX_UI_EDIT_BACKSPACE_WORD,
    FX_UI_EDIT_DELETE_WORD, FX_UI_EDIT_SELECT_ALL, FX_UI_EDIT_COPY, FX_UI_EDIT_CUT, FX_UI_EDIT_PASTE,
    FX_UI_EDIT_SUBMIT, FX_UI_EDIT_UNDO, FX_UI_EDIT_REDO,
};
enum {
    FX_UI_TO_LEFT = 0, FX_UI_TO_RIGHT, FX_UI_TO_WORD_LEFT, FX_UI_TO_WORD_RIGHT, FX_UI_TO_START, FX_UI_TO_END,
    FX_UI_TO_TEXT_START, FX_UI_TO_TEXT_END, FX_UI_TO_UP, FX_UI_TO_DOWN,
};
typedef struct fx_ui_action {
    uint8_t kind;
    /* For a move. */
    uint8_t to;
    bool select;
    /* For a paste. */
    fx_ui_str text;
} fx_ui_action;

/* An action on the focused field. A copy or a cut hands back what it took,
 * held until the next one. */
FX_UI_API fx_ui_str fx_ui_text_action(fx_ui *ui, fx_ui_action action);
FX_UI_API void fx_ui_type_text(fx_ui *ui, fx_ui_str text);
FX_UI_API bool fx_ui_text_value_of(const fx_ui *ui, fx_ui_str name, fx_ui_str *out);
FX_UI_API void fx_ui_set_text_value(fx_ui *ui, fx_ui_str name, fx_ui_str value);
FX_UI_API bool fx_ui_text_changed(const fx_ui *ui, fx_ui_str name);
FX_UI_API bool fx_ui_text_submitted(const fx_ui *ui, fx_ui_str name);
/* The focused field's text, its caret and selection, as an input method
 * sees them. */
typedef struct fx_ui_edit_view {
    fx_ui_str value, shown;
    size_t cursor;
    /* The selection's other end, or SIZE_MAX for none. */
    size_t anchor;
} fx_ui_edit_view;
FX_UI_API bool fx_ui_edit_of(const fx_ui *ui, fx_ui_str name, fx_ui_edit_view *out);
FX_UI_API bool fx_ui_focused_edit(const fx_ui *ui, fx_ui_edit_view *out);
/* An input method's whole text and selection for the focused field. */
FX_UI_API void fx_ui_replace_focused_text(fx_ui *ui, fx_ui_str text, size_t selection_start, size_t selection_end);
FX_UI_API void fx_ui_submit_focused(fx_ui *ui);

/* Elements running out of their parents last frame: a layout's bugs. */
typedef struct fx_ui_spill {
    uint32_t id;
    fx_ui_str text;
    float over_x, over_y;
    fx_ui_box box, within;
} fx_ui_spill;
FX_UI_API size_t fx_ui_spills(const fx_ui *ui, fx_ui_spill *into, size_t capacity);

/* ---- Markup helpers ------------------------------------------------------- */

/* A colour by name, #RRGGBB or (r, g, b); white for anything else. */
FX_UI_API fx_ui_color fx_ui_parse_color(fx_ui_str text);

/* ---- Colour picker -------------------------------------------------------- */

enum { FX_UI_PICK_SQUARE = 0, FX_UI_PICK_WHEEL = 1 };

typedef struct fx_ui_picker_style {
    uint16_t font_size;
    fx_ui_color text, dim, field, border, accent, checker;
    float radius;
} fx_ui_picker_style;
FX_UI_API fx_ui_picker_style fx_ui_picker_style_default(void);

typedef struct fx_ui_picker_options {
    fx_ui_str id;
    float size;
    bool alpha;
    fx_ui_picker_style style;
    /* A texture of fx_ui_wheel_pixels, or the wheel drawn of spokes. */
    bool has_wheel_image;
    uint32_t wheel_image;
    const fx_ui_color *swatches;
    size_t swatch_count;
    /* What the two ways to pick are called; "Square" and "Wheel" where these are empty. */
    fx_ui_str square_name, wheel_name;
} fx_ui_picker_options;
/* An id of "color-picker", 180 across, an alpha bar and the default style. */
FX_UI_API fx_ui_picker_options fx_ui_picker_options_default(void);

typedef struct fx_ui_picker_state {
    float hue, saturation, value, alpha;
    uint8_t mode;
    uint8_t held;
    fx_ui_color before;
} fx_ui_picker_state;
FX_UI_API fx_ui_picker_state fx_ui_picker_state_of(fx_ui_color color);
FX_UI_API void fx_ui_picker_set(fx_ui_picker_state *state, fx_ui_color color);
FX_UI_API fx_ui_color fx_ui_picker_color(const fx_ui_picker_state *state);
/* The picker declared: whether the colour changed. */
FX_UI_API bool fx_ui_picker(fx_ui *ui, fx_ui_picker_state *state, const fx_ui_picker_options *options);
/* A hue and saturation wheel `side` across, RGBA, for a texture. */
FX_UI_API void fx_ui_wheel_pixels(uint32_t side, uint8_t *into);
/* #RRGGBB, or #RRGGBBAA when not opaque, and a nought. */
FX_UI_API size_t fx_ui_hex_of(char out[10], fx_ui_color color);
FX_UI_API bool fx_ui_parse_hex(fx_ui_str text, fx_ui_color *out);

#ifdef __cplusplus
}
#endif

#endif
