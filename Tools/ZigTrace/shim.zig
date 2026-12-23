// SPDX-License-Identifier: MIT OR Apache-2.0

//! The C API of fluxion_ui.h over the Zig library, with the C library's
//! zero-is-default conventions read the way the C core reads them: the same
//! scene file then runs against both and their traces are compared.

const std = @import("std");
const fui = @import("fluxion_ui");
const c = @import("c");

const Ui = fui.Ui;
const layout = fui.layout;
const Color = fui.Color;
const gpa = std.heap.c_allocator;

const Handle = struct {
    ui: Ui,
    commands: std.ArrayList(c.fx_ui_command) = .empty,
    effects: std.ArrayList(c.fx_ui_effect) = .empty,
    calls: std.ArrayList(c.fx_ui_callback) = .empty,
    last: []const fui.RenderCommand = &.{},
};

inline fn h(p: ?*c.fx_ui) *Handle {
    return @ptrCast(@alignCast(p.?));
}
inline fn str(s: c.fx_ui_str) []const u8 {
    return if (s.ptr == null) "" else s.ptr[0..s.len];
}
inline fn opt(s: c.fx_ui_str) ?[]const u8 {
    return if (s.ptr == null) null else s.ptr[0..s.len];
}
inline fn col(x: c.fx_ui_color) Color {
    return .{ .r = x.r, .g = x.g, .b = x.b, .a = x.a };
}
inline fn ccol(x: Color) c.fx_ui_color {
    return .{ .r = x.r, .g = x.g, .b = x.b, .a = x.a };
}
inline fn zero(x: c.fx_ui_color) bool {
    return x.r == 0 and x.g == 0 and x.b == 0 and x.a == 0;
}
inline fn cbox(b: fui.BoundingBox) c.fx_ui_box {
    return .{ .x = b.x, .y = b.y, .width = b.width, .height = b.height };
}
inline fn pad(p: c.fx_ui_padding) fui.Padding {
    return .{ .left = p.left, .right = p.right, .top = p.top, .bottom = p.bottom };
}
inline fn cpad(p: anytype) c.fx_ui_padding {
    return .{ .left = p.left, .right = p.right, .top = p.top, .bottom = p.bottom };
}
inline fn corners(x: c.fx_ui_corners) fui.CornerRadius {
    return .{ .top_left = x.top_left, .top_right = x.top_right, .bottom_right = x.bottom_right, .bottom_left = x.bottom_left };
}
inline fn ccorners(x: fui.CornerRadius) c.fx_ui_corners {
    return .{ .top_left = x.top_left, .top_right = x.top_right, .bottom_right = x.bottom_right, .bottom_left = x.bottom_left };
}
inline fn vec(v: c.fx_math_vec2) fui.geometry.Vec2 {
    return .{ .x = v.x, .y = v.y };
}

fn sizing(s: c.fx_ui_sizing) layout.Sizing {
    const kind: layout.Sizing.Kind = @enumFromInt(s.kind);
    return .{
        .kind = kind,
        .min = s.min,
        .max = if (kind != .fixed and s.max <= 0) std.math.floatMax(f32) else s.max,
        .fraction = s.fraction,
        .extra = s.extra,
        .weight = if (s.weight <= 0) 1 else s.weight,
    };
}

fn scrollbar(b: *const c.fx_ui_scrollbar) layout.Scrollbar {
    return .{
        .width = if (b.width > 0) b.width else 6,
        .corner_radius = if (b.corner_radius > 0) b.corner_radius else 3,
        .thumb_color = if (zero(b.thumb_color)) .bytes(128, 128, 128, 128) else col(b.thumb_color),
        .track_color = if (zero(b.track_color)) null else col(b.track_color),
        .min_thumb_size = if (b.min_thumb_size > 0) b.min_thumb_size else 20,
        .hide_after_seconds = if (b.hide_after_seconds > 0) b.hide_after_seconds else null,
    };
}

fn rotation(r: ?*const c.fx_ui_rotation) ?layout.Rotation {
    const x = r orelse return null;
    return .{ .radians = x.radians, .pivot = vec(x.pivot), .flip_x = x.flip_x, .flip_y = x.flip_y };
}

fn trampoline(context: ?*anyopaque, event: layout.Callback.Event) void {
    const call: *const c.fx_ui_callback = @ptrCast(@alignCast(context.?));
    const e: c.fx_ui_event = .{
        .id = event.id,
        .pointer = .{ .position = .{ .x = event.pointer.position.x, .y = event.pointer.position.y }, .state = @intFromEnum(event.pointer.state) },
        .on_target = event.on_target,
    };
    call.call.?(call.context, &e);
}

fn callback(self: *Handle, cb: c.fx_ui_callback) ?layout.Callback {
    if (cb.call == null) return null;
    const kept = gpa.create(c.fx_ui_callback) catch @panic("oom");
    kept.* = cb;
    self.calls.append(gpa, cb) catch @panic("oom");
    return .{ .context = kept, .call = trampoline };
}

fn image(i: *const c.fx_ui_image) layout.Image {
    const whole = i.source.x == 0 and i.source.y == 0 and i.source.width == 0 and i.source.height == 0;
    return .{
        .texture = i.texture,
        .background_color = col(i.background_color),
        .source = if (whole) .init(0, 0, 1, 1) else .init(i.source.x, i.source.y, i.source.width, i.source.height),
        .tint = if (zero(i.tint)) .white else col(i.tint),
        .nine_slice = if (i.nine_slice) |n| .{
            .source_left = n.*.source_left,
            .source_right = n.*.source_right,
            .source_top = n.*.source_top,
            .source_bottom = n.*.source_bottom,
            .border = pad(n.*.border),
        } else null,
    };
}

fn declaration(self: *Handle, d: *const c.fx_ui_declaration) layout.Declaration {
    const widths = d.border.width;
    const bordered = widths.left != 0 or widths.right != 0 or widths.top != 0 or widths.bottom != 0;
    const positions = [_]layout.BorderPosition{ .inside, .middle, .outside };
    return .{
        .id = opt(d.id),
        .width = sizing(d.width),
        .height = sizing(d.height),
        .padding = pad(d.padding),
        .gap = d.gap,
        .align_x = @enumFromInt(d.align_x),
        .align_y = @enumFromInt(d.align_y),
        .direction = @enumFromInt(d.direction),
        .wrap = d.wrap,
        .wrap_gap = d.wrap_gap,
        .contain = if (d.contain != 0) d.contain else null,
        .cover = if (d.cover != 0) d.cover else null,
        .background_color = col(d.background_color),
        .gradient = if (d.gradient) |g| .{ .to = col(g.*.to), .toward = @enumFromInt(g.*.toward) } else null,
        .corner_radius = corners(d.corner_radius),
        .border = if (bordered) .{
            .color = col(d.border.color),
            .width = .{ .left = widths.left, .right = widths.right, .top = widths.top, .bottom = widths.bottom },
            .position = positions[d.border.position],
        } else null,
        .shadow = if (d.shadow.color.a != 0) .{ .color = col(d.shadow.color), .blur = d.shadow.blur, .offset = vec(d.shadow.offset), .spread = d.shadow.spread } else null,
        .clip = .{
            .horizontal = d.clip.horizontal,
            .vertical = d.clip.vertical,
            .no_drag_scroll = d.clip.no_drag_scroll,
            .scroll_x = d.clip.scroll_x,
            .scroll_y = d.clip.scroll_y,
            .scrollbar = if (d.clip.scrollbar) |b| scrollbar(b) else null,
        },
        .cursor = if (d.cursor == 0) null else @enumFromInt(d.cursor - 1),
        .floating = if (d.floating) |f| .{
            .attach = @enumFromInt(f.*.attach),
            .to = opt(f.*.to),
            .anchor = .{
                .element_x = @enumFromInt(f.*.anchor.element_x),
                .element_y = @enumFromInt(f.*.anchor.element_y),
                .parent_x = @enumFromInt(f.*.anchor.parent_x),
                .parent_y = @enumFromInt(f.*.anchor.parent_y),
            },
            .fractions = if (f.*.fractions) |r| .{ .element_x = r.*.element_x, .element_y = r.*.element_y, .target_x = r.*.target_x, .target_y = r.*.target_y } else null,
            .offset = vec(f.*.offset),
            .z_index = f.*.z_index,
            .clip = @enumFromInt(f.*.clip),
            .keep_on_screen = f.*.keep_on_screen,
        } else null,
        .on_hover = callback(self, d.on_hover),
        .on_press = callback(self, d.on_press),
        .on_release = callback(self, d.on_release),
        .on_focus = callback(self, d.on_focus),
        .on_unfocus = callback(self, d.on_unfocus),
        .image = if (d.image) |i| image(i) else null,
        .custom = if (d.custom != 0) d.custom else null,
        .rotate = rotation(d.rotate),
        .rotate_shape = rotation(d.rotate_shape),
        .scale = if (d.scale) |s| .{ .factor = s.*.factor, .pivot = vec(s.*.pivot) } else null,
        .opacity = if (d.ink) |i| i.*.opacity else 1,
        .tint = if (d.ink) |i| (if (zero(i.*.tint)) Color.white else col(i.*.tint)) else .white,
        .capture = d.capture,
        .passthrough = d.passthrough,
        .preserve_focus = d.preserve_focus,
        .focus = if (d.focus) |f| .{
            .tab_index = if (f.*.numbered) f.*.tab_index else null,
            .up = opt(f.*.up),
            .down = opt(f.*.down),
            .left = opt(f.*.left),
            .right = opt(f.*.right),
            .next = opt(f.*.next),
            .previous = opt(f.*.previous),
            .tab_stop = !f.*.not_a_tab_stop,
            .keys = @enumFromInt(f.*.keys),
        } else null,
        .z_index = d.z_index,
    };
}

fn style(s: *const c.fx_ui_text_style) fui.TextStyle {
    return .{
        .color = if (zero(s.color)) .white else col(s.color),
        .outline = if (s.outline.width != 0) .{ .color = col(s.outline.color), .width = s.outline.width } else null,
        .font_size = if (s.font_size == 0) 16 else s.font_size,
        .letter_spacing = s.letter_spacing,
        .line_height = s.line_height,
        .wrap = @enumFromInt(s.wrap),
        .alignment = @enumFromInt(s.alignment),
        .font = s.font,
    };
}

// ---- Lifecycle and declaring ------------------------------------------------

export fn fx_ui_create() ?*c.fx_ui {
    const self = gpa.create(Handle) catch return null;
    self.* = .{ .ui = .init(gpa) };
    return @ptrCast(self);
}
export fn fx_ui_destroy(p: ?*c.fx_ui) void {
    const self = h(p);
    self.ui.deinit();
    self.commands.deinit(gpa);
    self.effects.deinit(gpa);
    self.calls.deinit(gpa);
    gpa.destroy(self);
}
export fn fx_ui_set_monospace(p: ?*c.fx_ui, advance: f32, spacing: f32) void {
    if (advance == 0.5 and spacing == 1.25) return h(p).ui.setMeasurer(.monospace(0.5, 1.25));
    if (advance == 0.5 and spacing == 1.0) return h(p).ui.setMeasurer(.monospace(0.5, 1.0));
    @panic("the shim knows monospace (0.5, 1.25) and (0.5, 1.0)");
}
export fn fx_ui_begin(p: ?*c.fx_ui, s: c.fx_ui_surface) void {
    h(p).ui.begin(.{ .size = .{ .width = s.width, .height = s.height }, .scale = s.scale, .safe_area = pad(s.safe_area) });
}
export fn fx_ui_open(p: ?*c.fx_ui, d: *const c.fx_ui_declaration) void {
    const self = h(p);
    self.ui.open(declaration(self, d));
}
export fn fx_ui_close(p: ?*c.fx_ui) void {
    h(p).ui.close();
}
export fn fx_ui_empty(p: ?*c.fx_ui, d: *const c.fx_ui_declaration) void {
    const self = h(p);
    self.ui.empty(declaration(self, d));
}
export fn fx_ui_text(p: ?*c.fx_ui, t: c.fx_ui_str, s: *const c.fx_ui_text_style) void {
    h(p).ui.text(str(t), style(s));
}
export fn fx_ui_markup(p: ?*c.fx_ui, t: c.fx_ui_str, s: *const c.fx_ui_text_style) void {
    h(p).ui.markup(str(t), style(s));
}
export fn fx_ui_rich_text(p: ?*c.fx_ui, t: c.fx_ui_str, s: *const c.fx_ui_text_style, o: *const c.fx_ui_rich) void {
    if (o.find_picture != null) @panic("the shim draws no pictures");
    h(p).ui.richText(str(t), style(s), .{
        .bold_font = if (o.has_bold_font) o.bold_font else null,
        .visible = if (o.limited) o.visible else null,
    });
}
export fn fx_ui_text_input(p: ?*c.fx_ui, d: *const c.fx_ui_declaration, f: *const c.fx_ui_field) void {
    const self = h(p);
    self.ui.textInput(declaration(self, d), .{
        .placeholder = str(f.placeholder),
        .max_length = if (f.max_length == 0) null else f.max_length,
        .password = f.password,
        .multiline = f.multiline,
        .drag_select = f.drag_select,
        .markup = f.markup,
        .font_size = if (f.font_size == 0) 16 else f.font_size,
        .text_color = if (zero(f.text_color)) .white else col(f.text_color),
        .placeholder_color = if (zero(f.placeholder_color)) .bytes(128, 128, 128, 255) else col(f.placeholder_color),
        .cursor_color = if (zero(f.cursor_color)) .white else col(f.cursor_color),
        .selection_color = if (zero(f.selection_color)) .bytes(69, 130, 181, 128) else col(f.selection_color),
        .line_height = f.line_height,
        .scrollbar = if (f.scrollbar) |b| scrollbar(b) else null,
    });
}

fn cycle(x: fui.markup.Cycle) c.fx_ui_cycle {
    return .{ .width = x.width, .frequency = x.frequency, .amplitude = x.amplitude, .phase = x.phase };
}

fn effect(e: fui.markup.Effect) c.fx_ui_effect {
    var out = std.mem.zeroes(c.fx_ui_effect);
    switch (e) {
        .wave => |w| {
            out.kind = c.FX_UI_WAVE;
            out.as.wave = .{ .cycle = cycle(w.cycle), .direction = w.direction };
        },
        .pulse => |x| {
            out.kind = c.FX_UI_PULSE;
            out.as.pulse = cycle(x);
        },
        .swing => |x| {
            out.kind = c.FX_UI_SWING;
            out.as.swing = cycle(x);
        },
        .jitter => |j| {
            out.kind = c.FX_UI_JITTER;
            out.as.jitter = .{ .radius = .{ .x = j.radius.x, .y = j.radius.y }, .rotation = j.rotation };
        },
        .transform => |t| {
            out.kind = c.FX_UI_TRANSFORM;
            out.as.transform = .{ .translate = .{ .x = t.translate.x, .y = t.translate.y }, .scale = .{ .x = t.scale.x, .y = t.scale.y }, .rotate = t.rotate };
        },
        .gradient => |g| {
            out.kind = c.FX_UI_GRADIENT;
            out.as.gradient.speed = g.speed;
            out.as.gradient.count = g.count;
            for (g.stops[0..g.count], 0..) |stop, i| out.as.gradient.stops[i] = .{ .at = stop.at, .color = ccol(stop.color) };
        },
        .reveal => |r| {
            out.kind = c.FX_UI_REVEAL;
            out.as.reveal = .{ .kind = @intFromEnum(r.kind), .out = r.out, .speed = r.speed, .trail = r.trail, .delay = r.delay, .clock = r.clock };
        },
    }
    return out;
}

export fn fx_ui_end(p: ?*c.fx_ui, out: *[*c]const c.fx_ui_command, count: *usize) c_int {
    const self = h(p);
    self.commands.clearRetainingCapacity();
    self.effects.clearRetainingCapacity();
    out.* = self.commands.items.ptr;
    count.* = 0;
    const list = self.ui.end() catch |err| return switch (err) {
        error.OutOfMemory => c.FX_UI_OUT_OF_MEMORY,
        error.ElementLeftOpen => c.FX_UI_ELEMENT_LEFT_OPEN,
        error.NothingToClose => c.FX_UI_NOTHING_TO_CLOSE,
        error.TooDeep => c.FX_UI_TOO_DEEP,
        error.RatioOnBothAxes => c.FX_UI_RATIO_ON_BOTH_AXES,
    };
    self.last = list;
    for (list) |command| {
        var o = std.mem.zeroes(c.fx_ui_command);
        o.box = cbox(command.bounding_box);
        const t = command.transform;
        o.transform = .{ .x_axis = .{ .x = t.x_axis.x, .y = t.x_axis.y }, .y_axis = .{ .x = t.y_axis.x, .y = t.y_axis.y }, .origin = .{ .x = t.origin.x, .y = t.origin.y } };
        o.id = command.id;
        o.z_index = command.z_index;
        switch (command.config) {
            .none => o.kind = c.FX_UI_COMMAND_NONE,
            .scissor_start => o.kind = c.FX_UI_COMMAND_SCISSOR_START,
            .scissor_end => o.kind = c.FX_UI_COMMAND_SCISSOR_END,
            .shadow => |s| {
                o.kind = c.FX_UI_COMMAND_SHADOW;
                o.as.shadow = .{ .color = ccol(s.color), .blur = s.blur, .corner_radius = ccorners(s.corner_radius), .caster = cbox(s.caster), .caster_radius = ccorners(s.caster_radius) };
            },
            .rectangle => |r| {
                o.kind = c.FX_UI_COMMAND_RECTANGLE;
                o.as.rectangle.color = ccol(r.color);
                o.as.rectangle.has_gradient = r.gradient != null;
                if (r.gradient) |g| o.as.rectangle.gradient = .{ .to = ccol(g.to), .toward = @intFromEnum(g.toward) };
                o.as.rectangle.corner_radius = ccorners(r.corner_radius);
            },
            .border => |b| {
                o.kind = c.FX_UI_COMMAND_BORDER;
                const positions = [_]u8{ c.FX_UI_BORDER_OUTSIDE, c.FX_UI_BORDER_MIDDLE, c.FX_UI_BORDER_INSIDE };
                o.as.border = .{ .color = ccol(b.color), .width = cpad(b.width), .corner_radius = ccorners(b.corner_radius), .position = positions[@intFromEnum(b.position)] };
            },
            .text => |x| {
                o.kind = c.FX_UI_COMMAND_TEXT;
                o.as.text.text = x.text.ptr;
                o.as.text.len = @intCast(x.text.len);
                o.as.text.first = x.first;
                o.as.text.color = ccol(x.color);
                o.as.text.font_size = x.font_size;
                o.as.text.letter_spacing = x.letter_spacing;
                o.as.text.line_height = x.line_height;
                o.as.text.font = x.font;
                o.as.text.has_outline = x.outline != null;
                o.as.text.silhouette = x.silhouette;
                if (x.outline) |line| o.as.text.outline = .{ .color = ccol(line.color), .width = line.width };
                // Pointers set once every effect is in place.
                o.as.text.effects = @ptrFromInt(self.effects.items.len + 1);
                o.as.text.effect_count = @intCast(x.effects.len);
                for (x.effects) |e| self.effects.append(gpa, effect(e)) catch return c.FX_UI_OUT_OF_MEMORY;
            },
            .image => |i| {
                o.kind = c.FX_UI_COMMAND_IMAGE;
                o.as.image.background_color = ccol(i.background_color);
                o.as.image.corner_radius = ccorners(i.corner_radius);
                o.as.image.texture = i.texture;
                o.as.image.source = cbox(i.source);
                o.as.image.tint = ccol(i.tint);
                o.as.image.has_nine_slice = i.nine_slice != null;
                if (i.nine_slice) |n| o.as.image.nine_slice = .{ .source_left = n.source_left, .source_right = n.source_right, .source_top = n.source_top, .source_bottom = n.source_bottom, .border = cpad(n.border) };
            },
            .custom => |x| {
                o.kind = c.FX_UI_COMMAND_CUSTOM;
                o.as.custom = .{ .data = x.data, .tint = ccol(x.tint) };
            },
        }
        self.commands.append(gpa, o) catch return c.FX_UI_OUT_OF_MEMORY;
    }
    for (self.commands.items) |*o| if (o.kind == c.FX_UI_COMMAND_TEXT) {
        o.as.text.effects = self.effects.items.ptr + (@intFromPtr(o.as.text.effects) - 1);
    };
    out.* = self.commands.items.ptr;
    count.* = self.commands.items.len;
    return c.FX_UI_OK;
}

export fn fx_ui_identify(name: c.fx_ui_str) u32 {
    return @truncate(std.hash.Wyhash.hash(0xF1D00000001, str(name)));
}

// ---- Input ------------------------------------------------------------------

export fn fx_ui_tick(p: ?*c.fx_ui, dt: f32) void {
    h(p).ui.tick(dt);
}
export fn fx_ui_set_pointer(p: ?*c.fx_ui, x: f32, y: f32, down: bool) void {
    h(p).ui.setPointer(x, y, down);
}
export fn fx_ui_set_shift(p: ?*c.fx_ui, held: bool) void {
    h(p).ui.setShift(held);
}
export fn fx_ui_set_touch(p: ?*c.fx_ui, touch: bool) void {
    h(p).ui.setTouch(touch);
}
export fn fx_ui_scroll_hovered(p: ?*c.fx_ui, dx: f32, dy: f32) bool {
    return h(p).ui.scrollHovered(dx, dy);
}
export fn fx_ui_scroll_by(p: ?*c.fx_ui, name: c.fx_ui_str, dx: f32, dy: f32) void {
    h(p).ui.scrollBy(str(name), dx, dy);
}
export fn fx_ui_scroll_to(p: ?*c.fx_ui, name: c.fx_ui_str, x: f32, y: f32) void {
    h(p).ui.scrollTo(str(name), x, y);
}
export fn fx_ui_scroll_of(p: ?*c.fx_ui, name: c.fx_ui_str, out: *c.fx_ui_scroll) bool {
    const s = h(p).ui.scrollOf(str(name)) orelse return false;
    out.* = .{
        .position = .{ .x = s.position.x, .y = s.position.y },
        .content = .{ .width = s.content.width, .height = s.content.height },
        .viewport = .{ .width = s.viewport.width, .height = s.viewport.height },
        .scroll_x = s.scroll_x,
        .scroll_y = s.scroll_y,
    };
    return true;
}
export fn fx_ui_dragging_content(p: ?*c.fx_ui) bool {
    return h(p).ui.draggingContent();
}
export fn fx_ui_dragging_scrollbar(p: ?*c.fx_ui) bool {
    return h(p).ui.draggingScrollbar();
}
export fn fx_ui_hovered(p: ?*c.fx_ui) bool {
    return h(p).ui.hovered();
}
export fn fx_ui_pressed(p: ?*c.fx_ui) bool {
    return h(p).ui.pressed();
}
export fn fx_ui_just_pressed(p: ?*c.fx_ui) bool {
    return h(p).ui.justPressed();
}
export fn fx_ui_just_released(p: ?*c.fx_ui) bool {
    return h(p).ui.justReleased();
}
export fn fx_ui_focused(p: ?*c.fx_ui) bool {
    return h(p).ui.focused();
}
export fn fx_ui_is_pointer_over(p: ?*c.fx_ui, name: c.fx_ui_str) bool {
    return h(p).ui.isPointerOver(str(name));
}
export fn fx_ui_is_pointer_within(p: ?*c.fx_ui, name: c.fx_ui_str) bool {
    return h(p).ui.isPointerWithin(str(name));
}
export fn fx_ui_is_element_pressed(p: ?*c.fx_ui, name: c.fx_ui_str) bool {
    return h(p).ui.isElementPressed(str(name));
}
export fn fx_ui_is_element_released(p: ?*c.fx_ui, name: c.fx_ui_str) bool {
    return h(p).ui.isElementReleased(str(name));
}
export fn fx_ui_is_focused(p: ?*c.fx_ui, name: c.fx_ui_str) bool {
    return h(p).ui.isFocused(str(name));
}
export fn fx_ui_box_of(p: ?*c.fx_ui, name: c.fx_ui_str, out: *c.fx_ui_box) bool {
    out.* = cbox(h(p).ui.boxOf(str(name)) orelse return false);
    return true;
}
export fn fx_ui_wants_pointer(p: ?*c.fx_ui) bool {
    return h(p).ui.wantsPointer();
}
export fn fx_ui_wants_keyboard(p: ?*c.fx_ui) bool {
    return h(p).ui.wantsKeyboard();
}
export fn fx_ui_holds_every_key(p: ?*c.fx_ui) bool {
    return h(p).ui.holdsEveryKey();
}
export fn fx_ui_pointer_over(p: ?*c.fx_ui, count: *usize) [*c]const u32 {
    const over = h(p).ui.pointerOver();
    count.* = over.len;
    return over.ptr;
}
export fn fx_ui_cursor(p: ?*c.fx_ui) u8 {
    return @as(u8, @intFromEnum(h(p).ui.cursor())) + 1;
}
export fn fx_ui_set_cursor(p: ?*c.fx_ui, shape: u8) void {
    h(p).ui.setCursor(if (shape == 0) null else @enumFromInt(shape - 1));
}
export fn fx_ui_caret(p: ?*c.fx_ui, out: *c.fx_ui_box) bool {
    out.* = cbox(h(p).ui.caret() orelse return false);
    return true;
}

// ---- Focus ------------------------------------------------------------------

export fn fx_ui_set_focus(p: ?*c.fx_ui, name: c.fx_ui_str) void {
    h(p).ui.setFocus(str(name));
}
export fn fx_ui_clear_focus(p: ?*c.fx_ui) void {
    h(p).ui.clearFocus();
}
export fn fx_ui_focus_id(p: ?*c.fx_ui) u32 {
    return h(p).ui.focus;
}
export fn fx_ui_navigate(p: ?*c.fx_ui, way: u8) bool {
    if (way > 5) return false;
    return h(p).ui.navigate(@enumFromInt(way));
}
export fn fx_ui_navigable(p: ?*c.fx_ui) bool {
    return h(p).ui.navigable();
}
export fn fx_ui_hold_navigation(p: ?*c.fx_ui, way: u8) void {
    h(p).ui.holdNavigation(if (way > 5) null else @enumFromInt(way));
}
export fn fx_ui_stepped(p: ?*c.fx_ui) u8 {
    return if (h(p).ui.stepped()) |way| @intFromEnum(way) else 255;
}
export fn fx_ui_set_repeat(p: ?*c.fx_ui, delay: f32, interval: f32) void {
    h(p).ui.setRepeat(.{ .delay = delay, .interval = interval });
}
export fn fx_ui_set_activate(p: ?*c.fx_ui, down: bool) void {
    h(p).ui.setActivate(down);
}

// ---- Typing -----------------------------------------------------------------

export fn fx_ui_text_action(p: ?*c.fx_ui, a: c.fx_ui_action) c.fx_ui_str {
    const ti = fui.text_input;
    const action: ti.Action = switch (a.kind) {
        c.FX_UI_EDIT_MOVE => .{ .move = .{ .to = @enumFromInt(a.to), .select = a.select } },
        c.FX_UI_EDIT_BACKSPACE => .backspace,
        c.FX_UI_EDIT_DELETE => .delete,
        c.FX_UI_EDIT_BACKSPACE_WORD => .backspace_word,
        c.FX_UI_EDIT_DELETE_WORD => .delete_word,
        c.FX_UI_EDIT_SELECT_ALL => .select_all,
        c.FX_UI_EDIT_COPY => .copy,
        c.FX_UI_EDIT_CUT => .cut,
        c.FX_UI_EDIT_PASTE => .{ .paste = str(a.text) },
        c.FX_UI_EDIT_SUBMIT => .submit,
        c.FX_UI_EDIT_UNDO => .undo,
        c.FX_UI_EDIT_REDO => .redo,
        else => return .{ .ptr = null, .len = 0 },
    };
    const taken = h(p).ui.textAction(action) orelse return .{ .ptr = null, .len = 0 };
    return .{ .ptr = taken.ptr, .len = taken.len };
}
export fn fx_ui_type_text(p: ?*c.fx_ui, t: c.fx_ui_str) void {
    h(p).ui.typeText(str(t));
}
export fn fx_ui_text_value_of(p: ?*c.fx_ui, name: c.fx_ui_str, out: *c.fx_ui_str) bool {
    const v = h(p).ui.textValueOf(str(name)) orelse return false;
    out.* = .{ .ptr = v.ptr, .len = v.len };
    return true;
}
export fn fx_ui_set_text_value(p: ?*c.fx_ui, name: c.fx_ui_str, v: c.fx_ui_str) void {
    h(p).ui.setTextValue(str(name), str(v));
}
export fn fx_ui_text_changed(p: ?*c.fx_ui, name: c.fx_ui_str) bool {
    return h(p).ui.textChanged(str(name));
}
export fn fx_ui_text_submitted(p: ?*c.fx_ui, name: c.fx_ui_str) bool {
    return h(p).ui.textSubmitted(str(name));
}
export fn fx_ui_focused_edit(p: ?*c.fx_ui, out: *c.fx_ui_edit_view) bool {
    const e = h(p).ui.focusedEdit() orelse return false;
    const value = e.value();
    const shown = e.shown();
    out.* = .{ .value = .{ .ptr = value.ptr, .len = value.len }, .shown = .{ .ptr = shown.ptr, .len = shown.len }, .cursor = e.cursor, .anchor = e.anchor orelse std.math.maxInt(usize) };
    return true;
}
export fn fx_ui_replace_focused_text(p: ?*c.fx_ui, t: c.fx_ui_str, start: usize, end: usize) void {
    h(p).ui.replaceFocusedText(str(t), start, end);
}
export fn fx_ui_submit_focused(p: ?*c.fx_ui) void {
    h(p).ui.submitFocused();
}
export fn fx_ui_spills(p: ?*c.fx_ui, into: [*c]c.fx_ui_spill, capacity: usize) usize {
    var found: [64]Ui.Spill = undefined;
    const got = h(p).ui.spills(found[0..@min(capacity, found.len)]);
    for (got, 0..) |s, i| into[i] = .{ .id = s.id, .text = .{ .ptr = s.text.ptr, .len = s.text.len }, .over_x = s.over_x, .over_y = s.over_y, .box = cbox(s.box), .within = cbox(s.within) };
    return got.len;
}

// ---- Colours ----------------------------------------------------------------

export fn fx_ui_hex(rgb: u32) c.fx_ui_color {
    return ccol(Color.hex(@truncate(rgb)));
}
export fn fx_ui_bytes(r: u8, g: u8, b: u8, a: u8) c.fx_ui_color {
    return ccol(Color.bytes(r, g, b, a));
}
export fn fx_ui_hsv(hue: f32, s: f32, v: f32, a: f32) c.fx_ui_color {
    return ccol(Color.hsv(hue, s, v, a));
}
export fn fx_ui_oklch(l: f32, chroma: f32, hue: f32) c.fx_ui_color {
    return ccol(Color.oklch(l, chroma, hue));
}
export fn fx_ui_lerp(a: c.fx_ui_color, b: c.fx_ui_color, t: f32) c.fx_ui_color {
    return ccol(col(a).lerp(col(b), t));
}
export fn fx_ui_to_hsv(x: c.fx_ui_color, out: *[3]f32) void {
    out.* = col(x).toHsv();
}
export fn fx_ui_parse_color(t: c.fx_ui_str) c.fx_ui_color {
    return ccol(fui.markup.parseColor(str(t)));
}
export fn fx_ui_cycle_at(x: c.fx_ui_cycle, seconds: f64, index: f32) f32 {
    const zig: fui.markup.Cycle = .{ .width = x.width, .frequency = x.frequency, .amplitude = x.amplitude, .phase = x.phase };
    return zig.at(seconds, index);
}

// ---- Colour picker ----------------------------------------------------------

const Picker = fui.ColorPicker;

fn pstate(s: *const c.fx_ui_picker_state) Picker.State {
    return .{ .hue = s.hue, .saturation = s.saturation, .value = s.value, .alpha = s.alpha, .mode = @enumFromInt(s.mode), .held = @enumFromInt(s.held), .before = col(s.before) };
}
fn cstate(s: Picker.State) c.fx_ui_picker_state {
    return .{ .hue = s.hue, .saturation = s.saturation, .value = s.value, .alpha = s.alpha, .mode = @intFromEnum(s.mode), .held = @intFromEnum(s.held), .before = ccol(s.before) };
}
export fn fx_ui_picker_style_default() c.fx_ui_picker_style {
    const s: Picker.Style = .{};
    return .{ .font_size = s.font_size, .text = ccol(s.text), .dim = ccol(s.dim), .field = ccol(s.field), .border = ccol(s.border), .accent = ccol(s.accent), .checker = ccol(s.checker), .radius = s.radius };
}
export fn fx_ui_picker_options_default() c.fx_ui_picker_options {
    return .{ .id = .{ .ptr = "color-picker", .len = 12 }, .size = 180, .alpha = true, .style = fx_ui_picker_style_default(), .has_wheel_image = false, .wheel_image = 0, .swatches = null, .swatch_count = 0, .square_name = .{ .ptr = null, .len = 0 }, .wheel_name = .{ .ptr = null, .len = 0 } };
}
export fn fx_ui_picker_state_of(x: c.fx_ui_color) c.fx_ui_picker_state {
    return cstate(.init(col(x)));
}
export fn fx_ui_picker_color(s: *const c.fx_ui_picker_state) c.fx_ui_color {
    return ccol(pstate(s).color());
}
export fn fx_ui_picker(p: ?*c.fx_ui, s: *c.fx_ui_picker_state, o: *const c.fx_ui_picker_options) bool {
    var state = pstate(s);
    const st = o.style;
    const swatches: []const Color = if (o.swatch_count == 0) &.{} else @as([*]const Color, @ptrCast(o.swatches))[0..o.swatch_count];
    const changed = Picker.picker(&h(p).ui, &state, .{
        .id = str(o.id),
        .size = o.size,
        .alpha = o.alpha,
        .style = .{ .font_size = st.font_size, .text = col(st.text), .dim = col(st.dim), .field = col(st.field), .border = col(st.border), .accent = col(st.accent), .checker = col(st.checker), .radius = st.radius },
        .wheel_image = if (o.has_wheel_image) o.wheel_image else null,
        .swatches = swatches,
    });
    s.* = cstate(state);
    return changed;
}
export fn fx_ui_hex_of(out: *[10]u8, x: c.fx_ui_color) usize {
    var buffer: [16]u8 = undefined;
    const text = Picker.hexOf(&buffer, col(x));
    @memcpy(out[0..text.len], text);
    out[text.len] = 0;
    return text.len;
}
export fn fx_ui_wheel_pixels(side: u32, into: [*]u8) void {
    Picker.wheelPixels(side, into[0 .. @as(usize, side) * side * 4]);
}

// ---- The CPU renderer, for the raster trace --------------------------------

const render = @import("render");
const raster = render.raster;
const Atlas = render.Atlas;
const font = @import("fluxion_font");

const Traced = struct {
    faces: [2]font.Font,
    renderer: raster.Renderer,
    images: [1]raster.Image,
};

export fn trace_raster_create(regular: [*]const u8, regular_len: usize, emoji: [*]const u8, emoji_len: usize, picture: [*]const u32, iw: u32, ih: u32) ?*Traced {
    const t = gpa.create(Traced) catch return null;
    t.faces = .{ font.Font.init(regular[0..regular_len]) catch return null, font.Font.init(emoji[0..emoji_len]) catch return null };
    t.renderer = raster.Renderer.init(gpa, &t.faces[0]) catch return null;
    t.renderer.setFaces(&.{ &t.faces[0], &t.faces[1] }) catch return null;
    t.renderer.setFallbacks(&.{1}) catch return null;
    t.images = .{.{ .pixels = picture[0 .. @as(usize, iw) * ih], .width = iw, .height = ih }};
    t.renderer.setImages(&t.images);
    return t;
}

export fn trace_raster_draw(t: *Traced, p: ?*c.fx_ui, list: [*c]const c.fx_ui_command, count: usize, pixels: [*]u32, w: u32, ht: u32, time: f64, region: bool) c_int {
    _ = list;
    _ = count;
    t.renderer.setTime(time);
    var target = raster.Target.init(pixels[0 .. @as(usize, w) * ht], w, ht);
    if (region) target.region = .{ .x0 = 20, .y0 = 30, .x1 = 250, .y1 = 170 };
    t.renderer.draw(target, h(p).last, .{ .r = 0.05, .g = 0.06, .b = 0.07, .a = 1 }) catch return 1;
    return 0;
}

export fn trace_atlas(t: *Traced, codepoints: [*]const u32, n: usize, size: u16, pixels: [*]u8, side: u32, entries: [*]f32) c_int {
    var atlas = Atlas.init(gpa, side, side) catch return 1;
    defer atlas.deinit();
    for (codepoints[0..n], 0..) |cp, k| {
        const slot: u16 = if (cp >= 0x1F000) 1 else 0;
        const face = &t.faces[slot];
        const e = atlas.glyph(face, slot, face.glyphFor(@intCast(cp)), size) catch |err| return if (err == error.AtlasFull) 100 else 2;
        const o = entries[k * 10 ..][0..10];
        o.* = .{ e.u0, e.v0, e.u1, e.v1, @floatFromInt(e.width), @floatFromInt(e.height), @floatFromInt(e.left), @floatFromInt(e.top), e.advance, if (e.colored) 1 else 0 };
    }
    @memcpy(pixels[0 .. @as(usize, side) * side * 4], atlas.pixels);
    return 0;
}

export fn trace_raster_destroy(t: *Traced) void {
    t.renderer.deinit();
    gpa.destroy(t);
}

// The GPU renderer's frame, built with no device: its instances and batches.
const Gpu = render.rhi.Renderer;
const atlas_id: u32 = 0xFFFF_FFFF;

var gpu: ?Gpu = null;
var gpu_textures: [8]@FieldType(Gpu, "atlas_texture") = undefined;
var batch_words: std.ArrayList(u32) = .empty;

export fn trace_batch(t: *Traced, p: ?*c.fx_ui, list: [*c]const c.fx_ui_command, count: usize, w: f32, ht: f32, time: f64, textures: [*]const u32, texture_count: usize, out_instances: *[*]const f32, instance_count: *usize, out_batches: *[*]const u32, batch_count: *usize) c_int {
    if (gpu == null) {
        var faces: std.ArrayList(*const font.Font) = .empty;
        faces.appendSlice(gpa, &.{ &t.faces[0], &t.faces[1] }) catch return 1;
        var fallbacks: std.ArrayList(u16) = .empty;
        fallbacks.append(gpa, 1) catch return 1;
        gpu = .{
            .gpa = gpa,
            .device = undefined,
            .faces = faces,
            .fallbacks = fallbacks,
            .atlas = Atlas.init(gpa, 1024, 1024) catch return 1,
            .atlas_texture = .{ .id = atlas_id },
            .sampler = undefined,
            .shader = undefined,
            .pipeline = undefined,
            .quad = undefined,
            .instance_buffer = undefined,
            .instance_capacity = 1024,
            .frame_buffer = undefined,
            .instances = .empty,
            .batches = .empty,
            .clips = .empty,
        };
    }
    const g = &gpu.?;
    _ = list;
    _ = count;
    for (0..texture_count) |k| gpu_textures[k] = .{ .id = textures[k] };
    g.textures = gpu_textures[0..texture_count];
    g.time = time;
    g.build(h(p).last, .{ .width = w, .height = ht }) catch |err| return if (err == error.AtlasFull) 100 else 2;
    batch_words.clearRetainingCapacity();
    for (g.batches.items) |b| {
        const has_texture = b.texture != null and b.texture.?.id != atlas_id;
        const r = b.scissor orelse @TypeOf(g.clips.items[0]){ .x = 0, .y = 0, .width = 0, .height = 0 };
        batch_words.appendSlice(gpa, &.{ b.first, b.count, @intFromBool(b.scissor != null), @bitCast(r.x), @bitCast(r.y), r.width, r.height, @intFromBool(has_texture), if (has_texture) b.texture.?.id else 0, b.custom orelse 0xFFFF_FFFF }) catch return 1;
    }
    out_instances.* = @ptrCast(g.instances.items.ptr);
    instance_count.* = g.instances.items.len;
    out_batches.* = batch_words.items.ptr;
    batch_count.* = g.batches.items.len;
    return 0;
}
