// SPDX-License-Identifier: MIT OR Apache-2.0
<*
 Fluxion UI for C3: the immediate-mode interface, its kit of controls and
 theme, and its renderers, through the C core (../fluxion_ui.h,
 ../fluxion_ui_kit.h, ../fluxion_ui_draw.h). Link the static library
 (`zig build native` -> zig-out/lib/fluxion_ui_static.lib or
 libfluxion_ui_static.a) with Fluxion Font's, or the shared one.

 ```c3
 import fluxion::renderercore::ui;

 ui::Ui gui = ui::create();
 defer gui.destroy();
 gui.set_monospace(0.5f, 1.25f);
 gui.begin(ui::surface(1280, 720));
 gui.open(&&(ui::Declaration){ .width = ui::grow(), .padding = ui::pad_all(8) });
 if (gui.button("save", "Save", null)) save();
 gui.checkbox("vsync", &vsync, "Vertical sync");
 gui.close();
 ui::Command[] drawn = gui.finish()!;
 ```

 A C3 `String` is the core's `fx_ui_str`: a pointer and a length, read as
 given and copied where it is kept. Everything else is the C API's own,
 named without its prefix; a handle's functions are its methods.
*>
module fluxion::renderercore::ui;
import fluxion::foundation::math, fluxion::renderercore::font;

// ------------------------------------------------------------- constants

const ABI_VERSION = 1;
const MAX_DEPTH = 256;
const MAX_STOPS = 12;
const MAX_ICONS = 256;
const LEFT = 0; const CENTER_X = 1; const RIGHT = 2;
const TOP = 0; const CENTER_Y = 1; const BOTTOM = 2;
const FIT = 0; const GROW_KIND = 1; const FIXED_KIND = 2; const PERCENT_KIND = 3; const RATIO_KIND = 4;
const LEFT_TO_RIGHT = 0; const TOP_TO_BOTTOM = 1;
const TOWARD_RIGHT = 0; const TOWARD_DOWN = 1;
const BORDER_INSIDE = 0; const BORDER_MIDDLE = 1; const BORDER_OUTSIDE = 2;
const CURSOR_NONE = 0; const CURSOR_ARROW = 1; const CURSOR_IBEAM = 2; const CURSOR_CROSSHAIR = 3;
const CURSOR_POINTING_HAND = 4; const CURSOR_RESIZE_EW = 5; const CURSOR_RESIZE_NS = 6; const CURSOR_RESIZE_NWSE = 7;
const CURSOR_RESIZE_NESW = 8; const CURSOR_RESIZE_ALL = 9; const CURSOR_NOT_ALLOWED = 10;
const ATTACH_PARENT = 0; const ATTACH_ROOT = 1; const ATTACH_ID = 2;
const CUT_NONE = 0; const CUT_TARGET = 1; const CUT_LIKE_CHILDREN = 2;
const IDLE = 0; const PRESSED_THIS_FRAME = 1; const PRESSED = 2; const RELEASED_THIS_FRAME = 3;
const KEYS_NAVIGATION = 0; const KEYS_ALL = 1;
const WRAP_WORDS = 0; const WRAP_NEWLINE = 1; const WRAP_NONE = 2;
const WAVE = 0; const PULSE = 1; const SWING = 2; const JITTER = 3; const TRANSFORM = 4; const GRADIENT = 5;
const REVEAL = 6;
const REVEAL_TYPE = 0; const REVEAL_FADE = 1; const REVEAL_SCALE = 2;
const COMMAND_NONE = 0; const COMMAND_SHADOW = 1; const COMMAND_RECTANGLE = 2; const COMMAND_BORDER = 3;
const COMMAND_TEXT = 4; const COMMAND_IMAGE = 5; const COMMAND_CUSTOM = 6; const COMMAND_SCISSOR_START = 7;
const COMMAND_SCISSOR_END = 8;
const NEXT = 0; const PREVIOUS = 1; const UP = 2; const DOWN = 3; const LEFT_WAY = 4; const RIGHT_WAY = 5;
const NO_WAY = 255;
const EDIT_MOVE = 0; const EDIT_BACKSPACE = 1; const EDIT_DELETE = 2; const EDIT_BACKSPACE_WORD = 3;
const EDIT_DELETE_WORD = 4; const EDIT_SELECT_ALL = 5; const EDIT_COPY = 6; const EDIT_CUT = 7; const EDIT_PASTE = 8;
const EDIT_SUBMIT = 9; const EDIT_UNDO = 10; const EDIT_REDO = 11;
const TO_LEFT = 0; const TO_RIGHT = 1; const TO_WORD_LEFT = 2; const TO_WORD_RIGHT = 3; const TO_START = 4;
const TO_END = 5; const TO_TEXT_START = 6; const TO_TEXT_END = 7; const TO_UP = 8; const TO_DOWN = 9;
const PICK_SQUARE = 0; const PICK_WHEEL = 1;

// The kit's.
const INK_NONE = 0; const INK_WINDOW = 1; const INK_BAR = 2; const INK_PANEL = 3; const INK_HEADER = 4;
const INK_TAB = 5; const INK_SCENE = 6; const INK_MENU = 7; const INK_HOVER = 8; const INK_ROW_HOVER = 9;
const INK_BORDER = 10; const INK_ACCENT = 11; const INK_SELECTED = 12; const INK_LIST = 13; const INK_LIST_ALT = 14;
const INK_CHIP = 15; const INK_STATUS = 16; const INK_TEXT = 17; const INK_DIM_TEXT = 18; const INK_DISABLED_TEXT = 19;
const INK_GOOD = 20; const INK_WARNING = 21; const INK_BAD = 22; const INK_FIELD = 23; const INK_FIELD_HOVER = 24;
const INK_FIELD_ACTIVE = 25; const INK_BUTTON = 26; const INK_BUTTON_HOVER = 27; const INK_BUTTON_PRESSED = 28;
const INK_BUTTON_EDGE = 29; const INK_HANDLE_HOVER = 30; const INK_SCROLLBAR = 31; const INK_COMPONENT_BAR = 32;
const INK_COMPONENT_BAR_HOVER = 33; const INK_X_AXIS = 34; const INK_Y_AXIS = 35; const INK_Z_AXIS = 36;
const INK_W_AXIS = 37; const INK_GUIDE = 38; const INK_BACKDROP = 39; const INK_DROP = 40; const INK_USER0 = 41;
const INK_COUNT = 57;
const PALETTE_DARK = 0; const PALETTE_GREY = 1; const PALETTE_CLASSIC = 2; const PALETTE_LIGHT = 3;
const PALETTE_PRESETS = 4;
const METRICS_STANDARD = 0; const METRICS_COMPACT = 1; const METRICS_ROOMY = 2; const METRICS_CLASSIC = 3;
const METRICS_PRESETS = 4;
const LOOK_DEFAULT = 0; const LOOK_PANEL = 1; const LOOK_BAR = 2; const LOOK_HEADER = 3; const LOOK_SCENE = 4;
const LOOK_WELL = 5; const LOOK_BUTTON = 6; const LOOK_PRIMARY = 7; const LOOK_GHOST = 8; const LOOK_RAIL = 9;
const LOOK_ROW = 10; const LOOK_ITEM = 11; const LOOK_TILE = 12; const LOOK_LISTING = 13; const LOOK_TAB = 14;
const LOOK_CHIP = 15; const LOOK_POPUP = 16; const LOOK_TOOLTIP = 17; const LOOK_DIALOG = 18;
const LOOK_DIALOG_FOOT = 19; const LOOK_CARD = 20; const LOOK_SHEET = 21; const LOOK_CARD_HEADER = 22;
const LOOK_SEGMENT = 23; const LOOK_TOOLBAR = 24; const LOOK_RULE = 25; const LOOK_ICON_TILE = 26;
const LOOK_PLATE = 27; const LOOK_MARKER = 28; const LOOK_GROUND = 29; const LOOK_INSET = 30; const LOOK_SUNK = 31;
const LOOK_STRIPE = 32; const LOOK_GROOVE = 33; const LOOK_HEAD_BLOCK = 34; const LOOK_DANGER = 35;
const LOOK_COUNT = 36; const LOOK_MAX = 96;
const STATE_NORMAL = 0; const STATE_HOVER = 1; const STATE_ACTIVE = 2; const STATE_SELECTED = 3;
const STATE_DISABLED = 4; const STATE_TARGET = 5; const STATES = 6;
const SIDES_ALL = 0; const SIDES_FOOT = 1; const SIDES_HEAD = 2; const SIDES_LEFT = 3; const SIDES_RIGHT = 4;
const CORNERS_SMALL = 0; const CORNERS_SHARP = 1; const CORNERS_NORMAL = 2; const CORNERS_LARGE = 3;
const CORNERS_TOP = 4; const CORNERS_FOOT = 5; const CORNERS_PILL = 6;
const ELEVATION_FLAT = 0; const ELEVATION_RAISED = 1; const ELEVATION_FLOATING = 2;
const MOVES_STILL = 0; const MOVES_FADES = 1; const MOVES_DROPS = 2; const MOVES_POPS = 3; const MOVES_SHOWS = 4;
const MOVES_LANDS = 5;
const LAYER_OVER_PANEL = 5; const LAYER_MENU = 10; const LAYER_POPUP = 15; const LAYER_CONTEXT_MENU = 16;
const LAYER_DIALOG = 20; const LAYER_DROP = 25; const LAYER_DRAGGED = 30; const LAYER_IN_DIALOG = 40;
const LAYER_TOAST = 50;
const MOTION_HOVER = 0; const MOTION_SELECT = 1; const MOTION_REVEAL = 2; const MOTION_TURN = 3;
const MOTION_SLIDE = 4; const MOTION_FOLD = 5; const MOTION_HAND_OVER = 6; const MOTIONS = 7;
const CURVE_LINEAR = 0; const CURVE_EASE_OUT = 1; const CURVE_EASE_IN_OUT = 2; const CURVE_EASE_IN = 3;
const CURVE_BACK_OUT = 4;
const ICON_NONE = 0; const ICON_CHECK = 1; const ICON_CHEVRON_DOWN = 2; const ICON_CHEVRON_RIGHT = 3;
const ICON_CHEVRON_UP = 4; const ICON_CHEVRON_LEFT = 5; const ICON_CLOSE = 6; const ICON_PLUS = 7;
const ICON_MINUS = 8; const ICON_SEARCH = 9; const ICON_INFO = 10; const ICON_WARNING = 11; const ICON_ERROR = 12;
const ICON_DOT = 13; const ICON_MENU = 14; const ICON_MORE = 15; const ICONS = 16;
const TONE_PLAIN = 0; const TONE_GOOD = 1; const TONE_WARNING = 2; const TONE_BAD = 3;
const DROP_BETWEEN = 0; const DROP_INTO = 1;
const TAB_NONE = 0; const TAB_CLICKED = 1; const TAB_CLOSED = 2;
const NODE_CLICKED = 1; const NODE_TOGGLED = 2; const NODE_DOUBLE = 4;

// Drawing's.
const ATLAS_FULL = 100;
const INSTANCE_SHAPE = 0; const INSTANCE_GLYPH = 1; const INSTANCE_IMAGE = 2; const INSTANCE_COLOR_GLYPH = 3;
const INSTANCE_SHADOW = 4;

// ----------------------------------------------------------------- types

struct Color { float r, g, b, a; }

struct Box { float x, y, width, height; }

struct Size { float width, height; }

struct Transform { math::Vec2 x_axis, y_axis, origin; }

struct Padding { ushort left, right, top, bottom; }

struct Corners { float top_left, top_right, bottom_right, bottom_left; }

struct Sizing { char kind; float min, max; float fraction; float extra; float weight; }

struct Gradient { Color to; char toward; }

struct Border { Color color; Padding width; char position; }

struct Shadow { Color color; float blur; math::Vec2 offset; float spread; }

struct Scrollbar
{
	float width, corner_radius;
	Color thumb_color, track_color;
	float min_thumb_size;
	float hide_after_seconds;
}

struct Clip { bool horizontal, vertical; bool no_drag_scroll; bool scroll_x, scroll_y; Scrollbar* scrollbar; }

struct Anchor { char element_x, element_y, parent_x, parent_y; }

struct Fractions { float element_x, element_y, target_x, target_y; }

struct Floating
{
	char attach;
	String to;
	Anchor anchor;
	Fractions* fractions;
	math::Vec2 offset;
	short z_index;
	char clip;
	bool keep_on_screen;
}

struct Pointer { math::Vec2 position; char state; }

struct Event { uint id; Pointer pointer; bool on_target; }

struct Callback { CallbackFn call; void* context; }

struct Rotation { float radians; math::Vec2 pivot; bool flip_x, flip_y; }

struct Scale { float factor; math::Vec2 pivot; }

struct Ink { float opacity; Color tint; }

struct NineSlice { float source_left, source_right, source_top, source_bottom; Padding border; }

struct Image { uint texture; Color background_color; Box source; Color tint; NineSlice* nine_slice; }

struct Focus
{
	bool numbered;
	short tab_index;
	String up, down, left, right, next, previous;
	bool not_a_tab_stop;
	char keys;
}

struct Declaration
{
	String id;
	Sizing width, height;
	Padding padding;
	ushort gap;
	char align_x, align_y, direction;
	bool wrap;
	ushort wrap_gap;
	float contain, cover;
	Color background_color;
	Gradient* gradient;
	Corners corner_radius;
	Border border;
	Shadow shadow;
	Clip clip;
	char cursor;
	Floating* floating;
	Callback on_hover, on_press, on_release, on_focus, on_unfocus;
	Image* image;
	uint custom;
	Rotation* rotate, rotate_shape;
	Scale* scale;
	Ink* ink;
	bool capture;
	bool passthrough;
	bool preserve_focus;
	Focus* focus;
	short z_index;
}

struct Surface { float width, height; float scale; Padding safe_area; }

struct Outline { Color color; ushort width; }

struct TextStyle
{
	Color color;
	Outline outline;
	ushort font_size, letter_spacing, line_height, font;
	char wrap, alignment;
}

struct Cycle { float width, frequency, amplitude, phase; }

struct Stop { float at; Color color; }

<* A markup effect, as a text command carries it; `as` by its `kind`. *>
struct Effect
{
	char kind;
	union as
	{
		struct wave { Cycle cycle; float direction; }
		Cycle pulse;
		Cycle swing;
		struct jitter { math::Vec2 radius; float rotation; }
		struct transform { math::Vec2 translate, scale; float rotate; }
		struct gradient { float speed; char count; Stop[MAX_STOPS] stops; }
		struct reveal { char kind; bool out; float speed, trail, delay; uint clock; }
	}
}
struct RectangleCommand { Color color; bool has_gradient; Gradient gradient; Corners corner_radius; }

struct ShadowCommand { Color color; float blur; Corners corner_radius; Box caster; Corners caster_radius; }

struct BorderCommand { Color color; Padding width; Corners corner_radius; char position; }

struct TextCommand
{
	char* text;
	uint len;
	uint first;
	Color color;
	ushort font_size, letter_spacing, line_height, font;
	bool has_outline;
	bool silhouette;
	Outline outline;
	Effect* effects;
	uint effect_count;
}

struct ImageCommand
{
	Color background_color;
	Corners corner_radius;
	uint texture;
	Box source;
	Color tint;
	bool has_nine_slice;
	NineSlice nine_slice;
}

struct CustomCommand { uint data; Color tint; }
<* One thing to draw, in order; `as` by its `kind`. *>
struct Command
{
	Box box;
	Transform transform;
	uint id;
	short z_index;
	char kind;
	union as
	{
		ShadowCommand shadow;
		RectangleCommand rectangle;
		BorderCommand border;
		TextCommand text;
		ImageCommand image;
		CustomCommand custom;
	}
}

struct Rich
{
	bool has_bold_font;
	ushort bold_font;
	bool limited;
	usz visible;
	PictureFn find_picture;
	void* picture_context;
}

struct Field
{
	String placeholder;
	usz max_length;
	bool password, multiline, drag_select, markup;
	ushort font_size, line_height;
	Color text_color, placeholder_color, cursor_color, selection_color;
	Scrollbar* scrollbar;
}

struct Scroll { math::Vec2 position; Size content, viewport; bool scroll_x, scroll_y; }

struct Action { char kind; char to; bool select; String text; }

struct EditView { String value, shown; usz cursor; usz anchor; }

struct Spill { uint id; String text; float over_x, over_y; Box box, within; }

struct PickerStyle { ushort font_size; Color text, dim, field, border, accent, checker; float radius; }

struct PickerOptions
{
	String id;
	float size;
	bool alpha;
	PickerStyle style;
	bool has_wheel_image;
	uint wheel_image;
	Color* swatches;
	usz swatch_count;
	String square_name;
	String wheel_name;
}

struct PickerState { float hue, saturation, value, alpha; char mode; char held; Color before; }

alias CallbackFn = fn void(void* context, Event* event);

alias MeasureFn = fn Size(void* context, char* text, usz len, TextStyle* style);

alias LineHeightFn = fn float(void* context, TextStyle* style);

alias PictureFn = fn bool(void* context, char* name, usz len, Image* out);

struct Palette { Color[INK_COUNT] ink; }

struct Base
{
	Color ground, surface, panel, raised, line, text, dim_text, faint_text, accent, good, warning, bad;
	Color x_axis, y_axis, z_axis, w_axis;
}

struct Metrics { ushort font_size, control_height, row_height, corner_radius; float spacing; }

struct Sizes
{
	ushort font_size, small_size, smaller_size, smallest_size, name_size, title_size;
	float field_height, row_height, header_height, menubar_height, tree_row;
	float radius, radius_small;
	ushort hair, tight, normal, loose, wide, section;
	ushort strong_font, icon_font;
}

struct Tone { char ink, toward; float by, alpha; }

struct Recipe { Tone[STATES] fill, edge, text; char sides, corners, elevation, moves; ushort edge_width; }

struct Dressing { Color fill, edge, text; Padding edge_width; Corners corners; Shadow shadow; }

struct Motion { float seconds; char curve; }

struct ButtonOptions { bool disabled; bool primary, danger; ushort icon; Sizing width; char look; String tip; }

struct TextFieldOptions
{
	String placeholder;
	bool multiline, password;
	bool roomy;
	bool keeps_tab;
	bool bad;
	float least_width;
	usz max_length;
}

struct NumberOptions
{
	String letter;
	char tint;
	bool whole;
	bool angle;
	bool has_range;
	double min, max, step;
	double speed;
	char places;
	String unit;
	bool read_only;
}

struct SliderOptions { double step; bool whole, show_value, vertical; char places; float length; }

struct ComboOptions { bool search; String placeholder; Sizing width; float max_height; }

struct PopupOptions { Sizing width; float max_height; bool above, from_left; short z_index; String to; }

struct EntryOptions { String keys; bool disabled, danger; bool checkable, checked; ushort icon; bool icon_room; }

struct DialogOptions
{
	float width;
	ushort icon;
	uint picture;
	char tone;
	String about, badge;
	uint depth;
	bool closable;
}

struct ToolbarOptions
{
	String id;
	bool has_padding;
	Padding padding;
	ushort gap;
	char background;
	bool line_above;
	float least_height;
}

struct ScrollAreaOptions { char look; Padding padding; ushort gap; bool drag, across; Sizing width, height; }

struct TreeOptions { uint depth; bool has_children, selected; ushort icon; Color icon_color; bool guides; }

struct Column { String title; float width; bool sortable, grow; }

struct Sort { uint column; bool descending, sorted; }

alias DressFn = fn void(void* context, char look, char state, Declaration* declaration);

struct PixelClip { int x0, y0, x1, y1; }

struct Target { uint* pixels; uint width, height, stride; bool has_region; PixelClip region; }

struct Picture { uint* pixels; uint width, height; }

struct AtlasEntry { float u0, v0, u1, v1; uint width, height; int left, top; float advance; bool colored; }

struct Instance
{
	float[4] rect;
	float[4] color;
	float[4] radii;
	float[4] uv;
	float[4] motion;
	float border;
	float kind;
	float[2] origin;
	float[4] fade;
}

struct Scissor { int x, y; uint width, height; }

struct Batch { uint first, count; bool has_scissor, has_texture; Scissor scissor; ulong texture; uint custom; }

struct Moved { math::Vec2 offset, scale; float rotate, opacity; bool has_color, hidden; Color color; }

alias CustomDrawFn = fn CInt(void* context, Command* command, PixelClip clip, Target* target);

// --------------------------------------------------------------- handles

<* An interface: the core's `fx_ui`. *>
typedef Ui = void*;
<* The CPU renderer, a glyph atlas, the GPU batcher, effect clocks. *>
typedef Raster = void*;
typedef Atlas = void*;
typedef Batcher = void*;
typedef Clocks = void*;

// ------------------------------------------------------------ the C API

extern fn uint abi_version() @cname("fx_ui_abi_version");
extern fn ZString status_name(CInt status) @cname("fx_ui_status_name");
extern fn Color hex(uint rgb) @cname("fx_ui_hex");
extern fn Color hexa(uint rgba) @cname("fx_ui_hexa");
extern fn Color bytes(char r, char g, char b, char a) @cname("fx_ui_bytes");
extern fn Color oklch(float l, float c, float h_degrees) @cname("fx_ui_oklch");
extern fn Color hsv(float h, float s, float v, float a) @cname("fx_ui_hsv");
extern fn void to_hsv(Color color, float* hsv) @cname("fx_ui_to_hsv");
extern fn Color lerp(Color from, Color to, float t) @cname("fx_ui_lerp");
extern fn void Ui.set_measurer(self, MeasureFn measure, LineHeightFn line_height, void* context) @cname("fx_ui_set_measurer");
extern fn void Ui.set_monospace(self, float advance, float line_spacing) @cname("fx_ui_set_monospace");
extern fn float cycle_at(Cycle cycle, double seconds, float index) @cname("fx_ui_cycle_at");
extern fn Color gradient_sample(Effect* gradient, float position) @cname("fx_ui_gradient_sample");
extern fn bool command_visible(Command* command) @cname("fx_ui_command_visible");
extern fn Ui create() @cname("fx_ui_create");
extern fn void Ui.destroy(self) @cname("fx_ui_destroy");
extern fn void Ui.begin(self, Surface surface) @cname("fx_ui_begin");
extern fn void Ui.open(self, Declaration* declaration) @cname("fx_ui_open");
extern fn void Ui.close(self) @cname("fx_ui_close");
extern fn void Ui.empty(self, Declaration* declaration) @cname("fx_ui_empty");
extern fn void Ui.text(self, String text, TextStyle* style) @cname("fx_ui_text");
extern fn void Ui.markup(self, String markup, TextStyle* style) @cname("fx_ui_markup");
extern fn void Ui.rich_text(self, String markup, TextStyle* style, Rich* options) @cname("fx_ui_rich_text");
extern fn void Ui.text_input(self, Declaration* declaration, Field* field) @cname("fx_ui_text_input");
extern fn CInt Ui.end(self, Command** commands, usz* count) @cname("fx_ui_end");
extern fn uint identify(String name) @cname("fx_ui_identify");
extern fn void Ui.tick(self, float dt) @cname("fx_ui_tick");
extern fn void Ui.set_pointer(self, float x, float y, bool down) @cname("fx_ui_set_pointer");
extern fn Pointer Ui.pointer_state(self) @cname("fx_ui_pointer_state");
extern fn void Ui.set_touch(self, bool touch) @cname("fx_ui_set_touch");
extern fn void Ui.set_shift(self, bool held) @cname("fx_ui_set_shift");
extern fn bool Ui.scroll_hovered(self, float dx, float dy) @cname("fx_ui_scroll_hovered");
extern fn void Ui.scroll_by(self, String name, float dx, float dy) @cname("fx_ui_scroll_by");
extern fn void Ui.scroll_to(self, String name, float x, float y) @cname("fx_ui_scroll_to");
extern fn bool Ui.scroll_of(self, String name, Scroll* out) @cname("fx_ui_scroll_of");
extern fn bool Ui.dragging_content(self) @cname("fx_ui_dragging_content");
extern fn bool Ui.dragging_scrollbar(self) @cname("fx_ui_dragging_scrollbar");
extern fn bool Ui.hovered(self) @cname("fx_ui_hovered");
extern fn bool Ui.pressed(self) @cname("fx_ui_pressed");
extern fn bool Ui.just_pressed(self) @cname("fx_ui_just_pressed");
extern fn bool Ui.just_released(self) @cname("fx_ui_just_released");
extern fn bool Ui.focused(self) @cname("fx_ui_focused");
extern fn bool Ui.is_pointer_over(self, String name) @cname("fx_ui_is_pointer_over");
extern fn bool Ui.is_pointer_within(self, String name) @cname("fx_ui_is_pointer_within");
extern fn bool Ui.is_element_pressed(self, String name) @cname("fx_ui_is_element_pressed");
extern fn bool Ui.is_element_released(self, String name) @cname("fx_ui_is_element_released");
extern fn bool Ui.is_focused(self, String name) @cname("fx_ui_is_focused");
extern fn bool Ui.box_of(self, String name, Box* out) @cname("fx_ui_box_of");
extern fn bool Ui.wants_pointer(self) @cname("fx_ui_wants_pointer");
extern fn bool Ui.wants_keyboard(self) @cname("fx_ui_wants_keyboard");
extern fn bool Ui.holds_every_key(self) @cname("fx_ui_holds_every_key");
extern fn uint* Ui.pointer_over(self, usz* count) @cname("fx_ui_pointer_over");
extern fn char Ui.cursor(self) @cname("fx_ui_cursor");
extern fn void Ui.set_cursor(self, char shape) @cname("fx_ui_set_cursor");
extern fn bool Ui.caret(self, Box* out) @cname("fx_ui_caret");
extern fn void Ui.set_focus(self, String name) @cname("fx_ui_set_focus");
extern fn void Ui.clear_focus(self) @cname("fx_ui_clear_focus");
extern fn uint Ui.focus_id(self) @cname("fx_ui_focus_id");
extern fn bool Ui.navigate(self, char way) @cname("fx_ui_navigate");
extern fn bool Ui.navigable(self) @cname("fx_ui_navigable");
extern fn void Ui.hold_navigation(self, char way) @cname("fx_ui_hold_navigation");
extern fn char Ui.stepped(self) @cname("fx_ui_stepped");
extern fn void Ui.set_repeat(self, float delay, float interval) @cname("fx_ui_set_repeat");
extern fn void Ui.set_activate(self, bool down) @cname("fx_ui_set_activate");
extern fn String Ui.text_action(self, Action action) @cname("fx_ui_text_action");
extern fn void Ui.type_text(self, String text) @cname("fx_ui_type_text");
extern fn bool Ui.text_value_of(self, String name, String* out) @cname("fx_ui_text_value_of");
extern fn void Ui.set_text_value(self, String name, String value) @cname("fx_ui_set_text_value");
extern fn bool Ui.text_changed(self, String name) @cname("fx_ui_text_changed");
extern fn bool Ui.text_submitted(self, String name) @cname("fx_ui_text_submitted");
extern fn bool Ui.edit_of(self, String name, EditView* out) @cname("fx_ui_edit_of");
extern fn bool Ui.focused_edit(self, EditView* out) @cname("fx_ui_focused_edit");
extern fn void Ui.replace_focused_text(self, String text, usz selection_start, usz selection_end) @cname("fx_ui_replace_focused_text");
extern fn void Ui.submit_focused(self) @cname("fx_ui_submit_focused");
extern fn usz Ui.spills(self, Spill* into, usz capacity) @cname("fx_ui_spills");
extern fn Color parse_color(String text) @cname("fx_ui_parse_color");
extern fn PickerStyle picker_style_default() @cname("fx_ui_picker_style_default");
extern fn PickerOptions picker_options_default() @cname("fx_ui_picker_options_default");
extern fn PickerState picker_state_of(Color color) @cname("fx_ui_picker_state_of");
extern fn void picker_set(PickerState* state, Color color) @cname("fx_ui_picker_set");
extern fn Color picker_color(PickerState* state) @cname("fx_ui_picker_color");
extern fn bool Ui.picker(self, PickerState* state, PickerOptions* options) @cname("fx_ui_picker");
extern fn void wheel_pixels(uint side, char* into) @cname("fx_ui_wheel_pixels");
extern fn usz hex_of(char* out, Color color) @cname("fx_ui_hex_of");
extern fn bool parse_hex(String text, Color* out) @cname("fx_ui_parse_hex");
extern fn Palette palette_derive(Base* base) @cname("fx_ui_palette_derive");
extern fn Palette palette_preset(char which) @cname("fx_ui_palette_preset");
extern fn char ink_named(String name) @cname("fx_ui_ink_named");
extern fn ZString ink_name(char ink) @cname("fx_ui_ink_name");
extern fn Metrics metrics_preset(char which) @cname("fx_ui_metrics_preset");
extern fn char state_of(bool enabled, bool hover, bool active, bool selected, bool target) @cname("fx_ui_state_of");
extern fn void Ui.set_palette(self, Palette* palette) @cname("fx_ui_kit_set_palette");
extern fn void Ui.blend_palette(self, Palette* palette, float seconds) @cname("fx_ui_kit_blend_palette");
extern fn Palette* Ui.palette(self) @cname("fx_ui_kit_palette");
extern fn void Ui.set_ink(self, char ink, Color color) @cname("fx_ui_kit_set_ink");
extern fn Color Ui.ink(self, char ink) @cname("fx_ui_kit_ink");
extern fn void Ui.set_metrics(self, Metrics metrics) @cname("fx_ui_kit_set_metrics");
extern fn Metrics Ui.metrics(self) @cname("fx_ui_kit_metrics");
extern fn Sizes* Ui.sizes(self) @cname("fx_ui_kit_sizes");
extern fn void Ui.set_fonts(self, ushort strong, ushort icons) @cname("fx_ui_kit_set_fonts");
extern fn void Ui.set_recipe(self, char look, Recipe* recipe) @cname("fx_ui_kit_set_recipe");
extern fn Recipe Ui.recipe(self, char look) @cname("fx_ui_kit_recipe");
extern fn void Ui.reset_recipes(self) @cname("fx_ui_kit_reset_recipes");
extern fn Dressing Ui.surface(self, char look, char state) @cname("fx_ui_kit_surface");
extern fn void Ui.set_dress_hook(self, DressFn hook, void* context) @cname("fx_ui_kit_set_dress_hook");
extern fn CInt Ui.apply_theme(self, String text, char* problem, usz capacity) @cname("fx_ui_kit_apply_theme");
extern fn usz Ui.write_theme(self, char* out, usz capacity) @cname("fx_ui_kit_write_theme");
extern fn Declaration Ui.dress(self, Declaration declaration, char look, char state) @cname("fx_ui_dress");
extern fn Color Ui.look_text(self, char look, char state) @cname("fx_ui_look_text");
extern fn void Ui.set_motion(self, char kind, Motion motion) @cname("fx_ui_kit_set_motion");
extern fn void Ui.set_pace(self, float pace) @cname("fx_ui_kit_set_pace");
extern fn float ease(char curve, float t) @cname("fx_ui_ease");
extern fn float Ui.toward(self, String name, char kind, float target) @cname("fx_ui_toward");
extern fn float Ui.reveal(self, String name, char kind) @cname("fx_ui_reveal");
extern fn void Ui.replay(self, String name, char kind, float wait) @cname("fx_ui_replay");
extern fn Box Ui.follow(self, String name, char kind, Box target) @cname("fx_ui_follow");
extern fn bool Ui.animating(self) @cname("fx_ui_animating");
extern fn void Ui.set_control(self, bool held) @cname("fx_ui_set_control");
extern fn void Ui.press_escape(self) @cname("fx_ui_press_escape");
extern fn bool Ui.escape_pressed(self) @cname("fx_ui_escape_pressed");
extern fn void Ui.set_icon(self, ushort icon, String glyph) @cname("fx_ui_kit_set_icon");
extern fn void Ui.icon(self, ushort icon, float size, Color tint) @cname("fx_ui_icon");
extern fn Color Ui.tone_color(self, char tone) @cname("fx_ui_tone_color");
extern fn void Ui.note(self, String words) @cname("fx_ui_note");
extern fn void Ui.message(self, String words, char tone) @cname("fx_ui_message");
extern fn void Ui.heading(self, String words) @cname("fx_ui_heading");
extern fn void Ui.chip(self, String words, Color background, Color color) @cname("fx_ui_chip");
extern fn void Ui.badge(self, String words, bool accent) @cname("fx_ui_badge");
extern fn void Ui.keys(self, String keys) @cname("fx_ui_keys");
extern fn void Ui.dot(self, float side, Color color, Floating* floating) @cname("fx_ui_dot");
extern fn void Ui.fold(self, String name, bool open, float size, Color tint) @cname("fx_ui_fold");
extern fn void Ui.progress(self, String id, float fraction) @cname("fx_ui_progress");
extern fn void Ui.spinner(self, float side, Color color) @cname("fx_ui_spinner");
extern fn void Ui.separator(self) @cname("fx_ui_separator");
extern fn void Ui.bar_divider(self) @cname("fx_ui_bar_divider");
extern fn void Ui.groove(self) @cname("fx_ui_groove");
extern fn void Ui.callout(self, String words, char tone) @cname("fx_ui_callout");
extern fn void Ui.facts(self, String id, String[2]* rows, usz count, float label_width) @cname("fx_ui_facts");
extern fn void Ui.path_text(self, String path, TextStyle* style) @cname("fx_ui_path_text");
extern fn void Ui.empty_state(self, ushort icon, String title, String hint) @cname("fx_ui_empty_state");
extern fn void Ui.tooltip(self, String words) @cname("fx_ui_tooltip");
extern fn void Ui.indent_guides(self, uint depth, float from, float step, float line_at) @cname("fx_ui_indent_guides");
extern fn usz ago(char* out, long then, long now) @cname("fx_ui_ago");
extern fn usz number_text(char* out, double value, bool whole, char places) @cname("fx_ui_number_text");
extern fn bool Ui.button(self, String id, String label, ButtonOptions* options) @cname("fx_ui_button");
extern fn bool Ui.icon_button(self, String id, ushort icon, bool on, ButtonOptions* options) @cname("fx_ui_icon_button");
extern fn bool Ui.strip_button(self, String id, String label, bool on, ushort icon, String keys) @cname("fx_ui_strip_button");
extern fn bool Ui.link(self, String id, String words, String url) @cname("fx_ui_link");
extern fn bool Ui.checkbox(self, String id, bool* on, String word) @cname("fx_ui_checkbox");
extern fn void Ui.tick_box(self, bool on) @cname("fx_ui_tick_box");
extern fn bool Ui.radio(self, String id, uint* chosen, uint value, String word, bool disabled) @cname("fx_ui_radio");
extern fn bool Ui.toggle(self, String id, bool* on, String word) @cname("fx_ui_toggle");
extern fn void Ui.text_field(self, String id, TextFieldOptions* options) @cname("fx_ui_text_field");
extern fn void Ui.search_field(self, String id, String placeholder, float least_width) @cname("fx_ui_search_field");
extern fn bool Ui.rename_field(self, String id, bool* first, String name, String* typed, bool* submitted) @cname("fx_ui_rename_field");
extern fn bool Ui.number(self, String id, double* value, NumberOptions* options) @cname("fx_ui_number");
extern fn bool Ui.vector(self, String id, float* values, uint count, NumberOptions* options) @cname("fx_ui_vector");
extern fn bool Ui.slider(self, String id, double* value, double min, double max, SliderOptions* options) @cname("fx_ui_slider");
extern fn bool Ui.color_field(self, String id, Color* color, bool alpha) @cname("fx_ui_color_field");
extern fn bool Ui.dropdown(self, String id, String shown, bool dim, bool open, Sizing width) @cname("fx_ui_dropdown");
extern fn bool Ui.combo(self, String id, uint* chosen, String* items, uint count, ComboOptions* options) @cname("fx_ui_combo");
extern fn void Ui.popup(self, String id, PopupOptions* options) @cname("fx_ui_popup");
extern fn void Ui.context_menu(self, String id, float x, float y, float width) @cname("fx_ui_context_menu");
extern fn math::Vec2 Ui.menu_place(self, float x, float y, float width, float height) @cname("fx_ui_menu_place");
extern fn bool Ui.entry(self, String id, String label, EntryOptions* options) @cname("fx_ui_entry");
extern fn bool Ui.submenu(self, String id, String list_id, String label, short z_index) @cname("fx_ui_submenu");
extern fn void Ui.submenu_end(self) @cname("fx_ui_submenu_end");
extern fn bool Ui.dialog(self, String id, String title, DialogOptions* options) @cname("fx_ui_dialog");
extern fn void Ui.dialog_foot(self, String id) @cname("fx_ui_dialog_foot");
extern fn void Ui.dialog_end(self) @cname("fx_ui_dialog_end");
extern fn void Ui.card(self, String id, String title) @cname("fx_ui_card");
extern fn void Ui.card_end(self, String note) @cname("fx_ui_card_end");
extern fn void Ui.section_head(self, String id, String words) @cname("fx_ui_section_head");
extern fn void Ui.nav_heading(self, String words) @cname("fx_ui_nav_heading");
extern fn void Ui.list_head(self, String words, String count) @cname("fx_ui_list_head");
extern fn bool Ui.nav_row(self, String id, String label, ushort icon, bool on, String badge, bool accent_badge) @cname("fx_ui_nav_row");
extern fn void Ui.icon_tile(self, ushort icon, float side, char tone) @cname("fx_ui_icon_tile");
extern fn void Ui.icon_plate(self, ushort icon, float side, Color tint) @cname("fx_ui_icon_plate");
extern fn void Ui.washed_plate(self, float side, Color tint) @cname("fx_ui_washed_plate");
extern fn void Ui.toolbar(self, ToolbarOptions* options) @cname("fx_ui_toolbar");
extern fn void Ui.panel_bar(self, String id) @cname("fx_ui_panel_bar");
extern fn void Ui.footer(self, String id) @cname("fx_ui_footer");
extern fn void Ui.segmented(self, String id) @cname("fx_ui_segmented");
extern fn void Ui.tool_strip(self, String id, float room, Floating* floating) @cname("fx_ui_tool_strip");
extern fn void Ui.tool_column(self, String id, Floating* floating) @cname("fx_ui_tool_column");
extern fn bool Ui.status_item(self, String id, String words, ushort icon, Color* color, String tip) @cname("fx_ui_status_item");
extern fn void Ui.scroll_area(self, String id, ScrollAreaOptions* options) @cname("fx_ui_scroll_area");
extern fn char stripe(usz index) @cname("fx_ui_stripe");
extern fn bool Ui.fold_body(self, String id, bool open) @cname("fx_ui_fold_body");
extern fn void Ui.fold_body_end(self) @cname("fx_ui_fold_body_end");
extern fn bool Ui.collapsing(self, String id, String title, bool* open) @cname("fx_ui_collapsing");
extern fn void Ui.drop_preview(self, String id, Box box, char how) @cname("fx_ui_drop_preview");
extern fn usz Ui.breadcrumbs(self, String prefix, String path, String scheme) @cname("fx_ui_breadcrumbs");
extern fn void Ui.tab_bar(self, String id) @cname("fx_ui_tab_bar");
extern fn char Ui.tab(self, String id, String label, bool selected, bool closable) @cname("fx_ui_tab");
extern fn void Ui.tab_bar_end(self) @cname("fx_ui_tab_bar_end");
extern fn bool Ui.tabs(self, String id, uint* selected, String* labels, uint count) @cname("fx_ui_tabs");
extern fn char Ui.tree_node(self, String id, String label, bool* open, TreeOptions* options) @cname("fx_ui_tree_node");
extern fn bool Ui.table(self, String id, Column* columns, uint count, Sort* sort) @cname("fx_ui_table");
extern fn bool Ui.table_row(self, uint index, bool selected) @cname("fx_ui_table_row");
extern fn void Ui.table_cell(self) @cname("fx_ui_table_cell");
extern fn void Ui.table_cell_end(self) @cname("fx_ui_table_cell_end");
extern fn void Ui.table_row_end(self) @cname("fx_ui_table_row_end");
extern fn void Ui.table_end(self) @cname("fx_ui_table_end");
extern fn void Ui.table_text(self, String words) @cname("fx_ui_table_text");
extern fn void Ui.virtual_list(self, String id, uint count, float row_height, uint* first, uint* end) @cname("fx_ui_virtual_list");
extern fn void Ui.virtual_list_end(self) @cname("fx_ui_virtual_list_end");
extern fn bool Ui.splitter(self, String id, float* size, float min, float max, bool vertical) @cname("fx_ui_splitter");
extern fn void Ui.property(self, String label, bool changed, String tip) @cname("fx_ui_property");
extern fn void Ui.property_end(self) @cname("fx_ui_property_end");
extern fn void Ui.toast(self, String words, char tone, float seconds) @cname("fx_ui_toast");
extern fn void Ui.toasts(self) @cname("fx_ui_toasts");
extern fn Target target_of(uint* pixels, uint width, uint height) @cname("fx_ui_target_of");
extern fn uint pack(Color color) @cname("fx_ui_pack");
extern fn uint premultiply(char r, char g, char b, char a) @cname("fx_ui_premultiply");
extern fn void from_rgba(char* rgba, usz count, uint* out) @cname("fx_ui_from_rgba");
extern fn void to_rgba(uint* pixels, usz count, char* out) @cname("fx_ui_to_rgba");
extern fn Raster raster_create(font::Font face) @cname("fx_ui_raster_create");
extern fn void Raster.destroy(self) @cname("fx_ui_raster_destroy");
extern fn CInt Raster.set_faces(self, font::Font* faces, usz count) @cname("fx_ui_raster_set_faces");
extern fn CInt Raster.set_fallbacks(self, ushort* slots, usz count) @cname("fx_ui_raster_set_fallbacks");
extern fn void Raster.set_foreground(self, char* rgba) @cname("fx_ui_raster_set_foreground");
extern fn void Raster.forget_face(self, ushort slot) @cname("fx_ui_raster_forget_face");
extern fn void Raster.set_images(self, Picture* images, usz count) @cname("fx_ui_raster_set_images");
extern fn void Raster.set_time(self, double seconds) @cname("fx_ui_raster_set_time");
extern fn CInt Raster.draw(self, Target* target, Command* commands, usz count, Color* clear, CustomDrawFn custom, void* context) @cname("fx_ui_raster_draw");
extern fn Atlas atlas_create(uint width, uint height) @cname("fx_ui_atlas_create");
extern fn void Atlas.destroy(self) @cname("fx_ui_atlas_destroy");
extern fn CInt Atlas.glyph(self, font::Font face, ushort slot, ushort glyph, ushort size, AtlasEntry* out) @cname("fx_ui_atlas_glyph");
extern fn CInt Atlas.edge(self, font::Font face, ushort slot, ushort glyph, ushort size, ushort width, AtlasEntry* out) @cname("fx_ui_atlas_edge");
extern fn void Atlas.set_foreground(self, char* rgba) @cname("fx_ui_atlas_set_foreground");
extern fn void Atlas.forget(self, ushort slot) @cname("fx_ui_atlas_forget");
extern fn void Atlas.clear(self) @cname("fx_ui_atlas_clear");
extern fn uint Atlas.count(self) @cname("fx_ui_atlas_count");
extern fn char* Atlas.pixels(self, uint* width, uint* height) @cname("fx_ui_atlas_pixels");
extern fn bool Atlas.dirty(self) @cname("fx_ui_atlas_dirty");
extern fn bool Atlas.dirty_rows(self, uint* first, uint* end) @cname("fx_ui_atlas_dirty_rows");
extern fn void Atlas.mark_clean(self) @cname("fx_ui_atlas_mark_clean");
extern fn Batcher batcher_create(font::Font face, uint atlas_size) @cname("fx_ui_batcher_create");
extern fn void Batcher.destroy(self) @cname("fx_ui_batcher_destroy");
extern fn CInt Batcher.set_faces(self, font::Font* faces, usz count) @cname("fx_ui_batcher_set_faces");
extern fn CInt Batcher.set_fallbacks(self, ushort* slots, usz count) @cname("fx_ui_batcher_set_fallbacks");
extern fn void Batcher.forget_face(self, ushort slot) @cname("fx_ui_batcher_forget_face");
extern fn void Batcher.set_time(self, double seconds) @cname("fx_ui_batcher_set_time");
extern fn void Batcher.set_textures(self, ulong* textures, usz count) @cname("fx_ui_batcher_set_textures");
extern fn CInt Batcher.build(self, Command* commands, usz count, float width, float height) @cname("fx_ui_batcher_build");
extern fn Instance* Batcher.instances(self, usz* count) @cname("fx_ui_batcher_instances");
extern fn Batch* Batcher.batches(self, usz* count) @cname("fx_ui_batcher_batches");
extern fn Atlas Batcher.atlas(self) @cname("fx_ui_batcher_atlas");
extern fn Clocks clocks_create() @cname("fx_ui_clocks_create");
extern fn void Clocks.destroy(self) @cname("fx_ui_clocks_destroy");
extern fn Moved Clocks.move(self, double time, Effect* effects, usz count, float index, float em) @cname("fx_ui_move");
extern fn Transform glyph_transform(float* box, Moved* moved) @cname("fx_ui_glyph_transform");

// ------------------------------------------------------------- the C3 side

faultdef OUT_OF_MEMORY, ELEMENT_LEFT_OPEN, NOTHING_TO_CLOSE, TOO_DEEP, RATIO_ON_BOTH_AXES;

fn fault status_fault(CInt status)
{
	switch (status)
	{
		case 2: return ELEMENT_LEFT_OPEN;
		case 3: return NOTHING_TO_CLOSE;
		case 4: return TOO_DEEP;
		case 5: return RATIO_ON_BOTH_AXES;
		default: return OUT_OF_MEMORY;
	}
}

<* The frame laid out: its commands, which stay until the next `begin`. *>
fn Command[]? Ui.finish(self)
{
	Command* commands;
	usz count;
	CInt status = self.end(&commands, &count);
	if (status != 0) return status_fault(status)~;
	return commands[:count];
}

<* Last frame's box of a named element, if it was there. *>
fn Box? Ui.box(self, String name)
{
	Box out;
	if (!self.box_of(name, &out)) return NOT_FOUND~;
	return out;
}

<* What is typed in a field, if it is one. *>
fn String? Ui.text_value(self, String name)
{
	String out;
	if (!self.text_value_of(name, &out)) return NOT_FOUND~;
	return out;
}

<* A theme's text applied: the count of lines it could not read, and the
   first of them in `problem`. *>
fn CInt Ui.apply_theme_text(self, String text, char[] problem = {}) => self.apply_theme(text, problem.ptr, problem.len);

<* The theme in effect written into `out`: as much of it as fits. *>
fn String Ui.theme_text(self, char[] out)
{
	usz whole = self.write_theme(out.ptr, out.len);
	if (!out.len) return "";
	return (String)out[:whole < out.len ? whole : out.len - 1];
}

faultdef NOT_FOUND;

fn String TextCommand.string(&self) => (String)self.text[:self.len];
fn bool Color.equals(self, Color other) @operator(==) => self.r == other.r && self.g == other.g && self.b == other.b && self.a == other.a;

// As the C header's macros.
macro Sizing grow(float weight = 0) => { .kind = GROW_KIND, .weight = weight };
macro Sizing fixed(float size) => { .kind = FIXED_KIND, .min = size, .max = size };
macro Sizing percent(float of, float pixels = 0) => { .kind = PERCENT_KIND, .fraction = of, .extra = pixels };
macro Sizing fit(float lo = 0, float hi = 0) => { .kind = FIT, .min = lo, .max = hi };
macro Sizing ratio(float of_other) => { .kind = RATIO_KIND, .fraction = of_other };
macro Padding pad_all(ushort n) => { n, n, n, n };
macro Padding pad_xy(ushort x, ushort y) => { x, x, y, y };
macro Corners radius(float r) => { r, r, r, r };
macro Surface surface(float width, float height, float scale = 1) => { width, height, scale, {} };
macro Border border(Color color, ushort width) => { color, pad_all(width), BORDER_INSIDE };
const Transform IDENTITY = { { 1, 0 }, { 0, 1 }, { 0, 0 } };
