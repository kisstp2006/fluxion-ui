/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* The kit: its theme read and written, its numbers and times said, and its
 * controls pressed, dragged and typed into with a pointer of the test's. */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fluxion_ui_kit.h"

static int failures;
#define CHECK(c)                                                                                                        \
    do {                                                                                                                \
        if (!(c)) printf("%s:%d: %s\n", __FILE__, __LINE__, #c), failures++;                                           \
    } while (0)
#define S(x) FX_UI_STR(x)

static fx_ui *ui;
static void (*scene)(void);
/* How many texts the last frame drew. */
static size_t texts;

/* A frame with the pointer at (x, y), held or not. */
static int frame(float x, float y, bool down) {
    fx_ui_tick(ui, 1.0f / 60);
    fx_ui_set_pointer(ui, x, y, down);
    fx_ui_begin(ui, FX_UI_SURFACE(800, 600));
    scene();
    fx_ui_toasts(ui);
    const fx_ui_command *commands;
    size_t count;
    int status = fx_ui_end(ui, &commands, &count);
    texts = 0;
    for (size_t i = 0; i < count; i++) texts += commands[i].kind == FX_UI_COMMAND_TEXT;
    return status;
}

static fx_ui_box box(const char *name) {
    fx_ui_box b = { 0 };
    CHECK(fx_ui_box_of(ui, (fx_ui_str){ name, strlen(name) }, &b));
    return b;
}

/* A press and a release on the middle of `name`, as last laid out. */
static void click(const char *name) {
    fx_ui_box b = box(name);
    float x = b.x + b.width / 2, y = b.y + b.height / 2;
    frame(x, y, false);
    frame(x, y, true);
    frame(x, y, false);
    frame(-100, -100, false);
}

static bool same(fx_ui_color a, fx_ui_color b) {
    float d = (a.r - b.r) * (a.r - b.r) + (a.g - b.g) * (a.g - b.g) + (a.b - b.b) * (a.b - b.b) + (a.a - b.a) * (a.a - b.a);
    return d < 1e-5f;
}

/* As written in hex, to within half of one of its 255 steps. */
static bool within_a_step(fx_ui_color a, fx_ui_color b) {
    const float step = 0.5f / 255 + 1e-6f;
    return fabsf(a.r - b.r) <= step && fabsf(a.g - b.g) <= step && fabsf(a.b - b.b) <= step && fabsf(a.a - b.a) <= step;
}

/* ---- The theme ------------------------------------------------------------ */

static void themes(void) {
    CHECK(same(fx_ui_kit_ink(ui, FX_UI_INK_ACCENT), fx_ui_hex(0x3273EB)));
    CHECK(fx_ui_ink_named(S("dim_text")) == FX_UI_INK_DIM_TEXT && fx_ui_ink_named(S("user3")) == FX_UI_INK_USER0 + 3);
    CHECK(fx_ui_ink_named(S("nothing")) == FX_UI_INK_NONE);
    CHECK(strcmp(fx_ui_ink_name(FX_UI_INK_DIM_TEXT), "dim_text") == 0);

    /* A theme written reads back to the same palette and sizes. */
    fx_ui_palette light = fx_ui_palette_preset(FX_UI_PALETTE_LIGHT);
    fx_ui_kit_set_palette(ui, &light);
    fx_ui_kit_set_metrics(ui, fx_ui_metrics_preset(FX_UI_METRICS_ROOMY));
    static char text[8192];
    size_t len = fx_ui_kit_write_theme(ui, text, sizeof text);
    CHECK(len > 100 && len < sizeof text);
    fx_ui *other = fx_ui_create();
    char problem[256];
    CHECK(fx_ui_kit_apply_theme(other, (fx_ui_str){ text, len }, problem, sizeof problem) == 0);
    for (int i = FX_UI_INK_WINDOW; i < FX_UI_INK_COUNT; i++)
        if (!within_a_step(fx_ui_kit_ink(other, (uint8_t)i), light.ink[i])) printf("ink %s read back differently\n", fx_ui_ink_name((uint8_t)i)), failures++;
    CHECK(fx_ui_kit_metrics(other).font_size == 14 && fx_ui_kit_sizes(other)->field_height == 28);

    /* Lines it cannot read are counted, the first said; the rest still take. */
    int bad = fx_ui_kit_apply_theme(other, S("# a theme\naccent = #FF0000\nnonsense = 3\nlook.button.fill.hover = accent~text:0.5@0.5\n"
                                             "look.button.corners = pill\nlook.button.edge = #00FF00\nmetrics.font_size = 99\nlook.nothing.fill = text\n"),
                                    problem, sizeof problem);
    CHECK(bad == 2);
    CHECK(strcmp(problem, "line 3: nonsense = 3") == 0);
    CHECK(same(fx_ui_kit_ink(other, FX_UI_INK_ACCENT), fx_ui_hex(0xFF0000)));
    fx_ui_recipe button = fx_ui_kit_recipe(other, FX_UI_LOOK_BUTTON);
    CHECK(button.fill[FX_UI_STATE_HOVER].ink == FX_UI_INK_ACCENT && button.fill[FX_UI_STATE_HOVER].toward == FX_UI_INK_TEXT);
    CHECK(button.fill[FX_UI_STATE_HOVER].by == 0.5f && button.fill[FX_UI_STATE_HOVER].alpha == 0.5f);
    CHECK(button.corners == FX_UI_CORNERS_PILL);
    /* A colour of its own goes into a user ink. */
    CHECK(button.edge[0].ink >= FX_UI_INK_USER0 && same(fx_ui_kit_ink(other, button.edge[0].ink), fx_ui_hex(0x00FF00)));
    /* Kept to what the controls are laid out for. */
    CHECK(fx_ui_kit_metrics(other).font_size == 24);
    fx_ui_dressing hover = fx_ui_kit_surface(other, FX_UI_LOOK_BUTTON, FX_UI_STATE_HOVER);
    fx_ui_color want = fx_ui_lerp(fx_ui_hex(0xFF0000), fx_ui_kit_ink(other, FX_UI_INK_TEXT), 0.5f);
    want.a *= 0.5f;
    CHECK(same(hover.fill, want));
    fx_ui_kit_reset_recipes(other);
    CHECK(fx_ui_kit_recipe(other, FX_UI_LOOK_BUTTON).corners == FX_UI_CORNERS_SMALL);
    fx_ui_destroy(other);

    /* Every look can be read on in every state but out of use. */
    fx_ui_palette dark = fx_ui_palette_preset(FX_UI_PALETTE_DARK);
    fx_ui_kit_set_palette(ui, &dark);
    fx_ui_kit_set_metrics(ui, fx_ui_metrics_preset(FX_UI_METRICS_STANDARD));
    for (uint8_t look = 1; look < FX_UI_LOOK_COUNT; look++)
        for (uint8_t state = 0; state < FX_UI_STATES; state++)
            if (state != FX_UI_STATE_DISABLED) CHECK(fx_ui_look_text(ui, look, state).a > 0.5f);
    CHECK(fx_ui_state_of(true, true, false, true, false) == FX_UI_STATE_SELECTED);
    CHECK(fx_ui_state_of(false, true, true, false, false) == FX_UI_STATE_DISABLED);
}

static void words(void) {
    char out[48];
    struct { double v; bool whole; uint8_t places; const char *want; } numbers[] = {
        { 1.5, false, 0, "1.5" }, { 2, false, 0, "2" }, { -0.0001, false, 0, "0" }, { 1234.5678, false, 0, "1234.568" },
        { 2.6, true, 0, "3" }, { -3.25, false, 0, "-3.25" }, { 0.05, false, 1, "0.1" }, { 1e30, false, 0, "9000000000000000000" },
    };
    for (size_t i = 0; i < sizeof numbers / sizeof *numbers; i++) {
        fx_ui_number_text(out, numbers[i].v, numbers[i].whole, numbers[i].places);
        if (strcmp(out, numbers[i].want)) printf("number %g said %s\n", numbers[i].v, out), failures++;
    }
    char when[32];
    fx_ui_ago(when, 1000, 1030);
    CHECK(strcmp(when, "just now") == 0);
    fx_ui_ago(when, 1000, 1000 + 5 * 60);
    CHECK(strcmp(when, "5 minutes ago") == 0);
    fx_ui_ago(when, 1000, 1000 + 30 * 3600);
    CHECK(strcmp(when, "yesterday") == 0);
    fx_ui_ago(when, 951782400, 951782400 + 30 * 86400);
    CHECK(strcmp(when, "2000-02-29") == 0);
}

/* ---- Controls ------------------------------------------------------------- */

static bool ticked, switched;
static double amount = 5, ranged = 2;
static uint32_t chosen = 0, tab = 0;
static bool branch;
static float pane = 200;
static fx_ui_sort sorted;
static bool closed, collapsed = true;
static fx_ui_color picked = { 1, 0, 0, 1 };

static void controls(void) {
    fx_ui_open(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_GROW });
    fx_ui_open(ui, &(fx_ui_declaration){ .width = FX_UI_FIXED(pane), .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM, .gap = 4 });
    fx_ui_checkbox(ui, S("tick"), &ticked, S("Tick"));
    fx_ui_toggle(ui, S("switch"), &switched, S("Switch"));
    fx_ui_number(ui, S("amount"), &amount, NULL);
    fx_ui_number(ui, S("ranged"), &ranged, &(fx_ui_number_options){ .has_range = true, .min = 0, .max = 10, .step = 1 });
    static const fx_ui_str items[] = { FX_UI_STR_INIT("one"), FX_UI_STR_INIT("two"), FX_UI_STR_INIT("three") };
    fx_ui_combo(ui, S("combo"), &chosen, items, 3, NULL);
    fx_ui_tree_node(ui, S("node"), S("Branch"), &branch, &(fx_ui_tree_options){ .has_children = true });
    fx_ui_color_field(ui, S("colour"), &picked, true);
    fx_ui_close(ui);
    fx_ui_splitter(ui, S("split"), &pane, 100, 400, false);
    fx_ui_open(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM });
    static const fx_ui_str labels[] = { FX_UI_STR_INIT("First"), FX_UI_STR_INIT("Second") };
    fx_ui_tabs(ui, S("tabs"), &tab, labels, 2);
    static const fx_ui_column columns[] = { { FX_UI_STR_INIT("Name"), 120, true, false }, { FX_UI_STR_INIT("Size"), 0, true, true } };
    fx_ui_table(ui, S("table"), columns, 2, &sorted);
    for (uint32_t r = 0; r < 3; r++) {
        fx_ui_table_row(ui, r, r == 1);
        fx_ui_table_text(ui, S("file"));
        fx_ui_table_text(ui, S("1 KB"));
        fx_ui_table_row_end(ui);
    }
    fx_ui_table_end(ui);
    if (fx_ui_collapsing(ui, S("more"), S("More"), &collapsed)) {
        fx_ui_note(ui, S("inside"));
        fx_ui_fold_body_end(ui);
    }
    fx_ui_close(ui);
    fx_ui_close(ui);
}

/* Two rows whose names, paths as a rule, are the same for longer than a name is that the kit makes itself. */
#define FOLDER "C:/a/folder/that/is/deep/enough/for/its/name/to/be/longer/than/any/that/the/kit/would/ever/make/up/by/itself/"
static bool upper, lower;

static void long_names(void) {
    fx_ui_open(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM });
    fx_ui_tree_node(ui, S(FOLDER "upper"), S("Upper"), &upper, &(fx_ui_tree_options){ .has_children = true });
    fx_ui_tree_node(ui, S(FOLDER "lower"), S("Lower"), &lower, &(fx_ui_tree_options){ .has_children = true });
    fx_ui_close(ui);
}

/* The last icon there can be, and one past it. */
static void last_icons(void) {
    fx_ui_icon(ui, FX_UI_MAX_ICONS - 1, 16, fx_ui_hex(0xFFFFFF));
    fx_ui_icon(ui, FX_UI_MAX_ICONS, 16, fx_ui_hex(0xFFFFFF));
}

/* Every other control once, to see that each closes what it opens. */
static void everything(void) {
    fx_ui_open(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_GROW, .direction = FX_UI_TOP_TO_BOTTOM });
    fx_ui_button(ui, S("b"), S("Button"), &(fx_ui_button_options){ .icon = FX_UI_ICON_PLUS, .tip = S("tip") });
    fx_ui_button(ui, S("p"), S("Primary"), &(fx_ui_button_options){ .primary = true });
    fx_ui_icon_button(ui, S("ib"), FX_UI_ICON_MENU, true, NULL);
    fx_ui_strip_button(ui, S("sb"), S("Move"), true, FX_UI_ICON_CHEVRON_LEFT, S("W"));
    fx_ui_link(ui, S("l"), S("site"), S("https://example.org"));
    static uint32_t radio = 1;
    fx_ui_radio(ui, S("r0"), &radio, 0, S("A"), false);
    fx_ui_radio(ui, S("r1"), &radio, 1, S("B"), true);
    fx_ui_tick_box(ui, true);
    fx_ui_text_field(ui, S("tf"), &(fx_ui_text_field_options){ .placeholder = S("Name"), .bad = true });
    fx_ui_search_field(ui, S("sf"), S(""), 40);
    static float v3[3] = { 1, 2, 3 };
    fx_ui_vector(ui, S("v"), v3, 3, NULL);
    static double slide = 0.5;
    fx_ui_slider(ui, S("sl"), &slide, 0, 1, &(fx_ui_slider_options){ .show_value = true });
    fx_ui_dropdown(ui, S("dd"), S("Pick"), true, false, FX_UI_GROW);
    fx_ui_close(ui);
    fx_ui_open(ui, &(fx_ui_declaration){ .id = S("menu-holder") });
    fx_ui_popup(ui, S("pop"), NULL);
    fx_ui_entry(ui, S("e1"), S("Copy"), &(fx_ui_entry_options){ .keys = S("Ctrl+C"), .icon = FX_UI_ICON_PLUS });
    fx_ui_entry(ui, S("e2"), S("Check"), &(fx_ui_entry_options){ .checkable = true, .checked = true });
    fx_ui_separator(ui);
    if (fx_ui_submenu(ui, S("sub"), S("sub-list"), S("More"), 0)) {
        fx_ui_entry(ui, S("e3"), S("Deeper"), NULL);
        fx_ui_submenu_end(ui);
    }
    fx_ui_close(ui);
    fx_ui_close(ui);
    fx_ui_context_menu(ui, S("ctx"), 700, 500, 160);
    fx_ui_entry(ui, S("e4"), S("Delete"), &(fx_ui_entry_options){ .danger = true });
    fx_ui_close(ui);
    static const fx_ui_str facts[][2] = { { FX_UI_STR_INIT("Size"), FX_UI_STR_INIT("12 KB") }, { FX_UI_STR_INIT("Kind"), FX_UI_STR_INIT("Scene") } };
    fx_ui_facts(ui, S("facts"), facts, 2, 80);
    fx_ui_path_text(ui, S("res://scenes/level.scene"), NULL);
    fx_ui_empty_state(ui, FX_UI_ICON_SEARCH, S("Nothing here"), S("Add something"));
    fx_ui_card(ui, S("card"), S("Card"));
    fx_ui_message(ui, S("fine"), FX_UI_TONE_GOOD);
    fx_ui_callout(ui, S("careful"), FX_UI_TONE_WARNING);
    fx_ui_card_end(ui, S("a note"));
    fx_ui_section_head(ui, S("sec"), S("Section"));
    fx_ui_nav_heading(ui, S("Pages"));
    fx_ui_list_head(ui, S("Open"), S("3"));
    fx_ui_nav_row(ui, S("nav"), S("General"), FX_UI_ICON_INFO, true, S("2"), false);
    fx_ui_icon_tile(ui, FX_UI_ICON_WARNING, 40, FX_UI_TONE_WARNING);
    fx_ui_icon_plate(ui, FX_UI_ICON_ERROR, 30, fx_ui_hex(0xFF8800));
    fx_ui_washed_plate(ui, 20, fx_ui_hex(0x00FF00));
    fx_ui_close(ui);
    fx_ui_toolbar(ui, &(fx_ui_toolbar_options){ .line_above = true, .background = FX_UI_LOOK_BAR });
    fx_ui_chip(ui, S("tag"), fx_ui_hex(0x333333), fx_ui_hex(0xFFFFFF));
    fx_ui_badge(ui, S("9"), true);
    fx_ui_keys(ui, S("Ctrl+S"));
    fx_ui_dot(ui, 6, fx_ui_hex(0x00FF00), NULL);
    fx_ui_bar_divider(ui);
    fx_ui_spinner(ui, 16, fx_ui_hex(0xFFFFFF));
    fx_ui_close(ui);
    fx_ui_panel_bar(ui, S("pb"));
    fx_ui_segmented(ui, S("seg"));
    fx_ui_strip_button(ui, S("2d"), S("2D"), true, 0, S(""));
    fx_ui_close(ui);
    fx_ui_close(ui);
    fx_ui_footer(ui, S("foot"));
    fx_ui_status_item(ui, S("st"), S("Ready"), FX_UI_ICON_CHECK, NULL, S("all good"));
    fx_ui_close(ui);
    fx_ui_scroll_area(ui, S("scroll"), NULL);
    uint32_t first, end;
    fx_ui_virtual_list(ui, S("long"), 10000, 20, &first, &end);
    CHECK(first == 0 && end > 0 && end <= 64);
    for (uint32_t i = first; i < end; i++) fx_ui_heading(ui, S("row"));
    fx_ui_virtual_list_end(ui);
    fx_ui_close(ui);
    fx_ui_tab_bar(ui, S("tb"));
    fx_ui_tab(ui, S("t1"), S("Scene"), true, true);
    fx_ui_tab(ui, S("t2"), S("Script"), false, true);
    fx_ui_tab_bar_end(ui);
    fx_ui_property(ui, S("Speed"), true, S("How fast"));
    fx_ui_progress(ui, S("prog"), 0.4f);
    fx_ui_property_end(ui);
    fx_ui_progress(ui, S("busy"), -1);
    fx_ui_groove(ui);
    fx_ui_tool_strip(ui, S("tools"), 300, &(fx_ui_floating){ .attach = FX_UI_ATTACH_ROOT });
    fx_ui_icon_button(ui, S("tool"), FX_UI_ICON_SEARCH, false, NULL);
    fx_ui_close(ui);
    fx_ui_tool_column(ui, S("col"), &(fx_ui_floating){ .attach = FX_UI_ATTACH_ROOT });
    fx_ui_close(ui);
    fx_ui_drop_preview(ui, S("drop"), (fx_ui_box){ 10, 10, 100, 20 }, FX_UI_DROP_INTO);
    fx_ui_breadcrumbs(ui, S("crumbs"), S("res://a/b/c"), S("res://"));
    for (uint16_t icon = 1; icon < FX_UI_ICONS; icon++) fx_ui_icon(ui, icon, 16, fx_ui_hex(0xFFFFFF));
    fx_ui_indent_guides(ui, 3, 8, 16, 7);
    fx_ui_tooltip(ui, S("over all"));
    if (fx_ui_dialog(ui, S("dlg"), S("Save?"), &(fx_ui_dialog_options){ .icon = FX_UI_ICON_WARNING, .about = S("Unsaved"), .badge = S("beta"), .closable = true }))
        closed = true;
    fx_ui_note(ui, S("Your changes will be lost."));
    fx_ui_dialog_foot(ui, S("dlg-foot"));
    fx_ui_button(ui, S("ok"), S("OK"), &(fx_ui_button_options){ .primary = true });
    fx_ui_dialog_end(ui);
    fx_ui_close(ui);
}

int main(void) {
    ui = fx_ui_create();
    fx_ui_set_monospace(ui, 0.5f, 1.25f);
    themes();
    words();

    scene = controls;
    for (int i = 0; i < 3; i++) CHECK(frame(-100, -100, false) == FX_UI_OK);

    click("tick");
    CHECK(ticked);
    click("tick");
    CHECK(!ticked);

    /* The switch slides over a few frames, and says it is moving meanwhile. */
    click("switch");
    CHECK(switched);
    CHECK(fx_ui_toward(ui, S("switch"), FX_UI_MOTION_SLIDE, 1) < 1 || fx_ui_animating(ui));
    for (int i = 0; i < 20; i++) frame(-100, -100, false);
    CHECK(!fx_ui_animating(ui));

    /* A number dragged by its letter: 30 units right. */
    fx_ui_box grab = box("amount-grab");
    float gx = grab.x + grab.width / 2, gy = grab.y + grab.height / 2;
    frame(gx, gy, false), frame(gx, gy, true), frame(gx + 10, gy, true), frame(gx + 30, gy, true), frame(gx + 30, gy, false);
    double per = 5 >= 1 ? 0.03 * 2.2360679774997896 : 0.03;
    CHECK(amount > 5 + 30 * per * 0.999 && amount < 5 + 30 * per * 1.001);

    /* Clicked, it is typed into; Enter sets it. */
    click("amount-number");
    frame(-100, -100, false);
    CHECK(fx_ui_is_focused(ui, S("amount-typing")));
    fx_ui_text_action(ui, (fx_ui_action){ .kind = FX_UI_EDIT_SELECT_ALL });
    fx_ui_type_text(ui, S("42.5"));
    fx_ui_text_action(ui, (fx_ui_action){ .kind = FX_UI_EDIT_SUBMIT });
    frame(-100, -100, false), frame(-100, -100, false);
    CHECK(amount == 42.5);

    /* A ranged one slid along its line to its end, in whole steps. */
    fx_ui_box track = box("ranged-track");
    float ty = track.y + track.height / 2;
    frame(track.x + 2, ty, false), frame(track.x + 2, ty, true);
    CHECK(ranged == 0);
    frame(track.x + track.width * 0.52f, ty, true);
    CHECK(ranged == 5);
    frame(track.x + track.width + 50, ty, true), frame(track.x + track.width + 50, ty, false);
    CHECK(ranged == 10);

    /* The combo opens, and an item taken closes it. */
    click("combo");
    frame(-100, -100, false);
    click("combo-item2");
    CHECK(chosen == 2);
    CHECK(!fx_ui_box_of(ui, S("combo-list"), &grab));
    /* Opened again, Escape closes it. */
    click("combo");
    CHECK(fx_ui_box_of(ui, S("combo-list"), &grab));
    fx_ui_press_escape(ui);
    frame(-100, -100, false), frame(-100, -100, false);
    CHECK(!fx_ui_box_of(ui, S("combo-list"), &grab));

    click("node-fold");
    CHECK(branch);
    click("tabs-tab1");
    CHECK(tab == 1);
    click("table-head0");
    CHECK(sorted.sorted && sorted.column == 0 && !sorted.descending);
    click("table-head0");
    CHECK(sorted.descending);

    /* The colour field opens a picker. */
    click("colour");
    frame(-100, -100, false);
    CHECK(fx_ui_box_of(ui, S("colour-list"), &grab));
    fx_ui_press_escape(ui);
    frame(-100, -100, false), frame(-100, -100, false);
    CHECK(!fx_ui_box_of(ui, S("colour-list"), &grab));

    /* The splitter dragged 50 to the right widens the pane. */
    fx_ui_box split = box("split");
    float sx = split.x + split.width / 2, sy = split.y + split.height / 2;
    frame(sx, sy, false), frame(sx, sy, true), frame(sx + 50, sy, true), frame(sx + 50, sy, false);
    CHECK(pane == 250);

    /* The fold shuts over a few frames. */
    click("more");
    CHECK(!collapsed);
    for (int i = 0; i < 20; i++) frame(-100, -100, false);
    CHECK(!fx_ui_box_of(ui, S("more-body"), &grab));

    /* A toast stands for its time and goes. */
    fx_ui_toast(ui, S("Saved"), FX_UI_TONE_GOOD, 0.2f);
    frame(-100, -100, false);
    CHECK(fx_ui_box_of(ui, S("fx-toasts"), &grab));
    for (int i = 0; i < 20; i++) frame(-100, -100, false);
    CHECK(!fx_ui_box_of(ui, S("fx-toasts"), &grab));

    /* A palette glided to is on its way, and then there. */
    fx_ui_palette light = fx_ui_palette_preset(FX_UI_PALETTE_LIGHT);
    fx_ui_kit_blend_palette(ui, &light, 0.2f);
    for (int i = 0; i < 6; i++) frame(-100, -100, false);
    fx_ui_color window = fx_ui_kit_ink(ui, FX_UI_INK_WINDOW);
    CHECK(!same(window, light.ink[FX_UI_INK_WINDOW]) && window.r > fx_ui_hex(0x0C0D0F).r);
    for (int i = 0; i < 20; i++) frame(-100, -100, false);
    CHECK(same(fx_ui_kit_ink(ui, FX_UI_INK_WINDOW), light.ink[FX_UI_INK_WINDOW]));

    /* The arrow of a row with a long name opens that row alone. */
    scene = long_names;
    for (int i = 0; i < 3; i++) frame(-100, -100, false);
    fx_ui_box row = box(FOLDER "lower");
    float ax = row.x + fx_ui_kit_sizes(ui)->loose + 8, ay = row.y + row.height / 2;
    frame(ax, ay, false), frame(ax, ay, true), frame(ax, ay, false), frame(-100, -100, false);
    CHECK(lower && !upper);

    /* A program can have many icons of its own, and what is past the last is none. */
    CHECK(FX_UI_MAX_ICONS >= 256);
    fx_ui_kit_set_icon(ui, FX_UI_MAX_ICONS - 1, S("i"));
    fx_ui_kit_set_icon(ui, FX_UI_MAX_ICONS, S("i"));
    scene = last_icons;
    frame(-100, -100, false);
    CHECK(texts == 1);

    /* Every other control, open and closed as it should be. */
    scene = everything;
    for (int i = 0; i < 3; i++) CHECK(frame(400, 300, false) == FX_UI_OK);
    fx_ui_press_escape(ui);
    frame(400, 300, false);
    CHECK(closed);

    /* At no pace, everything is where it is going at once. */
    fx_ui_kit_set_pace(ui, 0);
    CHECK(fx_ui_reveal(ui, S("anything"), FX_UI_MOTION_REVEAL) == 1);

    fx_ui_destroy(ui);
    if (failures) printf("kit: %d failed\n", failures);
    else puts("kit: all passed");
    return failures != 0;
}
