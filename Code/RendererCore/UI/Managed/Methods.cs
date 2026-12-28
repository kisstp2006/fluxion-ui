// SPDX-License-Identifier: MIT OR Apache-2.0
// Every function of the C API that needs no more than its arguments turned
// into pointers: a name a span of UTF-8 ("save"u8), options an `in` struct
// left at zero for every default, a value it changes a `ref`.
using System.Numerics;

namespace Fluxion.RendererCore.UI;

public unsafe partial class Ui
{
    public static uint AbiVersion() => Native.fx_ui_abi_version();
    public static Color Hex(uint rgb) => Native.fx_ui_hex(rgb);
    public static Color Hexa(uint rgba) => Native.fx_ui_hexa(rgba);
    public static Color Bytes(byte r, byte g, byte b, byte a) => Native.fx_ui_bytes(r, g, b, a);
    public static Color Oklch(float l, float c, float h_degrees) => Native.fx_ui_oklch(l, c, h_degrees);
    public static Color Hsv(float h, float s, float v, float a) => Native.fx_ui_hsv(h, s, v, a);
    public static Color Lerp(Color from, Color to, float t) => Native.fx_ui_lerp(from, to, t);
    public void SetMonospace(float advance, float line_spacing) => Native.fx_ui_set_monospace(Handle, advance, line_spacing);
    public static float CycleAt(Cycle cycle, double seconds, float index) => Native.fx_ui_cycle_at(cycle, seconds, index);
    public static Color GradientSample(in Effect gradient, float position)
    {
        fixed (Effect* gradient_ = &gradient)
            return Native.fx_ui_gradient_sample(gradient_, position);
    }
    public static bool CommandVisible(in Command command)
    {
        fixed (Command* command_ = &command)
            return Native.fx_ui_command_visible(command_);
    }
    public void Begin(Surface surface) => Native.fx_ui_begin(Handle, surface);
    public void Open(in Declaration declaration)
    {
        fixed (Declaration* declaration_ = &declaration)
            Native.fx_ui_open(Handle, declaration_);
    }
    public void Close() => Native.fx_ui_close(Handle);
    public void Empty(in Declaration declaration)
    {
        fixed (Declaration* declaration_ = &declaration)
            Native.fx_ui_empty(Handle, declaration_);
    }
    public void Text(ReadOnlySpan<byte> text, in TextStyle style = default)
    {
        fixed (byte* text_ = text)
        fixed (TextStyle* style_ = &style)
            Native.fx_ui_text(Handle, new Str(text_, (nuint)text.Length), style_);
    }
    public void Markup(ReadOnlySpan<byte> markup, in TextStyle style = default)
    {
        fixed (byte* markup_ = markup)
        fixed (TextStyle* style_ = &style)
            Native.fx_ui_markup(Handle, new Str(markup_, (nuint)markup.Length), style_);
    }
    public void RichText(ReadOnlySpan<byte> markup, in TextStyle style, in Rich options)
    {
        fixed (byte* markup_ = markup)
        fixed (TextStyle* style_ = &style)
        fixed (Rich* options_ = &options)
            Native.fx_ui_rich_text(Handle, new Str(markup_, (nuint)markup.Length), style_, options_);
    }
    public void TextInput(in Declaration declaration, in Field field)
    {
        fixed (Declaration* declaration_ = &declaration)
        fixed (Field* field_ = &field)
            Native.fx_ui_text_input(Handle, declaration_, field_);
    }
    public static uint Identify(ReadOnlySpan<byte> name)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_identify(new Str(name_, (nuint)name.Length));
    }
    public void Tick(float dt) => Native.fx_ui_tick(Handle, dt);
    public void SetPointer(float x, float y, bool down) => Native.fx_ui_set_pointer(Handle, x, y, down);
    public Pointer PointerState() => Native.fx_ui_pointer_state(Handle);
    public void SetTouch(bool touch) => Native.fx_ui_set_touch(Handle, touch);
    public void SetShift(bool held) => Native.fx_ui_set_shift(Handle, held);
    public bool ScrollHovered(float dx, float dy) => Native.fx_ui_scroll_hovered(Handle, dx, dy);
    public void ScrollBy(ReadOnlySpan<byte> name, float dx, float dy)
    {
        fixed (byte* name_ = name)
            Native.fx_ui_scroll_by(Handle, new Str(name_, (nuint)name.Length), dx, dy);
    }
    public void ScrollTo(ReadOnlySpan<byte> name, float x, float y)
    {
        fixed (byte* name_ = name)
            Native.fx_ui_scroll_to(Handle, new Str(name_, (nuint)name.Length), x, y);
    }
    public bool ScrollOf(ReadOnlySpan<byte> name, out Scroll @out)
    {
        @out = default;
        fixed (byte* name_ = name)
        fixed (Scroll* out_ = &@out)
            return Native.fx_ui_scroll_of(Handle, new Str(name_, (nuint)name.Length), out_);
    }
    public bool DraggingContent() => Native.fx_ui_dragging_content(Handle);
    public bool DraggingScrollbar() => Native.fx_ui_dragging_scrollbar(Handle);
    public bool Hovered() => Native.fx_ui_hovered(Handle);
    public bool Pressed() => Native.fx_ui_pressed(Handle);
    public bool JustPressed() => Native.fx_ui_just_pressed(Handle);
    public bool JustReleased() => Native.fx_ui_just_released(Handle);
    public bool Focused() => Native.fx_ui_focused(Handle);
    public bool IsPointerOver(ReadOnlySpan<byte> name)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_is_pointer_over(Handle, new Str(name_, (nuint)name.Length));
    }
    public bool IsPointerWithin(ReadOnlySpan<byte> name)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_is_pointer_within(Handle, new Str(name_, (nuint)name.Length));
    }
    public bool IsElementPressed(ReadOnlySpan<byte> name)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_is_element_pressed(Handle, new Str(name_, (nuint)name.Length));
    }
    public bool IsElementReleased(ReadOnlySpan<byte> name)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_is_element_released(Handle, new Str(name_, (nuint)name.Length));
    }
    public bool IsFocused(ReadOnlySpan<byte> name)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_is_focused(Handle, new Str(name_, (nuint)name.Length));
    }
    public bool BoxOf(ReadOnlySpan<byte> name, out Box @out)
    {
        @out = default;
        fixed (byte* name_ = name)
        fixed (Box* out_ = &@out)
            return Native.fx_ui_box_of(Handle, new Str(name_, (nuint)name.Length), out_);
    }
    public bool WantsPointer() => Native.fx_ui_wants_pointer(Handle);
    public bool WantsKeyboard() => Native.fx_ui_wants_keyboard(Handle);
    public bool HoldsEveryKey() => Native.fx_ui_holds_every_key(Handle);
    public byte Cursor() => Native.fx_ui_cursor(Handle);
    public void SetCursor(byte shape) => Native.fx_ui_set_cursor(Handle, shape);
    public bool Caret(out Box @out)
    {
        @out = default;
        fixed (Box* out_ = &@out)
            return Native.fx_ui_caret(Handle, out_);
    }
    public void SetFocus(ReadOnlySpan<byte> name)
    {
        fixed (byte* name_ = name)
            Native.fx_ui_set_focus(Handle, new Str(name_, (nuint)name.Length));
    }
    public void ClearFocus() => Native.fx_ui_clear_focus(Handle);
    public uint FocusId() => Native.fx_ui_focus_id(Handle);
    public bool Navigate(byte way) => Native.fx_ui_navigate(Handle, way);
    public bool Navigable() => Native.fx_ui_navigable(Handle);
    public void HoldNavigation(byte way) => Native.fx_ui_hold_navigation(Handle, way);
    public byte Stepped() => Native.fx_ui_stepped(Handle);
    public void SetRepeat(float delay, float interval) => Native.fx_ui_set_repeat(Handle, delay, interval);
    public void SetActivate(bool down) => Native.fx_ui_set_activate(Handle, down);
    public Str TextAction(EditAction action) => Native.fx_ui_text_action(Handle, action);
    public void TypeText(ReadOnlySpan<byte> text)
    {
        fixed (byte* text_ = text)
            Native.fx_ui_type_text(Handle, new Str(text_, (nuint)text.Length));
    }
    public bool TextValueOf(ReadOnlySpan<byte> name, out Str @out)
    {
        @out = default;
        fixed (byte* name_ = name)
        fixed (Str* out_ = &@out)
            return Native.fx_ui_text_value_of(Handle, new Str(name_, (nuint)name.Length), out_);
    }
    public void SetTextValue(ReadOnlySpan<byte> name, ReadOnlySpan<byte> value)
    {
        fixed (byte* name_ = name)
        fixed (byte* value_ = value)
            Native.fx_ui_set_text_value(Handle, new Str(name_, (nuint)name.Length), new Str(value_, (nuint)value.Length));
    }
    public bool TextChanged(ReadOnlySpan<byte> name)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_text_changed(Handle, new Str(name_, (nuint)name.Length));
    }
    public bool TextSubmitted(ReadOnlySpan<byte> name)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_text_submitted(Handle, new Str(name_, (nuint)name.Length));
    }
    public bool EditOf(ReadOnlySpan<byte> name, out EditView @out)
    {
        @out = default;
        fixed (byte* name_ = name)
        fixed (EditView* out_ = &@out)
            return Native.fx_ui_edit_of(Handle, new Str(name_, (nuint)name.Length), out_);
    }
    public bool FocusedEdit(out EditView @out)
    {
        @out = default;
        fixed (EditView* out_ = &@out)
            return Native.fx_ui_focused_edit(Handle, out_);
    }
    public void ReplaceFocusedText(ReadOnlySpan<byte> text, nuint selection_start, nuint selection_end)
    {
        fixed (byte* text_ = text)
            Native.fx_ui_replace_focused_text(Handle, new Str(text_, (nuint)text.Length), selection_start, selection_end);
    }
    public void SubmitFocused() => Native.fx_ui_submit_focused(Handle);
    public nuint Spills(Span<Spill> into)
    {
        fixed (Spill* into_ = into)
            return Native.fx_ui_spills(Handle, into_, (nuint)into.Length);
    }
    public static Color ParseColor(ReadOnlySpan<byte> text)
    {
        fixed (byte* text_ = text)
            return Native.fx_ui_parse_color(new Str(text_, (nuint)text.Length));
    }
    public static PickerStyle PickerStyleDefault() => Native.fx_ui_picker_style_default();
    public static PickerOptions PickerOptionsDefault() => Native.fx_ui_picker_options_default();
    public static PickerState PickerStateOf(Color color) => Native.fx_ui_picker_state_of(color);
    public static void PickerSet(ref PickerState state, Color color)
    {
        fixed (PickerState* state_ = &state)
            Native.fx_ui_picker_set(state_, color);
    }
    public static Color PickerColor(in PickerState state)
    {
        fixed (PickerState* state_ = &state)
            return Native.fx_ui_picker_color(state_);
    }
    public bool Picker(ref PickerState state, in PickerOptions options = default)
    {
        fixed (PickerState* state_ = &state)
        fixed (PickerOptions* options_ = &options)
            return Native.fx_ui_picker(Handle, state_, options_);
    }
    public static bool ParseHex(ReadOnlySpan<byte> text, out Color @out)
    {
        @out = default;
        fixed (byte* text_ = text)
        fixed (Color* out_ = &@out)
            return Native.fx_ui_parse_hex(new Str(text_, (nuint)text.Length), out_);
    }
    public static Palette PaletteDerive(in Base @base)
    {
        fixed (Base* base_ = &@base)
            return Native.fx_ui_palette_derive(base_);
    }
    public static Palette PalettePreset(byte which) => Native.fx_ui_palette_preset(which);
    public static byte InkNamed(ReadOnlySpan<byte> name)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_ink_named(new Str(name_, (nuint)name.Length));
    }
    public static Metrics MetricsPreset(byte which) => Native.fx_ui_metrics_preset(which);
    public static byte StateOf(bool enabled, bool hover, bool active, bool selected, bool target) => Native.fx_ui_state_of(enabled, hover, active, selected, target);
    public void SetPalette(in Palette palette)
    {
        fixed (Palette* palette_ = &palette)
            Native.fx_ui_kit_set_palette(Handle, palette_);
    }
    public void BlendPalette(in Palette palette, float seconds)
    {
        fixed (Palette* palette_ = &palette)
            Native.fx_ui_kit_blend_palette(Handle, palette_, seconds);
    }
    public void SetInk(byte ink, Color color) => Native.fx_ui_kit_set_ink(Handle, ink, color);
    public Color Ink(byte ink) => Native.fx_ui_kit_ink(Handle, ink);
    public void SetMetrics(Metrics metrics) => Native.fx_ui_kit_set_metrics(Handle, metrics);
    public Metrics Metrics() => Native.fx_ui_kit_metrics(Handle);
    public void SetFonts(ushort strong, ushort icons) => Native.fx_ui_kit_set_fonts(Handle, strong, icons);
    public void SetRecipe(byte look, in Recipe recipe)
    {
        fixed (Recipe* recipe_ = &recipe)
            Native.fx_ui_kit_set_recipe(Handle, look, recipe_);
    }
    public Recipe Recipe(byte look) => Native.fx_ui_kit_recipe(Handle, look);
    public void ResetRecipes() => Native.fx_ui_kit_reset_recipes(Handle);
    public Dressing Surface(byte look, byte state) => Native.fx_ui_kit_surface(Handle, look, state);
    public void SetDressHook(delegate* unmanaged[Cdecl]<void*, byte, byte, Declaration*, void> hook = null, void* context = null) => Native.fx_ui_kit_set_dress_hook(Handle, hook, context);
    public Declaration Dress(Declaration declaration, byte look, byte state) => Native.fx_ui_dress(Handle, declaration, look, state);
    public Color LookText(byte look, byte state) => Native.fx_ui_look_text(Handle, look, state);
    public void SetMotion(byte kind, Motion motion) => Native.fx_ui_kit_set_motion(Handle, kind, motion);
    public void SetPace(float pace) => Native.fx_ui_kit_set_pace(Handle, pace);
    public static float Ease(byte curve, float t) => Native.fx_ui_ease(curve, t);
    public float Toward(ReadOnlySpan<byte> name, byte kind, float target)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_toward(Handle, new Str(name_, (nuint)name.Length), kind, target);
    }
    public float Reveal(ReadOnlySpan<byte> name, byte kind)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_reveal(Handle, new Str(name_, (nuint)name.Length), kind);
    }
    public void Replay(ReadOnlySpan<byte> name, byte kind, float wait)
    {
        fixed (byte* name_ = name)
            Native.fx_ui_replay(Handle, new Str(name_, (nuint)name.Length), kind, wait);
    }
    public Box Follow(ReadOnlySpan<byte> name, byte kind, Box target)
    {
        fixed (byte* name_ = name)
            return Native.fx_ui_follow(Handle, new Str(name_, (nuint)name.Length), kind, target);
    }
    public bool Animating() => Native.fx_ui_animating(Handle);
    public void SetControl(bool held) => Native.fx_ui_set_control(Handle, held);
    public void PressEscape() => Native.fx_ui_press_escape(Handle);
    public bool EscapePressed() => Native.fx_ui_escape_pressed(Handle);
    public void SetIcon(ushort icon, ReadOnlySpan<byte> glyph)
    {
        fixed (byte* glyph_ = glyph)
            Native.fx_ui_kit_set_icon(Handle, icon, new Str(glyph_, (nuint)glyph.Length));
    }
    public void Icon(ushort icon, float size, Color tint) => Native.fx_ui_icon(Handle, icon, size, tint);
    public Color ToneColor(byte tone) => Native.fx_ui_tone_color(Handle, tone);
    public void Note(ReadOnlySpan<byte> words)
    {
        fixed (byte* words_ = words)
            Native.fx_ui_note(Handle, new Str(words_, (nuint)words.Length));
    }
    public void Message(ReadOnlySpan<byte> words, byte tone)
    {
        fixed (byte* words_ = words)
            Native.fx_ui_message(Handle, new Str(words_, (nuint)words.Length), tone);
    }
    public void Heading(ReadOnlySpan<byte> words)
    {
        fixed (byte* words_ = words)
            Native.fx_ui_heading(Handle, new Str(words_, (nuint)words.Length));
    }
    public void Chip(ReadOnlySpan<byte> words, Color background, Color color)
    {
        fixed (byte* words_ = words)
            Native.fx_ui_chip(Handle, new Str(words_, (nuint)words.Length), background, color);
    }
    public void Badge(ReadOnlySpan<byte> words, bool accent)
    {
        fixed (byte* words_ = words)
            Native.fx_ui_badge(Handle, new Str(words_, (nuint)words.Length), accent);
    }
    public void Keys(ReadOnlySpan<byte> keys)
    {
        fixed (byte* keys_ = keys)
            Native.fx_ui_keys(Handle, new Str(keys_, (nuint)keys.Length));
    }
    public void Dot(float side, Color color, Floating? floating = null)
    {
        Floating floating_ = floating.GetValueOrDefault();
        Native.fx_ui_dot(Handle, side, color, floating.HasValue ? &floating_ : null);
    }
    public void Fold(ReadOnlySpan<byte> name, bool open, float size, Color tint)
    {
        fixed (byte* name_ = name)
            Native.fx_ui_fold(Handle, new Str(name_, (nuint)name.Length), open, size, tint);
    }
    public void Progress(ReadOnlySpan<byte> id, float fraction)
    {
        fixed (byte* id_ = id)
            Native.fx_ui_progress(Handle, new Str(id_, (nuint)id.Length), fraction);
    }
    public void Spinner(float side, Color color) => Native.fx_ui_spinner(Handle, side, color);
    public void Separator() => Native.fx_ui_separator(Handle);
    public void BarDivider() => Native.fx_ui_bar_divider(Handle);
    public void Groove() => Native.fx_ui_groove(Handle);
    public void Callout(ReadOnlySpan<byte> words, byte tone)
    {
        fixed (byte* words_ = words)
            Native.fx_ui_callout(Handle, new Str(words_, (nuint)words.Length), tone);
    }
    public void PathText(ReadOnlySpan<byte> path, in TextStyle style = default)
    {
        fixed (byte* path_ = path)
        fixed (TextStyle* style_ = &style)
            Native.fx_ui_path_text(Handle, new Str(path_, (nuint)path.Length), style_);
    }
    public void EmptyState(ushort icon, ReadOnlySpan<byte> title, ReadOnlySpan<byte> hint)
    {
        fixed (byte* title_ = title)
        fixed (byte* hint_ = hint)
            Native.fx_ui_empty_state(Handle, icon, new Str(title_, (nuint)title.Length), new Str(hint_, (nuint)hint.Length));
    }
    public void Tooltip(ReadOnlySpan<byte> words)
    {
        fixed (byte* words_ = words)
            Native.fx_ui_tooltip(Handle, new Str(words_, (nuint)words.Length));
    }
    public void IndentGuides(uint depth, float from, float step, float line_at) => Native.fx_ui_indent_guides(Handle, depth, from, step, line_at);
    public bool Button(ReadOnlySpan<byte> id, ReadOnlySpan<byte> label, in ButtonOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (byte* label_ = label)
        fixed (ButtonOptions* options_ = &options)
            return Native.fx_ui_button(Handle, new Str(id_, (nuint)id.Length), new Str(label_, (nuint)label.Length), options_);
    }
    public bool IconButton(ReadOnlySpan<byte> id, ushort icon, bool on, in ButtonOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (ButtonOptions* options_ = &options)
            return Native.fx_ui_icon_button(Handle, new Str(id_, (nuint)id.Length), icon, on, options_);
    }
    public bool StripButton(ReadOnlySpan<byte> id, ReadOnlySpan<byte> label, bool on, ushort icon, ReadOnlySpan<byte> keys)
    {
        fixed (byte* id_ = id)
        fixed (byte* label_ = label)
        fixed (byte* keys_ = keys)
            return Native.fx_ui_strip_button(Handle, new Str(id_, (nuint)id.Length), new Str(label_, (nuint)label.Length), on, icon, new Str(keys_, (nuint)keys.Length));
    }
    public bool Link(ReadOnlySpan<byte> id, ReadOnlySpan<byte> words, ReadOnlySpan<byte> url)
    {
        fixed (byte* id_ = id)
        fixed (byte* words_ = words)
        fixed (byte* url_ = url)
            return Native.fx_ui_link(Handle, new Str(id_, (nuint)id.Length), new Str(words_, (nuint)words.Length), new Str(url_, (nuint)url.Length));
    }
    public bool Checkbox(ReadOnlySpan<byte> id, ref bool on, ReadOnlySpan<byte> word)
    {
        fixed (byte* id_ = id)
        fixed (bool* on_ = &on)
        fixed (byte* word_ = word)
            return Native.fx_ui_checkbox(Handle, new Str(id_, (nuint)id.Length), on_, new Str(word_, (nuint)word.Length));
    }
    public void TickBox(bool on) => Native.fx_ui_tick_box(Handle, on);
    public bool Radio(ReadOnlySpan<byte> id, ref uint chosen, uint value, ReadOnlySpan<byte> word, bool disabled)
    {
        fixed (byte* id_ = id)
        fixed (uint* chosen_ = &chosen)
        fixed (byte* word_ = word)
            return Native.fx_ui_radio(Handle, new Str(id_, (nuint)id.Length), chosen_, value, new Str(word_, (nuint)word.Length), disabled);
    }
    public bool Toggle(ReadOnlySpan<byte> id, ref bool on, ReadOnlySpan<byte> word)
    {
        fixed (byte* id_ = id)
        fixed (bool* on_ = &on)
        fixed (byte* word_ = word)
            return Native.fx_ui_toggle(Handle, new Str(id_, (nuint)id.Length), on_, new Str(word_, (nuint)word.Length));
    }
    public void TextField(ReadOnlySpan<byte> id, in TextFieldOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (TextFieldOptions* options_ = &options)
            Native.fx_ui_text_field(Handle, new Str(id_, (nuint)id.Length), options_);
    }
    public void SearchField(ReadOnlySpan<byte> id, ReadOnlySpan<byte> placeholder, float least_width)
    {
        fixed (byte* id_ = id)
        fixed (byte* placeholder_ = placeholder)
            Native.fx_ui_search_field(Handle, new Str(id_, (nuint)id.Length), new Str(placeholder_, (nuint)placeholder.Length), least_width);
    }
    public bool RenameField(ReadOnlySpan<byte> id, ref bool first, ReadOnlySpan<byte> name, out Str typed, out bool submitted)
    {
        typed = default;
        submitted = default;
        fixed (byte* id_ = id)
        fixed (bool* first_ = &first)
        fixed (byte* name_ = name)
        fixed (Str* typed_ = &typed)
        fixed (bool* submitted_ = &submitted)
            return Native.fx_ui_rename_field(Handle, new Str(id_, (nuint)id.Length), first_, new Str(name_, (nuint)name.Length), typed_, submitted_);
    }
    public bool Number(ReadOnlySpan<byte> id, ref double value, in NumberOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (double* value_ = &value)
        fixed (NumberOptions* options_ = &options)
            return Native.fx_ui_number(Handle, new Str(id_, (nuint)id.Length), value_, options_);
    }
    public bool Vector(ReadOnlySpan<byte> id, Span<float> values, in NumberOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (float* values_ = values)
        fixed (NumberOptions* options_ = &options)
            return Native.fx_ui_vector(Handle, new Str(id_, (nuint)id.Length), values_, (uint)values.Length, options_);
    }
    public bool Slider(ReadOnlySpan<byte> id, ref double value, double min, double max, in SliderOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (double* value_ = &value)
        fixed (SliderOptions* options_ = &options)
            return Native.fx_ui_slider(Handle, new Str(id_, (nuint)id.Length), value_, min, max, options_);
    }
    public bool ColorField(ReadOnlySpan<byte> id, ref Color color, bool alpha)
    {
        fixed (byte* id_ = id)
        fixed (Color* color_ = &color)
            return Native.fx_ui_color_field(Handle, new Str(id_, (nuint)id.Length), color_, alpha);
    }
    public bool Dropdown(ReadOnlySpan<byte> id, ReadOnlySpan<byte> shown, bool dim, bool open, Sizing width)
    {
        fixed (byte* id_ = id)
        fixed (byte* shown_ = shown)
            return Native.fx_ui_dropdown(Handle, new Str(id_, (nuint)id.Length), new Str(shown_, (nuint)shown.Length), dim, open, width);
    }
    public bool Combo(ReadOnlySpan<byte> id, ref uint chosen, ReadOnlySpan<Str> items, in ComboOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (uint* chosen_ = &chosen)
        fixed (Str* items_ = items)
        fixed (ComboOptions* options_ = &options)
            return Native.fx_ui_combo(Handle, new Str(id_, (nuint)id.Length), chosen_, items_, (uint)items.Length, options_);
    }
    public void Popup(ReadOnlySpan<byte> id, in PopupOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (PopupOptions* options_ = &options)
            Native.fx_ui_popup(Handle, new Str(id_, (nuint)id.Length), options_);
    }
    public void ContextMenu(ReadOnlySpan<byte> id, float x, float y, float width)
    {
        fixed (byte* id_ = id)
            Native.fx_ui_context_menu(Handle, new Str(id_, (nuint)id.Length), x, y, width);
    }
    public Vector2 MenuPlace(float x, float y, float width, float height) => Native.fx_ui_menu_place(Handle, x, y, width, height);
    public bool Entry(ReadOnlySpan<byte> id, ReadOnlySpan<byte> label, in EntryOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (byte* label_ = label)
        fixed (EntryOptions* options_ = &options)
            return Native.fx_ui_entry(Handle, new Str(id_, (nuint)id.Length), new Str(label_, (nuint)label.Length), options_);
    }
    public bool Submenu(ReadOnlySpan<byte> id, ReadOnlySpan<byte> list_id, ReadOnlySpan<byte> label, short z_index)
    {
        fixed (byte* id_ = id)
        fixed (byte* list_id_ = list_id)
        fixed (byte* label_ = label)
            return Native.fx_ui_submenu(Handle, new Str(id_, (nuint)id.Length), new Str(list_id_, (nuint)list_id.Length), new Str(label_, (nuint)label.Length), z_index);
    }
    public void SubmenuEnd() => Native.fx_ui_submenu_end(Handle);
    public bool Dialog(ReadOnlySpan<byte> id, ReadOnlySpan<byte> title, in DialogOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (byte* title_ = title)
        fixed (DialogOptions* options_ = &options)
            return Native.fx_ui_dialog(Handle, new Str(id_, (nuint)id.Length), new Str(title_, (nuint)title.Length), options_);
    }
    public void DialogFoot(ReadOnlySpan<byte> id)
    {
        fixed (byte* id_ = id)
            Native.fx_ui_dialog_foot(Handle, new Str(id_, (nuint)id.Length));
    }
    public void DialogEnd() => Native.fx_ui_dialog_end(Handle);
    public void Card(ReadOnlySpan<byte> id, ReadOnlySpan<byte> title)
    {
        fixed (byte* id_ = id)
        fixed (byte* title_ = title)
            Native.fx_ui_card(Handle, new Str(id_, (nuint)id.Length), new Str(title_, (nuint)title.Length));
    }
    public void CardEnd(ReadOnlySpan<byte> note)
    {
        fixed (byte* note_ = note)
            Native.fx_ui_card_end(Handle, new Str(note_, (nuint)note.Length));
    }
    public void SectionHead(ReadOnlySpan<byte> id, ReadOnlySpan<byte> words)
    {
        fixed (byte* id_ = id)
        fixed (byte* words_ = words)
            Native.fx_ui_section_head(Handle, new Str(id_, (nuint)id.Length), new Str(words_, (nuint)words.Length));
    }
    public void NavHeading(ReadOnlySpan<byte> words)
    {
        fixed (byte* words_ = words)
            Native.fx_ui_nav_heading(Handle, new Str(words_, (nuint)words.Length));
    }
    public void ListHead(ReadOnlySpan<byte> words, ReadOnlySpan<byte> count)
    {
        fixed (byte* words_ = words)
        fixed (byte* count_ = count)
            Native.fx_ui_list_head(Handle, new Str(words_, (nuint)words.Length), new Str(count_, (nuint)count.Length));
    }
    public bool NavRow(ReadOnlySpan<byte> id, ReadOnlySpan<byte> label, ushort icon, bool on, ReadOnlySpan<byte> badge, bool accent_badge)
    {
        fixed (byte* id_ = id)
        fixed (byte* label_ = label)
        fixed (byte* badge_ = badge)
            return Native.fx_ui_nav_row(Handle, new Str(id_, (nuint)id.Length), new Str(label_, (nuint)label.Length), icon, on, new Str(badge_, (nuint)badge.Length), accent_badge);
    }
    public void IconTile(ushort icon, float side, byte tone) => Native.fx_ui_icon_tile(Handle, icon, side, tone);
    public void IconPlate(ushort icon, float side, Color tint) => Native.fx_ui_icon_plate(Handle, icon, side, tint);
    public void WashedPlate(float side, Color tint) => Native.fx_ui_washed_plate(Handle, side, tint);
    public void Toolbar(in ToolbarOptions options = default)
    {
        fixed (ToolbarOptions* options_ = &options)
            Native.fx_ui_toolbar(Handle, options_);
    }
    public void PanelBar(ReadOnlySpan<byte> id)
    {
        fixed (byte* id_ = id)
            Native.fx_ui_panel_bar(Handle, new Str(id_, (nuint)id.Length));
    }
    public void Footer(ReadOnlySpan<byte> id)
    {
        fixed (byte* id_ = id)
            Native.fx_ui_footer(Handle, new Str(id_, (nuint)id.Length));
    }
    public void Segmented(ReadOnlySpan<byte> id)
    {
        fixed (byte* id_ = id)
            Native.fx_ui_segmented(Handle, new Str(id_, (nuint)id.Length));
    }
    public void ToolStrip(ReadOnlySpan<byte> id, float room, Floating? floating = null)
    {
        Floating floating_ = floating.GetValueOrDefault();
        fixed (byte* id_ = id)
            Native.fx_ui_tool_strip(Handle, new Str(id_, (nuint)id.Length), room, floating.HasValue ? &floating_ : null);
    }
    public void ToolColumn(ReadOnlySpan<byte> id, Floating? floating = null)
    {
        Floating floating_ = floating.GetValueOrDefault();
        fixed (byte* id_ = id)
            Native.fx_ui_tool_column(Handle, new Str(id_, (nuint)id.Length), floating.HasValue ? &floating_ : null);
    }
    public bool StatusItem(ReadOnlySpan<byte> id, ReadOnlySpan<byte> words, ushort icon, Color? color, ReadOnlySpan<byte> tip)
    {
        Color color_ = color.GetValueOrDefault();
        fixed (byte* id_ = id)
        fixed (byte* words_ = words)
        fixed (byte* tip_ = tip)
            return Native.fx_ui_status_item(Handle, new Str(id_, (nuint)id.Length), new Str(words_, (nuint)words.Length), icon, color.HasValue ? &color_ : null, new Str(tip_, (nuint)tip.Length));
    }
    public void ScrollArea(ReadOnlySpan<byte> id, in ScrollAreaOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (ScrollAreaOptions* options_ = &options)
            Native.fx_ui_scroll_area(Handle, new Str(id_, (nuint)id.Length), options_);
    }
    public static byte Stripe(nuint index) => Native.fx_ui_stripe(index);
    public bool FoldBody(ReadOnlySpan<byte> id, bool open)
    {
        fixed (byte* id_ = id)
            return Native.fx_ui_fold_body(Handle, new Str(id_, (nuint)id.Length), open);
    }
    public void FoldBodyEnd() => Native.fx_ui_fold_body_end(Handle);
    public bool Collapsing(ReadOnlySpan<byte> id, ReadOnlySpan<byte> title, ref bool open)
    {
        fixed (byte* id_ = id)
        fixed (byte* title_ = title)
        fixed (bool* open_ = &open)
            return Native.fx_ui_collapsing(Handle, new Str(id_, (nuint)id.Length), new Str(title_, (nuint)title.Length), open_);
    }
    public void DropPreview(ReadOnlySpan<byte> id, Box box, byte how)
    {
        fixed (byte* id_ = id)
            Native.fx_ui_drop_preview(Handle, new Str(id_, (nuint)id.Length), box, how);
    }
    public nuint Breadcrumbs(ReadOnlySpan<byte> prefix, ReadOnlySpan<byte> path, ReadOnlySpan<byte> scheme)
    {
        fixed (byte* prefix_ = prefix)
        fixed (byte* path_ = path)
        fixed (byte* scheme_ = scheme)
            return Native.fx_ui_breadcrumbs(Handle, new Str(prefix_, (nuint)prefix.Length), new Str(path_, (nuint)path.Length), new Str(scheme_, (nuint)scheme.Length));
    }
    public void TabBar(ReadOnlySpan<byte> id)
    {
        fixed (byte* id_ = id)
            Native.fx_ui_tab_bar(Handle, new Str(id_, (nuint)id.Length));
    }
    public byte Tab(ReadOnlySpan<byte> id, ReadOnlySpan<byte> label, bool selected, bool closable)
    {
        fixed (byte* id_ = id)
        fixed (byte* label_ = label)
            return Native.fx_ui_tab(Handle, new Str(id_, (nuint)id.Length), new Str(label_, (nuint)label.Length), selected, closable);
    }
    public void TabBarEnd() => Native.fx_ui_tab_bar_end(Handle);
    public bool Tabs(ReadOnlySpan<byte> id, ref uint selected, ReadOnlySpan<Str> labels)
    {
        fixed (byte* id_ = id)
        fixed (uint* selected_ = &selected)
        fixed (Str* labels_ = labels)
            return Native.fx_ui_tabs(Handle, new Str(id_, (nuint)id.Length), selected_, labels_, (uint)labels.Length);
    }
    public byte TreeNode(ReadOnlySpan<byte> id, ReadOnlySpan<byte> label, ref bool open, in TreeOptions options = default)
    {
        fixed (byte* id_ = id)
        fixed (byte* label_ = label)
        fixed (bool* open_ = &open)
        fixed (TreeOptions* options_ = &options)
            return Native.fx_ui_tree_node(Handle, new Str(id_, (nuint)id.Length), new Str(label_, (nuint)label.Length), open_, options_);
    }
    public bool Table(ReadOnlySpan<byte> id, ReadOnlySpan<Column> columns, ref Sort sort)
    {
        fixed (byte* id_ = id)
        fixed (Column* columns_ = columns)
        fixed (Sort* sort_ = &sort)
            return Native.fx_ui_table(Handle, new Str(id_, (nuint)id.Length), columns_, (uint)columns.Length, sort_);
    }
    public bool TableRow(uint index, bool selected) => Native.fx_ui_table_row(Handle, index, selected);
    public void TableCell() => Native.fx_ui_table_cell(Handle);
    public void TableCellEnd() => Native.fx_ui_table_cell_end(Handle);
    public void TableRowEnd() => Native.fx_ui_table_row_end(Handle);
    public void TableEnd() => Native.fx_ui_table_end(Handle);
    public void TableText(ReadOnlySpan<byte> words)
    {
        fixed (byte* words_ = words)
            Native.fx_ui_table_text(Handle, new Str(words_, (nuint)words.Length));
    }
    public void VirtualList(ReadOnlySpan<byte> id, uint count, float row_height, out uint first, out uint end)
    {
        first = default;
        end = default;
        fixed (byte* id_ = id)
        fixed (uint* first_ = &first)
        fixed (uint* end_ = &end)
            Native.fx_ui_virtual_list(Handle, new Str(id_, (nuint)id.Length), count, row_height, first_, end_);
    }
    public void VirtualListEnd() => Native.fx_ui_virtual_list_end(Handle);
    public bool Splitter(ReadOnlySpan<byte> id, ref float size, float min, float max, bool vertical)
    {
        fixed (byte* id_ = id)
        fixed (float* size_ = &size)
            return Native.fx_ui_splitter(Handle, new Str(id_, (nuint)id.Length), size_, min, max, vertical);
    }
    public void Property(ReadOnlySpan<byte> label, bool changed, ReadOnlySpan<byte> tip)
    {
        fixed (byte* label_ = label)
        fixed (byte* tip_ = tip)
            Native.fx_ui_property(Handle, new Str(label_, (nuint)label.Length), changed, new Str(tip_, (nuint)tip.Length));
    }
    public void PropertyEnd() => Native.fx_ui_property_end(Handle);
    public void Toast(ReadOnlySpan<byte> words, byte tone, float seconds)
    {
        fixed (byte* words_ = words)
            Native.fx_ui_toast(Handle, new Str(words_, (nuint)words.Length), tone, seconds);
    }
    public void Toasts() => Native.fx_ui_toasts(Handle);
    public static uint Pack(Color color) => Native.fx_ui_pack(color);
    public static uint Premultiply(byte r, byte g, byte b, byte a) => Native.fx_ui_premultiply(r, g, b, a);
}

public unsafe partial class Raster
{
    public int SetFallbacks(ReadOnlySpan<ushort> slots)
    {
        fixed (ushort* slots_ = slots)
            return Native.fx_ui_raster_set_fallbacks(Handle, slots_, (nuint)slots.Length);
    }
    public void ForgetFace(ushort slot) => Native.fx_ui_raster_forget_face(Handle, slot);
    public void SetTime(double seconds) => Native.fx_ui_raster_set_time(Handle, seconds);
    public int Draw(in Target target, ReadOnlySpan<Command> commands, Color? clear = null, delegate* unmanaged[Cdecl]<void*, Command*, PixelClip, Target*, int> custom = null, void* context = null)
    {
        Color clear_ = clear.GetValueOrDefault();
        fixed (Target* target_ = &target)
        fixed (Command* commands_ = commands)
            return Native.fx_ui_raster_draw(Handle, target_, commands_, (nuint)commands.Length, clear.HasValue ? &clear_ : null, custom, context);
    }
}

public unsafe partial class Atlas
{
    public int Glyph(void* face, ushort slot, ushort glyph, ushort size, out AtlasEntry @out)
    {
        @out = default;
        fixed (AtlasEntry* out_ = &@out)
            return Native.fx_ui_atlas_glyph(Handle, face, slot, glyph, size, out_);
    }
    /// <summary>The same glyph's silhouette grown by so many pixels all round, for an outline behind it.</summary>
    public int Edge(void* face, ushort slot, ushort glyph, ushort size, ushort width, out AtlasEntry @out)
    {
        @out = default;
        fixed (AtlasEntry* out_ = &@out)
            return Native.fx_ui_atlas_edge(Handle, face, slot, glyph, size, width, out_);
    }
    public void Forget(ushort slot) => Native.fx_ui_atlas_forget(Handle, slot);
    public void Clear() => Native.fx_ui_atlas_clear(Handle);
    public uint Count() => Native.fx_ui_atlas_count(Handle);
    public bool Dirty() => Native.fx_ui_atlas_dirty(Handle);
    public bool DirtyRows(out uint first, out uint end)
    {
        first = default;
        end = default;
        fixed (uint* first_ = &first)
        fixed (uint* end_ = &end)
            return Native.fx_ui_atlas_dirty_rows(Handle, first_, end_);
    }
    public void MarkClean() => Native.fx_ui_atlas_mark_clean(Handle);
}

public unsafe partial class Batcher
{
    public int SetFallbacks(ReadOnlySpan<ushort> slots)
    {
        fixed (ushort* slots_ = slots)
            return Native.fx_ui_batcher_set_fallbacks(Handle, slots_, (nuint)slots.Length);
    }
    public void ForgetFace(ushort slot) => Native.fx_ui_batcher_forget_face(Handle, slot);
    public void SetTime(double seconds) => Native.fx_ui_batcher_set_time(Handle, seconds);
    public int Build(ReadOnlySpan<Command> commands, float width, float height)
    {
        fixed (Command* commands_ = commands)
            return Native.fx_ui_batcher_build(Handle, commands_, (nuint)commands.Length, width, height);
    }
}

public unsafe partial class Clocks
{
    public Moved Move(double time, ReadOnlySpan<Effect> effects, float index, float em)
    {
        fixed (Effect* effects_ = effects)
            return Native.fx_ui_move(Handle, time, effects_, (nuint)effects.Length, index, em);
    }
}
