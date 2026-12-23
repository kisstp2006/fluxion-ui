/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Controls made of the library's own elements, and the theme they are drawn
 * in: a palette of named colours, sizes worked out from a few metrics, and a
 * recipe for each kind of surface (a look) in each state it can be in. All of
 * it can be changed while the program runs, by a call or by a theme's text,
 * and every control picks the change up on its next frame.
 *
 *   static bool on;
 *   static double speed = 2;
 *   if (fx_ui_button(ui, FX_UI_STR("save"), FX_UI_STR("Save"), NULL)) save();
 *   fx_ui_checkbox(ui, FX_UI_STR("vsync"), &on, FX_UI_STR("Vertical sync"));
 *   fx_ui_number(ui, FX_UI_STR("speed"), &speed, &(fx_ui_number_options){ .has_range = true, .max = 10 });
 *
 * Options are passed by pointer and null is every default; a field left at
 * zero is its default too. A control that changes a value takes a pointer to
 * it and says whether it changed. Ids are copied: a name made in a buffer on
 * the stack is fine. */
#ifndef FLUXION_UI_KIT_H
#define FLUXION_UI_KIT_H

#include "fluxion_ui.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- The palette ---------------------------------------------------------- */

/* The colours of a theme, by what each is for. NONE is no colour at all; the
 * USER slots are the program's own, for looks of its own. */
enum {
    FX_UI_INK_NONE = 0,
    FX_UI_INK_WINDOW, FX_UI_INK_BAR, FX_UI_INK_PANEL, FX_UI_INK_HEADER, FX_UI_INK_TAB, FX_UI_INK_SCENE, FX_UI_INK_MENU,
    FX_UI_INK_HOVER, FX_UI_INK_ROW_HOVER, FX_UI_INK_BORDER, FX_UI_INK_ACCENT, FX_UI_INK_SELECTED, FX_UI_INK_LIST,
    FX_UI_INK_LIST_ALT, FX_UI_INK_CHIP, FX_UI_INK_STATUS, FX_UI_INK_TEXT, FX_UI_INK_DIM_TEXT, FX_UI_INK_DISABLED_TEXT,
    FX_UI_INK_GOOD, FX_UI_INK_WARNING, FX_UI_INK_BAD, FX_UI_INK_FIELD, FX_UI_INK_FIELD_HOVER, FX_UI_INK_FIELD_ACTIVE,
    FX_UI_INK_BUTTON, FX_UI_INK_BUTTON_HOVER, FX_UI_INK_BUTTON_PRESSED, FX_UI_INK_BUTTON_EDGE, FX_UI_INK_HANDLE_HOVER,
    FX_UI_INK_SCROLLBAR, FX_UI_INK_COMPONENT_BAR, FX_UI_INK_COMPONENT_BAR_HOVER, FX_UI_INK_X_AXIS, FX_UI_INK_Y_AXIS,
    FX_UI_INK_Z_AXIS, FX_UI_INK_W_AXIS, FX_UI_INK_GUIDE, FX_UI_INK_BACKDROP, FX_UI_INK_DROP,
    FX_UI_INK_USER0, FX_UI_INK_COUNT = FX_UI_INK_USER0 + 16,
};

typedef struct fx_ui_palette { fx_ui_color ink[FX_UI_INK_COUNT]; } fx_ui_palette;

/* The few colours a whole palette is worked out from: the layers of grey from
 * what is behind everything to what stands out of a panel, the words, and the
 * colours that mean something. */
typedef struct fx_ui_base {
    fx_ui_color ground, surface, panel, raised, line, text, dim_text, faint_text, accent, good, warning, bad;
    fx_ui_color x_axis, y_axis, z_axis, w_axis;
} fx_ui_base;
FX_UI_API fx_ui_palette fx_ui_palette_derive(const fx_ui_base *base);

enum { FX_UI_PALETTE_DARK = 0, FX_UI_PALETTE_GREY, FX_UI_PALETTE_CLASSIC, FX_UI_PALETTE_LIGHT, FX_UI_PALETTE_PRESETS };
FX_UI_API fx_ui_palette fx_ui_palette_preset(uint8_t which);
/* An ink by its name in a theme ("accent", "dim_text", "user3"), or NONE. */
FX_UI_API uint8_t fx_ui_ink_named(fx_ui_str name);
FX_UI_API const char *fx_ui_ink_name(uint8_t ink);

/* ---- Sizes ---------------------------------------------------------------- */

/* How large the words and controls are and how much room is left between
 * them; every size a control uses is worked out from these. */
typedef struct fx_ui_metrics {
    uint16_t font_size, control_height, row_height, corner_radius;
    float spacing;
} fx_ui_metrics;
enum { FX_UI_METRICS_STANDARD = 0, FX_UI_METRICS_COMPACT, FX_UI_METRICS_ROOMY, FX_UI_METRICS_CLASSIC, FX_UI_METRICS_PRESETS };
FX_UI_API fx_ui_metrics fx_ui_metrics_preset(uint8_t which);

/* What the metrics come to. The steps of room are 2, 4, 6, 8, 12 and 16 at a
 * spacing of one. */
typedef struct fx_ui_sizes {
    uint16_t font_size, small_size, smaller_size, smallest_size, name_size, title_size;
    float field_height, row_height, header_height, menubar_height, tree_row;
    float radius, radius_small;
    uint16_t hair, tight, normal, loose, wide, section;
    /* The fonts of strong words and of icons, by their slot. */
    uint16_t strong_font, icon_font;
} fx_ui_sizes;

/* ---- Looks ---------------------------------------------------------------- */

/* A kind of surface. Looks past FX_UI_LOOK_COUNT, up to FX_UI_LOOK_MAX, are
 * the program's own, given with fx_ui_kit_set_recipe. DEFAULT, in a control's
 * options, is the control's own look. */
enum {
    FX_UI_LOOK_DEFAULT = 0,
    FX_UI_LOOK_PANEL, FX_UI_LOOK_BAR, FX_UI_LOOK_HEADER, FX_UI_LOOK_SCENE, FX_UI_LOOK_WELL, FX_UI_LOOK_BUTTON,
    FX_UI_LOOK_PRIMARY, FX_UI_LOOK_GHOST, FX_UI_LOOK_RAIL, FX_UI_LOOK_ROW, FX_UI_LOOK_ITEM, FX_UI_LOOK_TILE,
    FX_UI_LOOK_LISTING, FX_UI_LOOK_TAB, FX_UI_LOOK_CHIP, FX_UI_LOOK_POPUP, FX_UI_LOOK_TOOLTIP, FX_UI_LOOK_DIALOG,
    FX_UI_LOOK_DIALOG_FOOT, FX_UI_LOOK_CARD, FX_UI_LOOK_SHEET, FX_UI_LOOK_CARD_HEADER, FX_UI_LOOK_SEGMENT,
    FX_UI_LOOK_TOOLBAR, FX_UI_LOOK_RULE, FX_UI_LOOK_ICON_TILE, FX_UI_LOOK_PLATE, FX_UI_LOOK_MARKER, FX_UI_LOOK_GROUND,
    FX_UI_LOOK_INSET, FX_UI_LOOK_SUNK, FX_UI_LOOK_STRIPE, FX_UI_LOOK_GROOVE, FX_UI_LOOK_HEAD_BLOCK, FX_UI_LOOK_DANGER,
    FX_UI_LOOK_COUNT, FX_UI_LOOK_MAX = 96,
};

/* How a surface stands: one of several that may hold at once. */
enum { FX_UI_STATE_NORMAL = 0, FX_UI_STATE_HOVER, FX_UI_STATE_ACTIVE, FX_UI_STATE_SELECTED, FX_UI_STATE_DISABLED, FX_UI_STATE_TARGET, FX_UI_STATES };
/* The strongest: out of use, held, picked, a drop's target, under the pointer. */
FX_UI_API uint8_t fx_ui_state_of(bool enabled, bool hover, bool active, bool selected, bool target);

/* A colour a recipe asks for: an ink, taken `by` of the way toward another,
 * seen through `alpha` (zero is one). An ink of NONE is nothing. */
typedef struct fx_ui_tone { uint8_t ink, toward; float by, alpha; } fx_ui_tone;

enum { FX_UI_SIDES_ALL = 0, FX_UI_SIDES_FOOT, FX_UI_SIDES_HEAD, FX_UI_SIDES_LEFT, FX_UI_SIDES_RIGHT };
enum { FX_UI_CORNERS_SMALL = 0, FX_UI_CORNERS_SHARP, FX_UI_CORNERS_NORMAL, FX_UI_CORNERS_LARGE, FX_UI_CORNERS_TOP, FX_UI_CORNERS_FOOT, FX_UI_CORNERS_PILL };
enum { FX_UI_ELEVATION_FLAT = 0, FX_UI_ELEVATION_RAISED, FX_UI_ELEVATION_FLOATING };
/* How a look moves, where its element has an id: its colours glide between
 * states; it drops in a few pixels (a menu), pops up to its size (a dialog),
 * shows out of nothing (a hint), or lands when its motion is replayed. */
enum { FX_UI_MOVES_STILL = 0, FX_UI_MOVES_FADES, FX_UI_MOVES_DROPS, FX_UI_MOVES_POPS, FX_UI_MOVES_SHOWS, FX_UI_MOVES_LANDS };

/* What a look is in every state. */
typedef struct fx_ui_recipe {
    fx_ui_tone fill[FX_UI_STATES], edge[FX_UI_STATES], text[FX_UI_STATES];
    uint8_t sides, corners, elevation, moves;
    /* The edge's width; nought is one. */
    uint16_t edge_width;
} fx_ui_recipe;

/* A look worked out in one state, from the palette and the sizes in effect. */
typedef struct fx_ui_dressing {
    fx_ui_color fill, edge, text;
    fx_ui_padding edge_width;
    fx_ui_corners corners;
    fx_ui_shadow shadow;
} fx_ui_dressing;

/* ---- The theme in effect -------------------------------------------------- */

FX_UI_API void fx_ui_kit_set_palette(fx_ui *ui, const fx_ui_palette *palette);
/* The palette glided to over `seconds`, colour by colour. */
FX_UI_API void fx_ui_kit_blend_palette(fx_ui *ui, const fx_ui_palette *palette, float seconds);
FX_UI_API const fx_ui_palette *fx_ui_kit_palette(const fx_ui *ui);
FX_UI_API void fx_ui_kit_set_ink(fx_ui *ui, uint8_t ink, fx_ui_color color);
FX_UI_API fx_ui_color fx_ui_kit_ink(const fx_ui *ui, uint8_t ink);
/* Kept within what the controls are laid out for. */
FX_UI_API void fx_ui_kit_set_metrics(fx_ui *ui, fx_ui_metrics metrics);
FX_UI_API fx_ui_metrics fx_ui_kit_metrics(const fx_ui *ui);
FX_UI_API const fx_ui_sizes *fx_ui_kit_sizes(const fx_ui *ui);
FX_UI_API void fx_ui_kit_set_fonts(fx_ui *ui, uint16_t strong, uint16_t icons);
/* A look's recipe, a built-in one replaced or one of the program's own. */
FX_UI_API void fx_ui_kit_set_recipe(fx_ui *ui, uint8_t look, const fx_ui_recipe *recipe);
FX_UI_API fx_ui_recipe fx_ui_kit_recipe(const fx_ui *ui, uint8_t look);
/* Every look as it was built. */
FX_UI_API void fx_ui_kit_reset_recipes(fx_ui *ui);
FX_UI_API fx_ui_dressing fx_ui_kit_surface(const fx_ui *ui, uint8_t look, uint8_t state);

/* Called on every declaration a look dresses, to change it further: a glow
 * under the pointer, a theme's own corners. Null for none. */
typedef void (*fx_ui_dress_fn)(void *context, uint8_t look, uint8_t state, fx_ui_declaration *declaration);
FX_UI_API void fx_ui_kit_set_dress_hook(fx_ui *ui, fx_ui_dress_fn hook, void *context);

/* A theme's text applied over what is in effect, a line at a time:
 *
 *   accent = #3273EB              an ink, by name
 *   base.panel = #1D1F25          a base colour: the palette derived afresh
 *   palette = light               a preset, as the start of what follows
 *   metrics = compact             and the sizes
 *   metrics.font_size = 14        or one of them
 *   look.button.fill.hover = accent~text:0.12@0.9
 *   look.button.corners = large   sides, corners, elevation, moves, edge_width
 *
 * A tone is an ink, then ~ink:by to take it toward another, then @alpha; or
 * a #hex, kept in a user slot of its own. Blank lines and # comments are
 * skipped. FX_UI_OK, or the count of lines that could not be read; the first
 * of them said in `problem` when it is not null. */
FX_UI_API int fx_ui_kit_apply_theme(fx_ui *ui, fx_ui_str text, char *problem, size_t capacity);
/* The palette and metrics in effect as a theme's text that reads back to
 * them: the bytes it needs, written up to `capacity`. */
FX_UI_API size_t fx_ui_kit_write_theme(const fx_ui *ui, char *out, size_t capacity);

/* `declaration` dressed as `look` in `state`: its fill, edge, corners and
 * shadow, and its motion by its id. What it says of its size, place and what
 * it holds stays its own. */
FX_UI_API fx_ui_declaration fx_ui_dress(fx_ui *ui, fx_ui_declaration declaration, uint8_t look, uint8_t state);
FX_UI_API fx_ui_color fx_ui_look_text(const fx_ui *ui, uint8_t look, uint8_t state);

/* What lies over what, low first. */
enum {
    FX_UI_LAYER_OVER_PANEL = 5, FX_UI_LAYER_MENU = 10, FX_UI_LAYER_POPUP = 15, FX_UI_LAYER_CONTEXT_MENU = 16, FX_UI_LAYER_DIALOG = 20,
    FX_UI_LAYER_DROP = 25, FX_UI_LAYER_DRAGGED = 30, FX_UI_LAYER_IN_DIALOG = 40, FX_UI_LAYER_TOAST = 50,
};

/* ---- Motion --------------------------------------------------------------- */

enum { FX_UI_MOTION_HOVER = 0, FX_UI_MOTION_SELECT, FX_UI_MOTION_REVEAL, FX_UI_MOTION_TURN, FX_UI_MOTION_SLIDE, FX_UI_MOTION_FOLD, FX_UI_MOTION_HAND_OVER, FX_UI_MOTIONS };
enum { FX_UI_CURVE_LINEAR = 0, FX_UI_CURVE_EASE_OUT, FX_UI_CURVE_EASE_IN_OUT, FX_UI_CURVE_EASE_IN, FX_UI_CURVE_BACK_OUT };
typedef struct fx_ui_motion { float seconds; uint8_t curve; } fx_ui_motion;
FX_UI_API void fx_ui_kit_set_motion(fx_ui *ui, uint8_t kind, fx_ui_motion motion);
/* How much the interface moves: one, half as long at a half, not at all at
 * nought. */
FX_UI_API void fx_ui_kit_set_pace(fx_ui *ui, float pace);
FX_UI_API float fx_ui_ease(uint8_t curve, float t);

/* How far along `name`'s motion of `kind` is on its way to `target`, eased;
 * one seen for the first time is there already. It moves once a frame, by
 * the time fx_ui_tick gave; one not asked for in a frame is forgotten. */
FX_UI_API float fx_ui_toward(fx_ui *ui, fx_ui_str name, uint8_t kind, float target);
/* As toward one, but one seen for the first time starts from nought. */
FX_UI_API float fx_ui_reveal(fx_ui *ui, fx_ui_str name, uint8_t kind);
/* Played again from nought, after `wait` seconds still. */
FX_UI_API void fx_ui_replay(fx_ui *ui, fx_ui_str name, uint8_t kind, float wait);
/* A box on its way to `target`, from where it was when the target changed. */
FX_UI_API fx_ui_box fx_ui_follow(fx_ui *ui, fx_ui_str name, uint8_t kind, fx_ui_box target);
/* Whether anything moved last frame: keep the frames coming. */
FX_UI_API bool fx_ui_animating(const fx_ui *ui);

/* ---- Keys the controls read ----------------------------------------------- */

/* Ctrl (Cmd) held: a number dragged in whole steps. */
FX_UI_API void fx_ui_set_control(fx_ui *ui, bool held);
/* Escape pressed this frame: a field stops being typed in, a list or a
 * dialog closes. Forgotten at fx_ui_end. */
FX_UI_API void fx_ui_press_escape(fx_ui *ui);
FX_UI_API bool fx_ui_escape_pressed(const fx_ui *ui);

/* ---- Icons ---------------------------------------------------------------- */

/* The kit's own icons, drawn of shapes until a glyph of the icon font is
 * given for one; numbers past them are the program's, glyphs only, up to
 * FX_UI_MAX_ICONS. */
#define FX_UI_MAX_ICONS 256
enum {
    FX_UI_ICON_NONE = 0, FX_UI_ICON_CHECK, FX_UI_ICON_CHEVRON_DOWN, FX_UI_ICON_CHEVRON_RIGHT, FX_UI_ICON_CHEVRON_UP,
    FX_UI_ICON_CHEVRON_LEFT, FX_UI_ICON_CLOSE, FX_UI_ICON_PLUS, FX_UI_ICON_MINUS, FX_UI_ICON_SEARCH, FX_UI_ICON_INFO,
    FX_UI_ICON_WARNING, FX_UI_ICON_ERROR, FX_UI_ICON_DOT, FX_UI_ICON_MENU, FX_UI_ICON_MORE, FX_UI_ICONS,
};
FX_UI_API void fx_ui_kit_set_icon(fx_ui *ui, uint16_t icon, fx_ui_str glyph);
FX_UI_API void fx_ui_icon(fx_ui *ui, uint16_t icon, float size, fx_ui_color tint);

/* ---- Text and marks ------------------------------------------------------- */

enum { FX_UI_TONE_PLAIN = 0, FX_UI_TONE_GOOD, FX_UI_TONE_WARNING, FX_UI_TONE_BAD };
FX_UI_API fx_ui_color fx_ui_tone_color(const fx_ui *ui, uint8_t tone);

/* A line of quiet words, for a panel with nothing to show. */
FX_UI_API void fx_ui_note(fx_ui *ui, fx_ui_str words);
/* A line saying how things stand, in its tone's colour. */
FX_UI_API void fx_ui_message(fx_ui *ui, fx_ui_str words, uint8_t tone);
/* Small spaced capitals, quiet. */
FX_UI_API void fx_ui_heading(fx_ui *ui, fx_ui_str words);
/* A word or two on a plate of its own colour. */
FX_UI_API void fx_ui_chip(fx_ui *ui, fx_ui_str words, fx_ui_color background, fx_ui_color color);
/* A count or a word at the end of a row: in the accent colour, or quiet on a
 * chip. */
FX_UI_API void fx_ui_badge(fx_ui *ui, fx_ui_str words, bool accent);
/* Keys that do something, as a keyboard's caps: "Ctrl+S". */
FX_UI_API void fx_ui_keys(fx_ui *ui, fx_ui_str keys);
/* A round mark `side` across: over its parent with `floating`, or in the row. */
FX_UI_API void fx_ui_dot(fx_ui *ui, float side, fx_ui_color color, const fx_ui_floating *floating);
/* A chevron pointing at a branch shut and down when open, turning between. */
FX_UI_API void fx_ui_fold(fx_ui *ui, fx_ui_str name, bool open, float size, fx_ui_color tint);
/* A bar `fraction` of the way along; below nought, one that never ends. */
FX_UI_API void fx_ui_progress(fx_ui *ui, fx_ui_str id, float fraction);
/* A ring of dots going round: something is being done. */
FX_UI_API void fx_ui_spinner(fx_ui *ui, float side, fx_ui_color color);
/* A thin line between groups: across a list, or up through a bar. */
FX_UI_API void fx_ui_separator(fx_ui *ui);
FX_UI_API void fx_ui_bar_divider(fx_ui *ui);
FX_UI_API void fx_ui_groove(fx_ui *ui);
/* What needs saying before going on, on a plate of its tone's colour. */
FX_UI_API void fx_ui_callout(fx_ui *ui, fx_ui_str words, uint8_t tone);
/* A few facts as a table: a label, then the fact. */
FX_UI_API void fx_ui_facts(fx_ui *ui, fx_ui_str id, const fx_ui_str (*rows)[2], size_t count, float label_width);
/* A file's path: its name, its extension quieter, its folder quieter still. */
FX_UI_API void fx_ui_path_text(fx_ui *ui, fx_ui_str path, const fx_ui_text_style *style);
/* What a panel with nothing in it shows: its icon large and faint, a line
 * saying what is missing, a quieter one saying how to get some. */
FX_UI_API void fx_ui_empty_state(fx_ui *ui, uint16_t icon, fx_ui_str title, fx_ui_str hint);
/* Words in a box by what the pointer is over, declared inside it. */
FX_UI_API void fx_ui_tooltip(fx_ui *ui, fx_ui_str words);
/* Lines down through a tree's levels, in the room a row `depth` deep leaves. */
FX_UI_API void fx_ui_indent_guides(fx_ui *ui, uint32_t depth, float from, float step, float line_at);
/* How long ago, as a person says it ("5 minutes ago"), or the date. */
FX_UI_API size_t fx_ui_ago(char out[32], int64_t then, int64_t now);
/* A number as a field shows it: whole, or at most `places` places with the
 * zeros after them left off. */
FX_UI_API size_t fx_ui_number_text(char out[48], double value, bool whole, uint8_t places);

/* ---- Buttons and switches ------------------------------------------------- */

typedef struct fx_ui_button_options {
    /* One that cannot be pressed is drawn dim, and says false. */
    bool disabled;
    /* What Enter would do: in the accent colour. Danger: what is not lightly
     * done. */
    bool primary, danger;
    uint16_t icon;
    fx_ui_sizing width;
    uint8_t look;
    /* Said in a box under the pointer. */
    fx_ui_str tip;
} fx_ui_button_options;
/* True on the frame it is clicked. */
FX_UI_API bool fx_ui_button(fx_ui *ui, fx_ui_str id, fx_ui_str label, const fx_ui_button_options *options);
/* An icon alone, lit when `on`. */
FX_UI_API bool fx_ui_icon_button(fx_ui *ui, fx_ui_str id, uint16_t icon, bool on, const fx_ui_button_options *options);
/* A compact button of a strip, lit while it is the one in hand. */
FX_UI_API bool fx_ui_strip_button(fx_ui *ui, fx_ui_str id, fx_ui_str label, bool on, uint16_t icon, fx_ui_str keys);
/* An address: words in the accent colour over a line, the address in a
 * tooltip. True on the frame it is clicked. */
FX_UI_API bool fx_ui_link(fx_ui *ui, fx_ui_str id, fx_ui_str words, fx_ui_str url);

/* Each says whether it changed the value. */
FX_UI_API bool fx_ui_checkbox(fx_ui *ui, fx_ui_str id, bool *on, fx_ui_str word);
/* The box alone, for a row pressed as a whole. */
FX_UI_API void fx_ui_tick_box(fx_ui *ui, bool on);
/* One of a few: `*chosen` becomes `value` when it is clicked. */
FX_UI_API bool fx_ui_radio(fx_ui *ui, fx_ui_str id, uint32_t *chosen, uint32_t value, fx_ui_str word, bool disabled);
/* A switch: its knob slides across and its track takes the accent. */
FX_UI_API bool fx_ui_toggle(fx_ui *ui, fx_ui_str id, bool *on, fx_ui_str word);

/* ---- Fields --------------------------------------------------------------- */

typedef struct fx_ui_text_field_options {
    fx_ui_str placeholder;
    bool multiline, password;
    /* A dialog's: bigger, with more room round what is typed. */
    bool roomy;
    /* Tab is the field's own. */
    bool keeps_tab;
    /* Edged in the colour of what is wrong. */
    bool bad;
    float least_width;
    size_t max_length;
} fx_ui_text_field_options;
/* What is typed is fx_ui_text_value_of(id). */
FX_UI_API void fx_ui_text_field(fx_ui *ui, fx_ui_str id, const fx_ui_text_field_options *options);
/* A field with a magnifier before what is typed and a cross that empties it. */
FX_UI_API void fx_ui_search_field(fx_ui *ui, fx_ui_str id, fx_ui_str placeholder, float least_width);
/* A field renaming something in place. On the frame `*first` is set it takes
 * `name` and the keys, all of it picked; after that it is true once Enter or
 * a press elsewhere ends it, `*submitted` saying which. */
FX_UI_API bool fx_ui_rename_field(fx_ui *ui, fx_ui_str id, bool *first, fx_ui_str name, fx_ui_str *typed, bool *submitted);

typedef struct fx_ui_number_options {
    /* The letter in the box at the left, dragged to change it: an axis's, or
     * f for a number with a point and i for a whole one. */
    fx_ui_str letter;
    /* Its colour: an ink, or the kind's own. */
    uint8_t tint;
    bool whole;
    /* Kept in radians, shown in degrees. */
    bool angle;
    bool has_range;
    double min, max, step;
    /* How much a unit dragged moves it; nought is worked out from it. */
    double speed;
    uint8_t places;
    fx_ui_str unit;
    bool read_only;
} fx_ui_number_options;
/* A number in a well: its letter's box dragged across (a tenth as fast with
 * Shift, whole with Ctrl), the number clicked to type one, and with a range a
 * slider between them. */
FX_UI_API bool fx_ui_number(fx_ui *ui, fx_ui_str id, double *value, const fx_ui_number_options *options);
/* Two to four numbers side by side, lettered and coloured by axis. */
FX_UI_API bool fx_ui_vector(fx_ui *ui, fx_ui_str id, float *values, uint32_t count, const fx_ui_number_options *options);

typedef struct fx_ui_slider_options {
    double step;
    bool whole, show_value, vertical;
    uint8_t places;
    float length;
} fx_ui_slider_options;
/* A line the value fills and a handle pressed or dragged along it. */
FX_UI_API bool fx_ui_slider(fx_ui *ui, fx_ui_str id, double *value, double min, double max, const fx_ui_slider_options *options);

/* A swatch of the colour that opens a picker under it. */
FX_UI_API bool fx_ui_color_field(fx_ui *ui, fx_ui_str id, fx_ui_color *color, bool alpha);

/* ---- Lists that open ------------------------------------------------------ */

/* A button showing a choice, marked as one a list opens from. True on the
 * frame it is pressed. Left open, for a list to hang from: the caller closes
 * it. */
FX_UI_API bool fx_ui_dropdown(fx_ui *ui, fx_ui_str id, fx_ui_str shown, bool dim, bool open, fx_ui_sizing width);

typedef struct fx_ui_combo_options {
    /* A field over the list that filters it, by every word typed. */
    bool search;
    fx_ui_str placeholder;
    fx_ui_sizing width;
    float max_height;
} fx_ui_combo_options;
/* A dropdown and its list, kept open between frames by the kit: `*chosen`
 * becomes the item picked. */
FX_UI_API bool fx_ui_combo(fx_ui *ui, fx_ui_str id, uint32_t *chosen, const fx_ui_str *items, uint32_t count, const fx_ui_combo_options *options);

typedef struct fx_ui_popup_options {
    fx_ui_sizing width;
    /* Past this it scrolls; nought is as tall as what it holds. */
    float max_height;
    bool above, from_left;
    int16_t z_index;
    /* Hung from this element rather than from its parent. */
    fx_ui_str to;
} fx_ui_popup_options;
/* A box over everything, hanging from what it is declared in. The caller
 * fills it and closes it. */
FX_UI_API void fx_ui_popup(fx_ui *ui, fx_ui_str id, const fx_ui_popup_options *options);
/* A menu opened where the right button was pressed (`x`, `y` in pixels),
 * kept on the window. The caller fills it and closes it. */
FX_UI_API void fx_ui_context_menu(fx_ui *ui, fx_ui_str id, float x, float y, float width);
/* Where a menu `width` by `height` pixels opened at a point goes, in the
 * interface's units: below and right, or above and left where it would not
 * fit. */
FX_UI_API fx_math_vec2 fx_ui_menu_place(const fx_ui *ui, float x, float y, float width, float height);

typedef struct fx_ui_entry_options {
    fx_ui_str keys;
    bool disabled, danger;
    /* One that is on or off shows a box. */
    bool checkable, checked;
    uint16_t icon;
    /* Room for an icon even where it has none, so that labels line up. */
    bool icon_room;
} fx_ui_entry_options;
/* A line of a popup's list. True on the frame it is clicked. */
FX_UI_API bool fx_ui_entry(fx_ui *ui, fx_ui_str id, fx_ui_str label, const fx_ui_entry_options *options);
/* A line that opens another list beside it as the pointer comes on it. True
 * while open, with the list open for `fx_ui_entry` lines and
 * fx_ui_submenu_end. */
FX_UI_API bool fx_ui_submenu(fx_ui *ui, fx_ui_str id, fx_ui_str list_id, fx_ui_str label, int16_t z_index);
FX_UI_API void fx_ui_submenu_end(fx_ui *ui);

/* ---- Dialogs, cards and bars ---------------------------------------------- */

typedef struct fx_ui_dialog_options {
    float width;
    uint16_t icon;
    /* A picture in the icon's place, by its texture's number plus one. */
    uint32_t picture;
    uint8_t tone;
    fx_ui_str about, badge;
    /* How many dialogs are under it. */
    uint32_t depth;
    bool closable;
} fx_ui_dialog_options;
/* A box in the middle of the window over a veil that takes the clicks, its
 * head at the top. The caller fills it, its buttons in fx_ui_dialog_foot,
 * and ends it with fx_ui_dialog_end. Whether its cross was pressed, or
 * Escape. */
FX_UI_API bool fx_ui_dialog(fx_ui *ui, fx_ui_str id, fx_ui_str title, const fx_ui_dialog_options *options);
FX_UI_API void fx_ui_dialog_foot(fx_ui *ui, fx_ui_str id);
FX_UI_API void fx_ui_dialog_end(fx_ui *ui);

/* A card, its title at the head; fx_ui_card_end closes it, with a note
 * under a line when there is one. */
FX_UI_API void fx_ui_card(fx_ui *ui, fx_ui_str id, fx_ui_str title);
FX_UI_API void fx_ui_card_end(fx_ui *ui, fx_ui_str note);
/* A heading of a part of a panel: small capitals and a line on to the right. */
FX_UI_API void fx_ui_section_head(fx_ui *ui, fx_ui_str id, fx_ui_str words);
/* A heading of a side list's group, in the accent colour. */
FX_UI_API void fx_ui_nav_heading(fx_ui *ui, fx_ui_str words);
/* The head of a part of a side list, a count at the end. */
FX_UI_API void fx_ui_list_head(fx_ui *ui, fx_ui_str words, fx_ui_str count);
/* A side list's line: an icon, its label, a badge. True when clicked. */
FX_UI_API bool fx_ui_nav_row(fx_ui *ui, fx_ui_str id, fx_ui_str label, uint16_t icon, bool on, fx_ui_str badge, bool accent_badge);
/* An icon on a plate washed in its tone's colour, or a plain plate. */
FX_UI_API void fx_ui_icon_tile(fx_ui *ui, uint16_t icon, float side, uint8_t tone);
FX_UI_API void fx_ui_icon_plate(fx_ui *ui, uint16_t icon, float side, fx_ui_color tint);
/* A plate washed in `tint`, for the caller to fill and close. */
FX_UI_API void fx_ui_washed_plate(fx_ui *ui, float side, fx_ui_color tint);

typedef struct fx_ui_toolbar_options {
    fx_ui_str id;
    bool has_padding;
    fx_ui_padding padding;
    uint16_t gap;
    uint8_t background;
    bool line_above;
    float least_height;
} fx_ui_toolbar_options;
/* A row of controls going on in another row where it has no room. Each of
 * these is filled and closed by the caller. */
FX_UI_API void fx_ui_toolbar(fx_ui *ui, const fx_ui_toolbar_options *options);
/* The bar across a panel's top, a line under it. */
FX_UI_API void fx_ui_panel_bar(fx_ui *ui, fx_ui_str id);
/* The bar along a panel's foot. */
FX_UI_API void fx_ui_footer(fx_ui *ui, fx_ui_str id);
/* A few choices side by side in one well, each a strip button. */
FX_UI_API void fx_ui_segmented(fx_ui *ui, fx_ui_str id);
/* Tools floating over a view, in a row or a column. */
FX_UI_API void fx_ui_tool_strip(fx_ui *ui, fx_ui_str id, float room, const fx_ui_floating *floating);
FX_UI_API void fx_ui_tool_column(fx_ui *ui, fx_ui_str id, const fx_ui_floating *floating);
/* A thing the status line says, a button when it has an id. */
FX_UI_API bool fx_ui_status_item(fx_ui *ui, fx_ui_str id, fx_ui_str words, uint16_t icon, const fx_ui_color *color, fx_ui_str tip);

typedef struct fx_ui_scroll_area_options {
    /* What it is drawn as: DEFAULT is sunk, NONE (FX_UI_LOOK_MAX) nothing. */
    uint8_t look;
    fx_ui_padding padding;
    uint16_t gap;
    bool drag, across;
    fx_ui_sizing width, height;
} fx_ui_scroll_area_options;
/* A box that scrolls. The caller fills it and closes it. */
FX_UI_API void fx_ui_scroll_area(fx_ui *ui, fx_ui_str id, const fx_ui_scroll_area_options *options);
/* Row `index`'s look in a list: every other on a faint stripe. */
FX_UI_API uint8_t fx_ui_stripe(size_t index);

/* What a fold holds, as far open as its motion has come: true while any of
 * it shows, open for the caller and fx_ui_fold_body_end. */
FX_UI_API bool fx_ui_fold_body(fx_ui *ui, fx_ui_str id, bool open);
FX_UI_API void fx_ui_fold_body_end(fx_ui *ui);
/* A bar that folds what is under it: true while open, with the body open for
 * the caller and fx_ui_fold_body_end. */
FX_UI_API bool fx_ui_collapsing(fx_ui *ui, fx_ui_str id, fx_ui_str title, bool *open);

/* Where what is dragged would go: `box` in pixels, gliding as it moves. */
enum { FX_UI_DROP_BETWEEN = 0, FX_UI_DROP_INTO };
FX_UI_API void fx_ui_drop_preview(fx_ui *ui, fx_ui_str id, fx_ui_box box, uint8_t how);

/* A path's folders, a chevron between, each but the last a button: how long
 * the path is up to the one pressed, or SIZE_MAX. */
FX_UI_API size_t fx_ui_breadcrumbs(fx_ui *ui, fx_ui_str prefix, fx_ui_str path, fx_ui_str scheme);

/* ---- Tabs, trees, tables -------------------------------------------------- */

/* A row of tabs, an accent line gliding under the one chosen. */
FX_UI_API void fx_ui_tab_bar(fx_ui *ui, fx_ui_str id);
enum { FX_UI_TAB_NONE = 0, FX_UI_TAB_CLICKED, FX_UI_TAB_CLOSED };
FX_UI_API uint8_t fx_ui_tab(fx_ui *ui, fx_ui_str id, fx_ui_str label, bool selected, bool closable);
FX_UI_API void fx_ui_tab_bar_end(fx_ui *ui);
/* The bar and its tabs at once: `*selected` becomes the one clicked. */
FX_UI_API bool fx_ui_tabs(fx_ui *ui, fx_ui_str id, uint32_t *selected, const fx_ui_str *labels, uint32_t count);

typedef struct fx_ui_tree_options {
    uint32_t depth;
    bool has_children, selected;
    uint16_t icon;
    fx_ui_color icon_color;
    /* Lines down through the levels. */
    bool guides;
} fx_ui_tree_options;
enum { FX_UI_NODE_CLICKED = 1, FX_UI_NODE_TOGGLED = 2, FX_UI_NODE_DOUBLE = 4 };
/* A row of a tree: its fold flips `*open`. What happened to it, as flags. */
FX_UI_API uint8_t fx_ui_tree_node(fx_ui *ui, fx_ui_str id, fx_ui_str label, bool *open, const fx_ui_tree_options *options);

/* A table's column; the table holds them until fx_ui_table_end. */
typedef struct fx_ui_column { fx_ui_str title; float width; bool sortable, grow; } fx_ui_column;
typedef struct fx_ui_sort { uint32_t column; bool descending, sorted; } fx_ui_sort;
/* A table: a head of columns, pressed to sort and dragged at their edges to
 * size them, then rows of cells. Whether the sort changed. */
FX_UI_API bool fx_ui_table(fx_ui *ui, fx_ui_str id, const fx_ui_column *columns, uint32_t count, fx_ui_sort *sort);
/* A row, striped; true on the frame it is clicked. Cells follow it in order. */
FX_UI_API bool fx_ui_table_row(fx_ui *ui, uint32_t index, bool selected);
FX_UI_API void fx_ui_table_cell(fx_ui *ui);
FX_UI_API void fx_ui_table_cell_end(fx_ui *ui);
FX_UI_API void fx_ui_table_row_end(fx_ui *ui);
FX_UI_API void fx_ui_table_end(fx_ui *ui);
/* A cell of words alone. */
FX_UI_API void fx_ui_table_text(fx_ui *ui, fx_ui_str words);

/* A list of `count` rows `row_height` tall of which only those in sight are
 * declared: the range, `first` up to `end`, for the caller to declare in it
 * before fx_ui_virtual_list_end. */
FX_UI_API void fx_ui_virtual_list(fx_ui *ui, fx_ui_str id, uint32_t count, float row_height, uint32_t *first, uint32_t *end);
FX_UI_API void fx_ui_virtual_list_end(fx_ui *ui);

/* A handle between two panes, dragged to change `*size` (the first pane's,
 * between `min` and `max`): across between panes side by side, or down. */
FX_UI_API bool fx_ui_splitter(fx_ui *ui, fx_ui_str id, float *size, float min, float max, bool vertical);

/* A row of a property grid: its label in a column of its own, then the
 * value, which the caller declares before fx_ui_property_end. `changed`
 * marks one that differs from its default. */
FX_UI_API void fx_ui_property(fx_ui *ui, fx_ui_str label, bool changed, fx_ui_str tip);
FX_UI_API void fx_ui_property_end(fx_ui *ui);

/* ---- Toasts --------------------------------------------------------------- */

/* A note in the window's corner for `seconds` (nought is four), copied. */
FX_UI_API void fx_ui_toast(fx_ui *ui, fx_ui_str words, uint8_t tone, float seconds);
/* The notes standing, declared where the frame wants them: last. */
FX_UI_API void fx_ui_toasts(fx_ui *ui);

#ifdef __cplusplus
}
#endif

#endif
