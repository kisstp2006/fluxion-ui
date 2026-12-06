// SPDX-License-Identifier: BSD-2-Clause

//! Frames of an interface at 1k and 10k elements, the pointer and the keys
//! going into one, and the glyph atlas the renderers draw text from, timed.
//!
//!   zig build bench                              timings, printed
//!   zig build bench -- --out ui.json             and written as fluxion-bench-v1
//!   zig build bench -- --only frame              the cases whose name has "frame" in it
//!   zig build bench -- --fonts /usr/share/fonts/truetype/dejavu
//!
//! A frame is the whole of what a program does with this library each
//! frame: `begin`, every element declared, `end` - fit, grow and shrink,
//! position and emit. The interface is a list of rows in a scrolling panel
//! under a toolbar, as an inspector or a file list is, its words measured
//! by the monospaced measurer so that no font is in the figures. The
//! `-one-changed` frame differs from the last in one row's words: a frame
//! here lays out everything whatever changed, and the pair says how much a
//! frame that redid only the row would save.
//!
//! The atlas cases are `src/render/Atlas.zig` filled from a system font read
//! as the program runs - never kept in this repository - and are skipped
//! when this machine has none.

const std = @import("std");
const builtin = @import("builtin");
const ui_lib = @import("fluxion_ui");
const font = @import("fluxion_font");
const Atlas = @import("ui_atlas");

const Allocator = std.mem.Allocator;
const Io = std.Io;
const Ui = ui_lib.Ui;

/// Each round runs an operation enough times to take at least this long.
const min_round_ns = 30 * std.time.ns_per_ms;
const max_rounds = 64;

const surface_width = 1920;
const surface_height = 1080;

pub fn main(init: std.process.Init) !void {
    const gpa = init.gpa;
    const io = init.io;
    const arena = init.arena.allocator();
    const args = try init.minimal.args.toSlice(arena);

    var fonts_dir: []const u8 = switch (builtin.os.tag) {
        .windows => "C:/Windows/Fonts",
        .macos => "/System/Library/Fonts/Supplemental",
        else => "/usr/share/fonts/truetype/dejavu",
    };
    var out_path: ?[]const u8 = null;
    var rounds: usize = 9;
    var only: ?[]const u8 = null;
    var i: usize = 1;
    while (i < args.len) : (i += 1) {
        const a = args[i];
        const value = if (i + 1 < args.len) args[i + 1] else "";
        if (std.mem.eql(u8, a, "--out")) {
            out_path = value;
            i += 1;
        } else if (std.mem.eql(u8, a, "--fonts")) {
            fonts_dir = value;
            i += 1;
        } else if (std.mem.eql(u8, a, "--only")) {
            only = value;
            i += 1;
        } else if (std.mem.eql(u8, a, "--rounds")) {
            rounds = std.math.clamp(try std.fmt.parseInt(usize, value, 10), 1, max_rounds);
            i += 1;
        } else if (std.mem.eql(u8, a, "--quick")) {
            rounds = 5;
        } else {
            std.debug.print("unknown argument: {s}\n", .{a});
            return error.BadArgument;
        }
    }

    var stdout_buffer: [4096]u8 = undefined;
    var stdout: Io.File.Writer = .init(.stdout(), io, &stdout_buffer);
    const out = &stdout.interface;
    defer out.flush() catch {};

    var bench: Bench = .{ .arena = arena, .io = io, .rounds = rounds, .only = only, .out = out };
    try bench.header();

    var prng = std.Random.DefaultPrng.init(0x01_F2A3_5EED);
    const random = prng.random();

    // ------------------------------------------------------------- frames
    inline for (.{ 1_000, 10_000 }) |target| {
        const k = target / 1000;
        const rows = try makeRows(arena, random, rowsFor(target));

        // Boxes only: the solver and nothing else.
        {
            const name = std.fmt.comptimePrint("frame-boxes-{d}k", .{k});
            var op: Frame = try .init(gpa, rows, .boxes);
            defer op.deinit();
            if (try bench.measure(name, &op)) |t| try addFrame(&bench, name, t, &op);
        }
        // Words in the rows, measured and wrapped.
        {
            const name = std.fmt.comptimePrint("frame-text-{d}k", .{k});
            var op: Frame = try .init(gpa, rows, .text);
            defer op.deinit();
            if (try bench.measure(name, &op)) |t| try addFrame(&bench, name, t, &op);
        }
        // The same, one row's words different each frame.
        {
            const name = std.fmt.comptimePrint("frame-text-{d}k-one-changed", .{k});
            var op: Frame = try .init(gpa, rows, .text);
            defer op.deinit();
            op.change_one = true;
            if (try bench.measure(name, &op)) |t| try addFrame(&bench, name, t, &op);
        }
        // A `Ui` made for the frame and let go: every array grown from
        // nothing, as the first frame of a screen opened is.
        {
            const name = std.fmt.comptimePrint("frame-text-{d}k-cold", .{k});
            var op: ColdFrame = .{ .gpa = gpa, .rows = rows };
            if (try bench.measure(name, &op)) |t| try bench.add(name, t, 0, "\"elements\": {d}, \"ns_per_element\": {d:.1}", .{ op.elements, per(t.ns_median, op.elements) });
        }
    }

    // ------------------------------------------------------------- input
    {
        const rows = try makeRows(arena, random, rowsFor(10_000));
        var frame: Frame = try .init(gpa, rows, .text);
        defer frame.deinit();
        try frame.run();

        // Where the pointer is, found among last frame's boxes: what each
        // mouse move costs before any frame is laid out.
        var points: [64][2]f32 = undefined;
        for (&points) |*p| p.* = .{ random.float(f32) * surface_width, random.float(f32) * surface_height };
        var hit: PointerMoves = .{ .ui = &frame.ui, .points = &points };
        if (try bench.measure("input-pointer-move-10k", &hit)) |t| {
            try bench.add("input-pointer-move-10k", t, 0, "\"elements\": {d}, \"moves\": {d}, \"ns_per_move\": {d:.1}", .{ frame.elements, points.len, per(t.ns_median, points.len) });
        }

        // A move and the frame after it, the button held and let go: hover
        // and press worked out as a frame is.
        var clicks: PointerFrames = .{ .frame = &frame, .points = &points };
        if (try bench.measure("input-pointer-frame-10k", &clicks)) |t| {
            try bench.add("input-pointer-frame-10k", t, 0, "\"elements\": {d}, \"frames\": {d}, \"ns_per_frame\": {d:.0}", .{ frame.elements, points.len, per(t.ns_median, points.len) });
        }
    }
    {
        // A key typed into a field of a 1k form and taken back, a frame
        // after each.
        const rows = try makeRows(arena, random, rowsFor(1_000));
        var frame: Frame = try .init(gpa, rows, .text);
        defer frame.deinit();
        frame.field = true;
        try frame.run();
        frame.ui.setFocus("field");
        try frame.run();
        var typing: Typing = .{ .frame = &frame };
        if (try bench.measure("input-typing-1k", &typing)) |t| {
            try bench.add("input-typing-1k", t, 0, "\"elements\": {d}, \"frames\": 2, \"ns_per_keystroke\": {d:.0}, \"focused\": {}", .{ frame.elements, per(t.ns_median, 2), frame.ui.wantsKeyboard() });
        }
    }

    // ------------------------------------------------------------- atlas
    if (try readFirst(arena, io, fonts_dir, &.{ "segoeui.ttf", "arial.ttf", "DejaVuSans.ttf", "Arial.ttf" })) |file| {
        var face = try font.Font.initMember(file.bytes, 0);
        var ascii: std.ArrayList(u16) = .empty;
        for (0x21..0x7F) |cp| if (face.has(@intCast(cp))) try ascii.append(arena, face.glyphFor(@intCast(cp)));

        var atlas: Atlas = try .init(gpa, 1024, 1024);
        defer atlas.deinit();
        var fill: FillAtlas = .{ .atlas = &atlas, .face = &face, .glyphs = ascii.items, .size = 16 };
        if (try bench.measure("atlas-fill-ascii-16px", &fill)) |t| try addAtlas(&bench, "atlas-fill-ascii-16px", t, &atlas, ascii.items.len, file.name);

        // Every glyph already there: what a frame of text costs the atlas.
        var lookups: LookUp = .{ .atlas = &atlas, .face = &face, .glyphs = ascii.items, .size = 16 };
        if (try bench.measure("atlas-lookup-ascii-16px", &lookups)) |t| {
            try bench.add("atlas-lookup-ascii-16px", t, 0, "\"glyphs\": {d}, \"ns_per_glyph\": {d:.1}", .{ ascii.items.len, per(t.ns_median, ascii.items.len) });
        }
    } else try bench.skip("atlas-*-ascii-16px", "no text font");

    if (try readFirst(arena, io, fonts_dir, &.{ "msyh.ttc", "simsun.ttc", "NotoSansCJK-Regular.ttc" })) |file| {
        var face = try font.Font.initMember(file.bytes, 0);
        var glyphs: std.ArrayList(u16) = .empty;
        var cp: u21 = 0x4E00;
        while (glyphs.items.len < 3000 and cp <= 0x9FFF) : (cp += 1) {
            if (face.has(cp)) try glyphs.append(arena, face.glyphFor(cp));
        }
        var atlas: Atlas = try .init(gpa, 2048, 2048);
        defer atlas.deinit();
        var fill: FillAtlas = .{ .atlas = &atlas, .face = &face, .glyphs = glyphs.items, .size = 24 };
        if (try bench.measure("atlas-rebuild-cjk-3000-24px", &fill)) |t| try addAtlas(&bench, "atlas-rebuild-cjk-3000-24px", t, &atlas, glyphs.items.len, file.name);
    } else try bench.skip("atlas-rebuild-cjk-3000-24px", "no CJK font");

    if (out_path) |path| try bench.writeJson(gpa, path, "ui");
}

// -------------------------------------------------------------------------
// The interface
// -------------------------------------------------------------------------

/// What one row says.
const Row = struct {
    label: []const u8,
    value: []const u8,
};

/// Elements a row declares: the row, an icon, the label, a spacer, the
/// value, and a button with its word.
const elements_per_row = 7;
/// The root, the toolbar with its eight buttons and their words, the panel.
const elements_besides_rows = 1 + 1 + 16 + 1;

fn rowsFor(elements: usize) usize {
    return (elements - elements_besides_rows) / elements_per_row;
}

const words = [_][]const u8{
    "position", "rotation", "scale",  "visible", "material", "texture", "shadow",   "layer",
    "opacity",  "anchor",   "margin", "pivot",   "collider", "mass",    "friction", "script",
};

fn makeRows(arena: Allocator, random: std.Random, n: usize) ![]Row {
    const rows = try arena.alloc(Row, n);
    for (rows) |*row| {
        row.label = try std.fmt.allocPrint(arena, "{s} {s}", .{ words[random.uintLessThan(usize, words.len)], words[random.uintLessThan(usize, words.len)] });
        row.value = try std.fmt.allocPrint(arena, "{d:.3}", .{random.float(f32) * 1000});
    }
    return rows;
}

const Content = enum { boxes, text };

const text_style: ui_lib.TextStyle = .{ .font_size = 14, .color = .hex(0xE0E0E0) };

/// A frame of the interface, and the `Ui` it is laid out in, kept between
/// frames as a program keeps it.
const Frame = struct {
    ui: Ui,
    rows: []const Row,
    content: Content,
    /// Each frame one row says something else.
    change_one: bool = false,
    /// A text input named "field" over the rows.
    field: bool = false,
    count: u64 = 0,
    elements: usize = 0,
    commands: usize = 0,
    changed: [32]u8 = undefined,

    fn init(gpa: Allocator, rows: []const Row, content: Content) !Frame {
        var ui: Ui = .init(gpa);
        ui.setMeasurer(.monospace(0.5, 1.25));
        return .{ .ui = ui, .rows = rows, .content = content };
    }

    fn deinit(self: *Frame) void {
        self.ui.deinit();
    }

    fn run(self: *Frame) !void {
        self.count += 1;
        const drawn = try declare(&self.ui, self.rows, self.content, self.field, if (self.change_one) self.changedRow() else null);
        self.elements = self.ui.elements.items.len;
        self.commands = drawn.len;
        std.mem.doNotOptimizeAway(drawn.ptr);
    }

    fn changedRow(self: *Frame) Changed {
        const index = self.count % self.rows.len;
        const label = std.fmt.bufPrint(&self.changed, "changed {d}", .{self.count}) catch unreachable;
        return .{ .index = index, .label = label };
    }
};

const Changed = struct { index: usize, label: []const u8 };

fn declare(ui: *Ui, rows: []const Row, content: Content, field: bool, changed: ?Changed) ![]const ui_lib.RenderCommand {
    ui.begin(.init(surface_width, surface_height));
    ui.open(.{ .width = .grow, .height = .grow, .direction = .top_to_bottom, .background_color = .hex(0x1E1E1E) });
    {
        ui.open(.{ .width = .grow, .height = .fixed(36), .padding = .xy(8, 4), .gap = 6, .align_y = .center, .background_color = .hex(0x2B2B2B) });
        defer ui.close();
        for (words[0..8]) |w| {
            ui.open(.{ .padding = .xy(10, 4), .background_color = .hex(0x3C3C3C), .corner_radius = .all(4) });
            defer ui.close();
            wordsOrBox(ui, content, w, 64);
        }
    }
    if (field) ui.textInput(.{ .id = "field", .width = .fixed(400), .height = .fixed(24) }, .{ .placeholder = "type here", .font_size = 14 });
    {
        ui.open(.{ .id = "panel", .width = .grow, .height = .grow, .direction = .top_to_bottom, .padding = .all(4), .gap = 1, .clip = .scrollY });
        defer ui.close();
        for (rows, 0..) |row, k| {
            ui.open(.{ .width = .grow, .padding = .xy(6, 3), .gap = 8, .align_y = .center, .background_color = if (k % 2 == 0) .hex(0x252526) else .hex(0x2D2D30) });
            defer ui.close();
            ui.empty(.{ .width = .fixed(16), .height = .fixed(16), .background_color = .hex(0x569CD6), .corner_radius = .all(3) });
            const words_here = if (changed) |c| (if (c.index == k) c.label else row.label) else row.label;
            wordsOrBox(ui, content, words_here, 160);
            ui.empty(.{ .width = .grow });
            wordsOrBox(ui, content, row.value, 80);
            ui.open(.{ .padding = .xy(8, 2), .background_color = .hex(0x0E639C), .corner_radius = .all(3) });
            wordsOrBox(ui, content, "Edit", 32);
            ui.close();
        }
    }
    ui.close();
    return ui.end();
}

/// Words, or a box as wide as words would be.
fn wordsOrBox(ui: *Ui, content: Content, text: []const u8, width: f32) void {
    switch (content) {
        .text => ui.text(text, text_style),
        .boxes => ui.empty(.{ .width = .fixed(width), .height = .fixed(18), .background_color = .hex(0x808080) }),
    }
}

fn addFrame(bench: *Bench, name: []const u8, t: Timing, frame: *const Frame) !void {
    try bench.add(name, t, 0, "\"elements\": {d}, \"commands\": {d}, \"ns_per_element\": {d:.1}", .{ frame.elements, frame.commands, per(t.ns_median, frame.elements) });
}

const ColdFrame = struct {
    gpa: Allocator,
    rows: []const Row,
    elements: usize = 0,

    fn run(self: *ColdFrame) !void {
        var ui: Ui = .init(self.gpa);
        defer ui.deinit();
        ui.setMeasurer(.monospace(0.5, 1.25));
        const drawn = try declare(&ui, self.rows, .text, false, null);
        self.elements = ui.elements.items.len;
        std.mem.doNotOptimizeAway(drawn.ptr);
    }
};

const PointerMoves = struct {
    ui: *Ui,
    points: []const [2]f32,

    fn run(self: *PointerMoves) !void {
        for (self.points) |p| self.ui.setPointer(p[0], p[1], false);
        std.mem.doNotOptimizeAway(self.ui.pointerOver().len);
    }
};

const PointerFrames = struct {
    frame: *Frame,
    points: []const [2]f32,

    fn run(self: *PointerFrames) !void {
        for (self.points, 0..) |p, k| {
            self.frame.ui.setPointer(p[0], p[1], k % 8 == 0);
            try self.frame.run();
        }
    }
};

const Typing = struct {
    frame: *Frame,

    fn run(self: *Typing) !void {
        self.frame.ui.typeText("x");
        try self.frame.run();
        _ = self.frame.ui.textAction(.backspace);
        try self.frame.run();
    }
};

// -------------------------------------------------------------------------
// The atlas
// -------------------------------------------------------------------------

const FillAtlas = struct {
    atlas: *Atlas,
    face: *const font.Font,
    glyphs: []const u16,
    size: u16,

    fn run(self: *FillAtlas) !void {
        self.atlas.clear();
        for (self.glyphs) |g| {
            const entry = try self.atlas.glyph(self.face, 0, g, self.size);
            std.mem.doNotOptimizeAway(entry.u0);
        }
    }
};

const LookUp = struct {
    atlas: *Atlas,
    face: *const font.Font,
    glyphs: []const u16,
    size: u16,

    fn run(self: *LookUp) !void {
        for (self.glyphs) |g| {
            const entry = try self.atlas.glyph(self.face, 0, g, self.size);
            std.mem.doNotOptimizeAway(entry.u0);
        }
    }
};

fn addAtlas(bench: *Bench, name: []const u8, t: Timing, atlas: *const Atlas, glyphs: usize, font_name: []const u8) !void {
    try bench.add(name, t, @as(u64, atlas.width) * atlas.height * 4, "\"glyphs\": {d}, \"ns_per_glyph\": {d:.1}, \"glyphs_per_s\": {d:.0}, \"atlas\": \"{d}x{d}\", \"font\": \"{s}\"", .{
        glyphs, per(t.ns_median, glyphs), 1e9 / per(t.ns_median, glyphs), atlas.width, atlas.height, font_name,
    });
}

const FontFile = struct { name: []const u8, bytes: []const u8 };

/// The first of `names` in `dir` that can be read, or null.
fn readFirst(arena: Allocator, io: Io, dir: []const u8, names: []const []const u8) !?FontFile {
    for (names) |name| {
        const path = try std.fmt.allocPrint(arena, "{s}/{s}", .{ dir, name });
        const bytes = Io.Dir.cwd().readFileAlloc(io, path, arena, .limited(64 << 20)) catch continue;
        return .{ .name = name, .bytes = bytes };
    }
    return null;
}


// -------------------------------------------------------------------------
// Timing and the fluxion-bench-v1 file
// -------------------------------------------------------------------------

const Timing = struct { ns_median: u64, ns_p95: u64, iters: u64 };

const Result = struct {
    case: []const u8,
    timing: Timing,
    bytes: u64,
    /// More figures, as JSON members without the braces.
    extra: []const u8,
};

fn per(ns: u64, n: u64) f64 {
    return @as(f64, @floatFromInt(ns)) / @as(f64, @floatFromInt(@max(n, 1)));
}

fn spreadPct(t: Timing) f64 {
    if (t.ns_median == 0) return 0;
    return 100 * (@as(f64, @floatFromInt(t.ns_p95)) - @as(f64, @floatFromInt(t.ns_median))) / @as(f64, @floatFromInt(t.ns_median));
}

fn nanosSince(io: Io, start: Io.Timestamp) u64 {
    const elapsed = start.durationTo(Io.Timestamp.now(io, .awake));
    return @intCast(elapsed.nanoseconds);
}

const Bench = struct {
    arena: Allocator,
    io: Io,
    rounds: usize,
    only: ?[]const u8,
    out: *Io.Writer,
    results: std.ArrayList(Result) = .empty,

    fn header(self: *Bench) !void {
        try self.out.print("{s:<46}{s:>12}{s:>12}{s:>8}\n", .{ "case", "median", "p95", "spread" });
        try self.out.flush();
    }

    /// Whether `--only` leaves the case in.
    fn wants(self: *const Bench, name: []const u8) bool {
        const o = self.only orelse return true;
        return std.mem.indexOf(u8, name, o) != null;
    }

    /// Times `op.run()`: once to warm up, once to see how many make a round
    /// of `min_round_ns`, then `rounds` rounds of that many. Null when
    /// `--only` leaves the case out.
    fn measure(self: *Bench, name: []const u8, op: anytype) !?Timing {
        if (!self.wants(name)) return null;
        try op.run();
        const start = Io.Timestamp.now(self.io, .awake);
        try op.run();
        const once = @max(nanosSince(self.io, start), 1);
        const reps: u64 = @max(1, (min_round_ns + once - 1) / once);

        var samples: [max_rounds]u64 = undefined;
        for (samples[0..self.rounds]) |*sample| {
            const t = Io.Timestamp.now(self.io, .awake);
            for (0..reps) |_| try op.run();
            sample.* = nanosSince(self.io, t) / reps;
        }
        const s = samples[0..self.rounds];
        std.mem.sort(u64, s, {}, std.sort.asc(u64));
        const p95_index = @min(s.len - 1, (s.len * 95 + 99) / 100 - 1);
        return .{ .ns_median = s[s.len / 2], .ns_p95 = s[p95_index], .iters = reps * self.rounds };
    }

    fn add(self: *Bench, name: []const u8, t: Timing, bytes: u64, comptime extra_fmt: []const u8, extra_args: anytype) !void {
        const extra = try std.fmt.allocPrint(self.arena, extra_fmt, extra_args);
        try self.results.append(self.arena, .{ .case = name, .timing = t, .bytes = bytes, .extra = extra });
        try self.out.print("{s:<46}{d:>9.3} ms{d:>9.3} ms{d:>7.1}%  {s}\n", .{
            name, @as(f64, @floatFromInt(t.ns_median)) / 1e6, @as(f64, @floatFromInt(t.ns_p95)) / 1e6, spreadPct(t), extra,
        });
        try self.out.flush();
    }

    fn skip(self: *Bench, name: []const u8, why: []const u8) !void {
        try self.out.print("{s:<46} skipped: {s}\n", .{ name, why });
    }

    fn writeJson(self: *Bench, gpa: Allocator, path: []const u8, lib: []const u8) !void {
        var j: Io.Writer.Allocating = .init(gpa);
        defer j.deinit();
        const w = &j.writer;
        try w.print("{{\"schema\": \"fluxion-bench-v1\", \"lib\": \"{s}\", \"machine\": {{\"cpu\": \"{s}\", \"arch\": \"{s}\", \"os\": \"{s}\"}}, \"optimize\": \"{s}\", \"rounds\": {d},\n \"results\": [\n", .{
            lib, builtin.cpu.model.name, @tagName(builtin.cpu.arch), @tagName(builtin.os.tag), @tagName(builtin.mode), self.rounds,
        });
        for (self.results.items, 0..) |r, k| {
            try w.print("  {{\"lib\": \"{s}\", \"case\": \"{s}\", \"better\": \"lower\", \"ns_median\": {d}, \"ns_p95\": {d}, \"bytes\": {d}, \"iters\": {d}, \"extra\": {{\"spread_pct\": {d:.2}{s}{s}}}}}{s}\n", .{
                lib,                     r.case, r.timing.ns_median, r.timing.ns_p95, r.bytes, r.timing.iters, spreadPct(r.timing),
                if (r.extra.len > 0) ", " else "", r.extra, if (k + 1 < self.results.items.len) "," else "",
            });
        }
        try w.writeAll(" ]}\n");
        try Io.Dir.cwd().writeFile(self.io, .{ .sub_path = path, .data = j.written() });
        try self.out.print("wrote {s}\n", .{path});
    }
};
