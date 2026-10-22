// SPDX-License-Identifier: BSD-2-Clause

//! A renderer: `[]const RenderCommand` in, pixels out, through
//! [Fluxion RHI](https://github.com/kisstp2006/fluxion-rhi).
//!
//! **One instanced draw for the whole frame.** Every rectangle, every border
//! and every glyph is the same unit quad under a different set of per-instance
//! numbers, and the fragment shader decides what it is looking at. A window
//! full of interface is one draw call, and adding a thousand more boxes to it
//! is still one.
//!
//! That works because the things a UI draws are the same thing:
//!
//!   * A **rectangle** is a rounded box, filled.
//!   * A **border** is a rounded box with a smaller rounded box cut out of it,
//!     each side as wide as it was asked to be.
//!   * A **glyph** is a rectangle whose alpha comes from the atlas.
//!   * A **shadow** is a rounded box with its edge softened, and the box of
//!     the element casting it cut out.
//!
//! So there is one pipeline, one shader, one texture and one buffer, and the
//! only thing that breaks a batch is a scissor rectangle - which a UI changes
//! a handful of times a frame, not a thousand.
//!
//! ```zig
//! var renderer: Renderer = try .init(gpa, &device, &face);
//! defer renderer.deinit();
//!
//! try renderer.draw(.{ .surface = surface }, .init(1280, 720), try ui.end(), .black);
//! try device.present(surface);
//! ```
//!
//! Nothing here is required. The seam is `commands.RenderCommand`, and a
//! program with its own renderer ignores this file entirely - see the README.

const std = @import("std");
const testing = std.testing;
const Allocator = std.mem.Allocator;

const rhi = @import("fluxion_rhi");
const font = @import("fluxion_font");
const ui = @import("fluxion_ui");
// Named with a suffix because `shader` below is the handle the device gives
// back, and one of the two had to give way.
const shader_mod = @import("fluxion_shader");

const Atlas = @import("Atlas.zig");
// What this renderer and the CPU one (`raster.zig`) agree on: the animated
// text arithmetic and the nine-slice split, written once so the two cannot
// drift apart.
const common = @import("common.zig");

pub const Error = rhi.types.Error || Atlas.Error || shader_mod.Error;

/// One quad's worth of per-instance data.
///
/// `extern` because it goes into a vertex buffer with a `memcpy` and the
/// attribute offsets below are byte offsets into exactly this.
pub const Instance = extern struct {
    /// Where it goes, in pixels from the top left.
    rect: [4]f32,
    color: [4]f32,
    /// Top-left, top-right, bottom-right, bottom-left.
    radii: [4]f32,
    /// The corners of the glyph in the atlas, for text and pictures. For a
    /// shape, which way it fades. For a shadow, the box of the element that
    /// casts it - its middle relative to the quad's middle, and its half
    /// size - which it is not drawn under.
    uv: [4]f32,
    /// Where the quad ends up, if something turned it: the two axes of the
    /// motion, as (x.x, x.y, y.x, y.y). The identity for almost everything.
    ///
    /// Only the *position* goes through it. The distance field is still
    /// measured in the box's own frame, which is why a turned rounded corner
    /// is still a rounded corner and its edge is still one pixel wide - a
    /// rigid motion cannot stretch either.
    motion: [4]f32,

    /// Non-zero for a border, whose widths are in `fade`; zero fills the
    /// whole box. For a shadow, the deviation of its blur.
    border: f32,
    /// What the fragment shader is looking at: `Kind`, as a float because
    /// that is what a vertex attribute is. A number rather than three
    /// pipelines, because three pipelines would be three draw calls and a
    /// state change between every label and the box behind it.
    textured: f32,
    /// Where the origin lands after `motion`. Beside `border` and `textured`
    /// so the three of them are one `float4` attribute rather than two.
    origin: [2]f32,
    /// The colour a shape fades to, along the corner coordinate its `uv`
    /// weighs: (1, 0) across, (0, 1) down. For a border, its four widths -
    /// left, top, right, bottom. For a shadow, its caster's corner radii.
    fade: [4]f32 = @splat(0),

    /// The five things one quad can be.
    pub const Kind = struct {
        /// A rectangle or a border: the rounded-box distance field, filled.
        pub const shape: f32 = 0;
        /// A glyph: its coverage - the atlas's alpha - in `color`. A colour
        /// glyph drawn this way is its silhouette.
        pub const glyph: f32 = 1;
        /// A picture: all four channels of a texture, tinted by `color` and
        /// cut to the same rounded box a rectangle would be.
        pub const image: f32 = 2;
        /// A colour glyph - an emoji - in its own colours, premultiplied in
        /// the atlas, with only `color`'s alpha applied.
        pub const color_glyph: f32 = 3;
        /// A shadow: the rounded box's distance field through a soft edge,
        /// cut out under its caster.
        pub const shadow: f32 = 4;
    };
};

/// What a frame tells the shader. Sixteen bytes, `std140`.
const Frame = extern struct {
    viewport: [4]f32,
};

/// A run of instances drawn under one scissor rectangle, with one texture.
const Batch = struct {
    first: u32,
    count: u32,
    scissor: ?rhi.types.Rect,
    /// What to bind at slot zero, or null for the glyph atlas.
    ///
    /// The second thing that breaks a batch, after the scissor. A shape needs
    /// no texture and joins whichever batch it lands in; text needs the
    /// atlas; a picture needs its own. Interfaces that draw their icons from
    /// one sheet stay one draw call, which is the whole reason the source
    /// rectangle exists.
    texture: ?rhi.types.Texture = null,
    /// The command the program draws here itself, by its place in the list:
    /// a batch of no instances, where `drawWith` hands over. See
    /// `CustomDraw`.
    custom: ?u32 = null,
};

/// What draws a frame's `custom` commands: the program's own drawing, handed
/// the target between two of the renderer's passes.
///
/// The renderer ends its pass and submits what it has drawn so far, calls
/// `draw` for the command - which begins and ends passes of its own, into
/// the same target, loading what is there - and begins its own again after,
/// so everything declared after the element is drawn over it.
pub const CustomDraw = struct {
    context: ?*anyopaque = null,
    draw: *const fn (
        context: ?*anyopaque,
        command: ui.RenderCommand,
        /// The clip the command is under, in the target's pixels, or null.
        scissor: ?rhi.types.Rect,
        target: rhi.types.RenderTarget,
        size: ui.Dimensions,
    ) anyerror!void,
};

const quad_vertices = [8]f32{ 0, 0, 1, 0, 0, 1, 1, 1 };

pub const Renderer = struct {
    gpa: Allocator,
    device: *rhi.Device,
    /// What a text command's `font` is an index into, the default first. The
    /// faces are borrowed; the table is this renderer's own. See `setFaces`.
    faces: std.ArrayList(*const font.Font),
    /// The slots in `faces` a run falls back on, in order, for an emoji or a
    /// character its own face has not got. See `setFallbacks`.
    fallbacks: std.ArrayList(u16) = .empty,

    atlas: Atlas,
    atlas_texture: rhi.types.Texture,
    /// What an image command's number means. Borrowed, and must outlive the
    /// frame it is drawn in. See `setTextures`.
    textures: []const rhi.types.Texture = &.{},

    /// What the animated text styles are animated against. See `setTime`.
    time: f64 = 0,
    /// When each named reveal started, by the hash of its name.
    ///
    /// A `type` or `fade` runs from the first frame it is seen on, so it has
    /// to be remembered somewhere - and two runs sharing an `id` share a
    /// start, which is what the name is for. Never swept: the names are
    /// written in the program's own strings, so there is a fixed number of
    /// them however long it runs.
    clocks: std.AutoHashMapUnmanaged(u32, f64) = .empty,
    sampler: rhi.types.Sampler,

    shader: rhi.types.Shader,
    pipeline: rhi.types.Pipeline,
    quad: rhi.types.Buffer,
    instance_buffer: rhi.types.Buffer,
    instance_capacity: u32,
    frame_buffer: rhi.types.Buffer,

    instances: std.ArrayList(Instance),
    batches: std.ArrayList(Batch),
    /// The scissor rectangles currently open, innermost last.
    clips: std.ArrayList(rhi.types.Rect),

    /// How many instances the buffer starts with. It grows when a frame needs
    /// more; it never shrinks, because a UI that once drew a thousand boxes
    /// will draw them again.
    const initial_instances: u32 = 1024;

    /// How big the glyph atlas is. One texture, and 1024 square holds a few
    /// alphabets at the sizes an interface uses.
    const atlas_size: u32 = 1024;

    /// Make a renderer that draws every run in `face`. A program with more
    /// than one font says so afterwards, with `setFaces`.
    pub fn init(gpa: Allocator, device: *rhi.Device, face: *const font.Font) Error!Renderer {
        var faces: std.ArrayList(*const font.Font) = .empty;
        errdefer faces.deinit(gpa);
        try faces.append(gpa, face);

        var atlas: Atlas = try .init(gpa, atlas_size, atlas_size);
        errdefer atlas.deinit();

        const atlas_texture = try device.createTexture(.{
            .width = atlas_size,
            .height = atlas_size,
            // Four bytes a pixel: a letter is coverage in the alpha, drawn
            // in the instance's colour, and an emoji is its own colours.
            .format = .rgba8_unorm,
            .label = "fluxion-ui glyphs",
        });
        errdefer device.destroyTexture(atlas_texture);

        const sampler = try device.createSampler(.linear);
        errdefer device.destroySampler(sampler);

        // One source, every backend's language: GLSL for OpenGL, GLSL ES
        // for WebGL and HLSL for Direct3D. Compiling it here rather than
        // shipping hand-written translations is what stops the same shader
        // existing three times in this repository and drifting apart.
        var log: std.Io.Writer.Allocating = .init(gpa);
        defer log.deinit();

        var module = shader_mod.compile(gpa, shader_source, &log.writer) catch |err| {
            // Logged rather than swallowed: the alternative to a message
            // with a line and a caret under it is a blank window, and a
            // blank window is the hardest thing in graphics to look at.
            // Through `std.log` rather than `std.debug.print`, which has
            // nowhere to print in a browser and does not compile for one;
            // a program there points `std.log` at the console.
            std.log.err("fluxion-ui shader:\n{s}", .{log.written()});
            return err;
        };
        defer module.deinit();

        const shader = try device.createShader(.{
            .glsl = .{ .vertex = module.glsl.vertex, .fragment = module.glsl.fragment },
            .glsl_es = .{ .vertex = module.glsl_es.vertex, .fragment = module.glsl_es.fragment },
            .hlsl = .{ .vertex = module.hlsl.vertex, .fragment = module.hlsl.fragment },
            .spirv = .{ .vertex = module.spirv.vertex, .fragment = module.spirv.fragment },
            .label = "fluxion-ui",
        });
        errdefer device.destroyShader(shader);

        const pipeline = try device.createPipeline(.{
            .shader = shader,
            .buffers = &.{
                .{ .stride = @sizeOf(f32) * 2 },
                .{ .stride = @sizeOf(Instance), .step = .instance },
            },
            .attributes = &.{
                .{ .location = 0, .format = .float2, .offset = 0, .buffer = 0 },
                .{ .location = 1, .format = .float4, .offset = @offsetOf(Instance, "rect"), .buffer = 1 },
                .{ .location = 2, .format = .float4, .offset = @offsetOf(Instance, "color"), .buffer = 1 },
                .{ .location = 3, .format = .float4, .offset = @offsetOf(Instance, "radii"), .buffer = 1 },
                .{ .location = 4, .format = .float4, .offset = @offsetOf(Instance, "uv"), .buffer = 1 },
                .{ .location = 5, .format = .float4, .offset = @offsetOf(Instance, "border"), .buffer = 1 },
                .{ .location = 6, .format = .float4, .offset = @offsetOf(Instance, "motion"), .buffer = 1 },
                .{ .location = 7, .format = .float4, .offset = @offsetOf(Instance, "fade"), .buffer = 1 },
            },
            .topology = .triangle_strip,
            // Straight alpha, because that is what a colour written as
            // `0xRRGGBB` with an alpha beside it means.
            .blend = .alpha,
            .uniform_blocks = &.{"Frame"},
            .textures = &.{"u_atlas"},
            .label = "fluxion-ui",
        });
        errdefer device.destroyPipeline(pipeline);

        const quad = try device.createBuffer(.{
            .kind = .vertex,
            .size = @sizeOf(@TypeOf(quad_vertices)),
            .data = std.mem.asBytes(&quad_vertices),
            .label = "fluxion-ui quad",
        });
        errdefer device.destroyBuffer(quad);

        const instance_buffer = try device.createBuffer(.{
            .kind = .vertex,
            .size = @sizeOf(Instance) * initial_instances,
            .dynamic = true,
            .label = "fluxion-ui instances",
        });
        errdefer device.destroyBuffer(instance_buffer);

        const frame_buffer = try device.createBuffer(.{
            .kind = .uniform,
            .size = @sizeOf(Frame),
            .dynamic = true,
            .label = "fluxion-ui frame",
        });
        errdefer device.destroyBuffer(frame_buffer);

        return .{
            .gpa = gpa,
            .device = device,
            .faces = faces,
            .atlas = atlas,
            .atlas_texture = atlas_texture,
            .sampler = sampler,
            .shader = shader,
            .pipeline = pipeline,
            .quad = quad,
            .instance_buffer = instance_buffer,
            .instance_capacity = initial_instances,
            .frame_buffer = frame_buffer,
            .instances = .empty,
            .batches = .empty,
            .clips = .empty,
        };
    }

    /// Say what an image command's texture number means.
    ///
    /// A command carries a number because the layout half has never heard of
    /// a GPU; this is where the number becomes a texture. The slice is
    /// borrowed and has to outlive the frames drawn from it. A number with no
    /// texture behind it draws the background and nothing else, which is a
    /// missing picture rather than a crash.
    pub fn setTextures(self: *Renderer, textures: []const rhi.types.Texture) void {
        self.textures = textures;
    }

    /// Say which fonts text is drawn in: a text command's `font` is an index
    /// into `faces`.
    ///
    /// ```zig
    /// try renderer.setFaces(&.{ &interface_face, &code_face }); // .font = 1 is code
    /// ```
    ///
    /// The first is the default, and a run whose index is past the end is
    /// drawn in it - a font that is not there looks like the wrong font, not
    /// like missing text. An empty table draws no text at all. Until this is
    /// called the table is `init`'s one face. The measurer the layout used
    /// has to measure each run in the same face, or lines break where the
    /// text is not.
    ///
    /// The faces are borrowed and must outlive the frames drawn in them; the
    /// table is copied. A slot that holds a different face from last time,
    /// or none, has its glyphs forgotten, so putting another font at an index
    /// draws that font. A font read again in place keeps its pointer, and
    /// nothing here can see that it changed: say so with `forgetFace`.
    pub fn setFaces(self: *Renderer, faces: []const *const font.Font) Allocator.Error!void {
        // Room first, so a failure leaves the old table as it was.
        try self.faces.ensureTotalCapacity(self.gpa, faces.len);

        for (self.faces.items, 0..) |old, slot| {
            // A `font` index is sixteen bits, so a slot past that holds
            // nothing a command can name.
            if (slot > std.math.maxInt(u16)) break;
            if (slot >= faces.len or faces[slot] != old) self.atlas.forget(@intCast(slot));
        }

        self.faces.clearRetainingCapacity();
        self.faces.appendSliceAssumeCapacity(faces);
    }

    /// Which faces a run falls back on, as slots in the table `setFaces`
    /// gave: tried in order for an emoji, and for a character the run's own
    /// face has no glyph for. Usually the system's emoji fonts. See Fluxion
    /// Font's `fallback` for which one wins.
    pub fn setFallbacks(self: *Renderer, slots: []const u16) Allocator.Error!void {
        self.fallbacks.clearRetainingCapacity();
        try self.fallbacks.appendSlice(self.gpa, slots);
    }

    /// How colour glyphs are drawn: for a font that keeps them as pictures,
    /// what decodes a PNG. See `font.ColorOptions`.
    pub fn setColorOptions(self: *Renderer, options: font.ColorOptions) void {
        self.atlas.color = options;
    }

    /// Forget the glyphs drawn in one face, so they are rasterised again from
    /// whatever that face is now.
    ///
    /// For a font read again in place, which keeps its pointer: `setFaces`
    /// compares pointers and cannot tell. The other faces keep their glyphs.
    /// The room the forgotten ones took is given back the next time the atlas
    /// fills - see `build`.
    pub fn forgetFace(self: *Renderer, slot: u16) void {
        self.atlas.forget(slot);
    }

    /// Which slot a run's `font` index is drawn from: its own, or the first
    /// for an index past the end - whose glyphs are the first face's too,
    /// since that is the face they were drawn in. Null with no faces at all.
    fn slotFor(self: *Renderer, wanted: u16) ?u16 {
        if (self.faces.items.len == 0) return null;
        return if (wanted < self.faces.items.len) wanted else 0;
    }

    /// Say what time it is, in seconds.
    ///
    /// Only the animated markup styles read it, and a program that uses none
    /// of them need never call this. Any clock will do as long as it goes
    /// forwards: seconds since the program started is the usual one.
    pub fn setTime(self: *Renderer, seconds: f64) void {
        self.time = seconds;
    }

    pub fn deinit(self: *Renderer) void {
        self.device.destroyBuffer(self.frame_buffer);
        self.device.destroyBuffer(self.instance_buffer);
        self.device.destroyBuffer(self.quad);
        self.device.destroyPipeline(self.pipeline);
        self.device.destroyShader(self.shader);
        self.device.destroySampler(self.sampler);
        self.clocks.deinit(self.gpa);
        self.device.destroyTexture(self.atlas_texture);
        self.atlas.deinit();
        self.faces.deinit(self.gpa);
        self.fallbacks.deinit(self.gpa);
        self.instances.deinit(self.gpa);
        self.batches.deinit(self.gpa);
        self.clips.deinit(self.gpa);
        self.* = undefined;
    }

    /// Draw a frame's commands into `target`.
    ///
    /// `size` is the target in pixels, and is what the shader turns pixel
    /// coordinates into clip space with - so it must be the size the layout
    /// was given, or everything lands in the wrong place at the right shape.
    ///
    /// A `RenderTarget` rather than a `Surface`, so the same renderer draws
    /// into a texture: that is what a screenshot, a cached panel and this
    /// library's own GPU test all are. **Presenting is the caller's**, because
    /// only a surface can be presented and only the caller knows whether it
    /// wants to.
    pub fn draw(
        self: *Renderer,
        target: rhi.types.RenderTarget,
        size: ui.Dimensions,
        commands: []const ui.RenderCommand,
        /// What to fill the target with first, or **null to draw on top of
        /// what is already there**.
        ///
        /// An interface is not always the first thing in a target. A game
        /// draws its scene and then its interface into one surface, and a
        /// pass that cleared would wipe the scene - so the third layer could
        /// not exist at all. A `Color` still coerces to this on its own, so
        /// nothing that only ever draws an interface has to say anything.
        clear: ?ui.Color,
    ) Error!void {
        // With no program to hand them to, `custom` commands draw nothing,
        // and nothing else can fail but what `Error` names.
        self.drawWith(target, size, commands, clear, null) catch |err| return @errorCast(err);
    }

    /// `draw`, handing each `custom` command to `custom` where it falls in
    /// the frame. See `CustomDraw`.
    pub fn drawWith(
        self: *Renderer,
        target: rhi.types.RenderTarget,
        size: ui.Dimensions,
        commands: []const ui.RenderCommand,
        clear: ?ui.Color,
        custom: ?CustomDraw,
    ) anyerror!void {
        try self.build(commands, size);

        if (self.atlas.dirty) {
            try self.device.updateTexture(self.atlas_texture, self.atlas.pixels, self.atlas.width * 4);
            self.atlas.markClean();
        }

        if (self.instances.items.len > 0) {
            try self.reserve(@intCast(self.instances.items.len));
            try self.device.updateBuffer(
                self.instance_buffer,
                0,
                std.mem.sliceAsBytes(self.instances.items),
            );
        }

        const frame: Frame = .{ .viewport = .{ size.width, size.height, 0, 0 } };
        try self.device.updateBuffer(self.frame_buffer, 0, std.mem.asBytes(&frame));

        var list = try self.beginPass(target, size, clear);

        for (self.batches.items) |batch| {
            if (batch.custom) |index| {
                const drawer = custom orelse continue;
                try list.setScissor(null);
                try list.endPass();
                try self.device.submit();
                try drawer.draw(drawer.context, commands[index], batch.scissor, target, size);
                list = try self.beginPass(target, size, null);
                continue;
            }
            if (batch.count == 0) continue;
            try list.setScissor(batch.scissor);
            try list.setTexture(0, batch.texture orelse self.atlas_texture, self.sampler);
            // A draw has no first-instance field, so a batch starts where its
            // buffer binding says it does. The offset is in bytes, and this
            // is the whole of what makes several scissor regions one buffer.
            try list.setVertexBuffer(1, self.instance_buffer, batch.first * @sizeOf(Instance));
            try list.draw(.{ .vertex_count = 4, .instance_count = batch.count });
        }

        try list.setScissor(null);
        try list.endPass();
        try self.device.submit();
    }

    /// Begin a pass into `target` with everything the batches share bound:
    /// cleared to `clear`, or loading what is there with none.
    fn beginPass(self: *Renderer, target: rhi.types.RenderTarget, size: ui.Dimensions, clear: ?ui.Color) Error!*rhi.CommandList {
        const list = self.device.begin();
        try list.beginPass(.{ .color = .{
            .target = target,
            .load = if (clear == null) .load else .clear,
            .clear_color = if (clear) |colour| colour.array() else .{ 0, 0, 0, 1 },
        } });
        try list.setViewport(.{ .width = size.width, .height = size.height });
        try list.setPipeline(self.pipeline);
        try list.setVertexBuffer(0, self.quad, 0);
        try list.setUniformBuffer(0, self.frame_buffer);
        try list.setTexture(0, self.atlas_texture, self.sampler);
        return list;
    }

    /// Turn the command list into instances and batches.
    ///
    /// Separated from `draw` so a test can look at what would be drawn
    /// without a device that draws anything - which is what the tests at the
    /// bottom of this file do.
    ///
    /// **A frame that does not fit in the atlas empties it and is built
    /// again.** The atlas only ever fills: glyphs at sizes nothing draws any
    /// more stay, and so does the room a forgotten face's took, so a program
    /// that runs long enough would run out on glyphs it will never draw
    /// again and fail every frame after. Emptied, it holds what this frame
    /// needs and nothing else. A frame that does not fit an empty atlas is
    /// too much text for one, and says so rather than going round again.
    pub fn build(self: *Renderer, commands: []const ui.RenderCommand, size: ui.Dimensions) Error!void {
        self.buildOnce(commands, size) catch |err| switch (err) {
            error.AtlasFull => {
                self.atlas.clear();
                try self.buildOnce(commands, size);
            },
            else => return err,
        };
    }

    /// One try at `build`. Starts from nothing, so a second try after the
    /// atlas was emptied leaves none of the first behind.
    fn buildOnce(self: *Renderer, commands: []const ui.RenderCommand, size: ui.Dimensions) Error!void {
        self.instances.clearRetainingCapacity();
        self.batches.clearRetainingCapacity();
        self.clips.clearRetainingCapacity();

        var batch_start: u32 = 0;
        var scissor: ?rhi.types.Rect = null;
        // What this batch has already committed to, or null while it is still
        // only shapes and could go either way.
        var bound: ?rhi.types.Texture = null;

        for (commands, 0..) |command, index| {
            const turn = turnOf(command.transform);
            switch (command.config) {
                .scissor_start => {
                    try self.closeBatch(&batch_start, scissor, bound);
                    const box = command.bounding_box;
                    const wanted = intersect(scissor, box, size);
                    try self.clips.append(self.gpa, wanted);
                    scissor = wanted;
                },
                .scissor_end => {
                    try self.closeBatch(&batch_start, scissor, bound);
                    _ = self.clips.pop();
                    scissor = if (self.clips.items.len > 0)
                        self.clips.items[self.clips.items.len - 1]
                    else
                        null;
                },
                .rectangle => |fill| try self.instances.append(self.gpa, .{
                    .rect = boxArray(command.bounding_box),
                    .color = fill.color.array(),
                    .radii = fill.corner_radius.array(),
                    // A shape samples nothing: its `uv` says which way it fades.
                    .uv = if (fill.gradient) |g| switch (g.toward) {
                        .right => .{ 1, 0, 0, 0 },
                        .down => .{ 0, 1, 0, 0 },
                    } else @splat(0),
                    .motion = turn.motion,
                    .border = 0,
                    .textured = Instance.Kind.shape,
                    .origin = turn.origin,
                    .fade = if (fill.gradient) |g| g.to.array() else fill.color.array(),
                }),
                .shadow => |shade| try self.addShadow(command.bounding_box, shade, turn.motion, turn.origin),
                .border => |line| try self.instances.append(self.gpa, borderInstance(command.bounding_box, line, turn.motion, turn.origin)),
                .text => |run| {
                    if (bound != null and !std.meta.eql(bound.?, self.atlas_texture)) {
                        try self.closeBatch(&batch_start, scissor, bound);
                    }
                    bound = self.atlas_texture;
                    try self.addText(command, run);
                },
                .image => |picture| {
                    // The fill goes down first, in its own instance, because
                    // one quad cannot be both a colour and a picture - and
                    // this way it is the same rectangle path as everything
                    // else rather than a second one in the shader.
                    if (!picture.background_color.invisible()) {
                        try self.instances.append(self.gpa, .{
                            .rect = boxArray(command.bounding_box),
                            .color = picture.background_color.array(),
                            .radii = picture.corner_radius.array(),
                            .uv = @splat(0),
                            .motion = turn.motion,
                            .border = 0,
                            .textured = Instance.Kind.shape,
                            .origin = turn.origin,
                        });
                    }

                    if (picture.texture >= self.textures.len) continue;
                    const wanted = self.textures[picture.texture];
                    if (bound != null and !std.meta.eql(bound.?, wanted)) {
                        try self.closeBatch(&batch_start, scissor, bound);
                    }
                    bound = wanted;

                    if (picture.nine_slice) |slice| {
                        try self.addNineSlice(command.bounding_box, picture, slice, turn.motion, turn.origin);
                    } else try self.instances.append(self.gpa, imageInstance(
                        boxArray(command.bounding_box),
                        .{ picture.source.x, picture.source.y, picture.source.right(), picture.source.bottom() },
                        turn.motion,
                        turn.origin,
                        picture.tint,
                        picture.corner_radius.array(),
                    ));
                },
                .custom => {
                    // Whatever the program draws goes between what came
                    // before and what comes after, so both batches end here.
                    try self.closeBatch(&batch_start, scissor, bound);
                    try self.batches.append(self.gpa, .{
                        .first = batch_start,
                        .count = 0,
                        .scissor = scissor,
                        .custom = @intCast(index),
                    });
                    bound = null;
                },
                .none => {},
            }
        }

        try self.closeBatch(&batch_start, scissor, bound);
    }

    /// The two instance fields a command's transform becomes.
    fn turnOf(transform: ui.geometry.Transform) struct { motion: [4]f32, origin: [2]f32 } {
        return .{
            .motion = .{
                transform.x_axis.x,
                transform.x_axis.y,
                transform.y_axis.x,
                transform.y_axis.y,
            },
            .origin = .{ transform.origin.x, transform.origin.y },
        };
    }

    /// What the effects do to one glyph: `common.move`, against this
    /// renderer's clock and its remembered reveals.
    fn moveGlyph(
        self: *Renderer,
        effects: []const ui.markup.Effect,
        index: f32,
        em: f32,
    ) common.Moved {
        return common.move(self.gpa, &self.clocks, self.time, effects, index, em);
    }

    /// The most faces a run falls back on.
    const max_fallbacks = 7;

    /// One instance per glyph of a line.
    fn addText(self: *Renderer, command: ui.RenderCommand, run: ui.commands.Text) Error!void {
        // The run's own face sets the baseline; each glyph comes from
        // whichever face draws it - its own, or a fallback - with that face's
        // scale and kerning.
        const slot = self.slotFor(run.font) orelse return;
        const face = self.faces.items[slot];

        var chain: [1 + max_fallbacks]*const font.Font = undefined;
        var chain_slots: [1 + max_fallbacks]u16 = undefined;
        chain[0] = face;
        chain_slots[0] = slot;
        var links: usize = 1;
        for (self.fallbacks.items) |fallback| {
            if (links == chain.len) break;
            if (fallback == slot or fallback >= self.faces.items.len) continue;
            chain[links] = self.faces.items[fallback];
            chain_slots[links] = fallback;
            links += 1;
        }

        const turn = turnOf(command.transform);
        const size: u16 = run.font_size;

        // The command's box is the line; the baseline is one ascent down it.
        // A line taller than the font puts half the difference above the
        // text, as CSS's half-leading does, so a label sits in the middle of
        // its line. The baseline goes on a whole pixel: a horizontal stem
        // between two rows is two grey ones.
        const metrics = face.at(@floatFromInt(size));
        var top = command.bounding_box.y;
        if (run.line_height > 0) {
            top += (@as(f32, @floatFromInt(run.line_height)) - (metrics.ascent() - metrics.descent())) / 2;
        }
        const baseline = @round(top + metrics.ascent());
        // Once after every character, as the measurer counts it.
        const spacing: f32 = @floatFromInt(run.letter_spacing);
        var pen = command.bounding_box.x;
        var previous: ?font.fallback.Placed = null;

        const em: f32 = @floatFromInt(size);
        // Effects count characters - an emoji sequence is one - from the
        // start of the whole run.
        var at: u32 = run.first;
        var cluster: ?u32 = null;

        var glyphs: font.fallback.Glyphs = .init(chain[0..links], run.text);
        while (glyphs.next()) |placed| {
            const glyph_face = chain[placed.face];
            if (previous) |left| {
                if (left.face == placed.face) {
                    pen += @as(f32, @floatFromInt(glyph_face.kern(left.glyph, placed.glyph) catch 0)) * glyph_face.scaleFor(em);
                }
            }
            previous = placed;
            if (cluster) |start| {
                if (start != placed.start) {
                    at += 1;
                    pen += spacing;
                }
            }
            cluster = placed.start;

            const entry = try self.atlas.glyph(glyph_face, chain_slots[placed.face], placed.glyph, size);
            // A colour glyph is drawn in its own colours, unless the run is a
            // shadow, which is every glyph's shape in one colour.
            const colored = entry.colored and !run.silhouette;
            if (entry.isBlank()) {
                pen += entry.advance;
                continue;
            }
            defer pen += entry.advance;

            // The pen does not care what the effects do: a wave moves where a
            // letter is drawn and not where the next one starts, or the word
            // would stretch and squash as it went.
            const box: [4]f32 = .{
                pen + @as(f32, @floatFromInt(entry.left)),
                baseline - @as(f32, @floatFromInt(entry.top)),
                @floatFromInt(entry.width),
                @floatFromInt(entry.height),
            };

            if (run.effects.len == 0) {
                try self.addGlyph(box, .{ entry.u0, entry.v0, entry.u1, entry.v1 }, turn.motion, turn.origin, run.color, run.outline, colored);
                continue;
            }

            const moved = self.moveGlyph(run.effects, @floatFromInt(at), em);
            if (moved.hidden) continue;

            // An effect's colour takes the run's alpha along, which is how a
            // faded element fades its rainbow too.
            var colour = run.color;
            if (moved.color) |tint| colour = .{ .r = tint.r, .g = tint.g, .b = tint.b, .a = tint.a * run.color.a };
            colour.a = std.math.clamp(colour.a * moved.opacity, 0, 1);
            if (colour.invisible()) continue;

            // A glyph turns and grows about its own middle and is then
            // moved, and whatever the element was turned by goes on top -
            // which is how a waving word inside a tilted badge stays in the
            // badge. See `common.glyphTransform`.
            const glyph = common.glyphTransform(box, moved);
            const both = turnOf(glyph.then(command.transform));

            try self.addGlyph(box, .{ entry.u0, entry.v0, entry.u1, entry.v1 }, both.motion, both.origin, colour, run.outline, colored);
        }
    }

    fn addGlyph(
        self: *Renderer,
        box: [4]f32,
        uv: [4]f32,
        motion: [4]f32,
        origin: [2]f32,
        color: ui.Color,
        outline: ?ui.TextOutline,
        /// An emoji in its own colours: only `color`'s alpha reaches it, and
        /// its outline is drawn around its silhouette.
        colored: bool,
    ) Allocator.Error!void {
        if (outline) |stroke| {
            if (stroke.width > 0 and !stroke.color.invisible()) {
                const width: f32 = @floatFromInt(stroke.width);
                const offsets = [_][2]f32{
                    .{ -width, -width }, .{ 0, -width },    .{ width, -width },
                    .{ -width, 0 },      .{ width, 0 },     .{ -width, width },
                    .{ 0, width },       .{ width, width },
                };
                for (offsets) |offset| {
                    var shifted = box;
                    shifted[0] += offset[0];
                    shifted[1] += offset[1];
                    try self.instances.append(self.gpa, glyphInstance(shifted, uv, motion, origin, stroke.color, Instance.Kind.glyph));
                }
            }
        }
        if (colored) {
            const alpha: ui.Color = .{ .r = 1, .g = 1, .b = 1, .a = color.a };
            try self.instances.append(self.gpa, glyphInstance(box, uv, motion, origin, alpha, Instance.Kind.color_glyph));
        } else {
            try self.instances.append(self.gpa, glyphInstance(box, uv, motion, origin, color, Instance.Kind.glyph));
        }
    }

    /// A shadow as one quad, three blur deviations larger than its box all
    /// round, which the fragment shader fills with the box's soft edge and
    /// leaves empty under the element casting it.
    fn addShadow(self: *Renderer, box: ui.BoundingBox, shade: ui.commands.Shadow, motion: [4]f32, origin: [2]f32) Allocator.Error!void {
        if (box.width <= 0 or box.height <= 0) return;
        try self.instances.append(self.gpa, shadowInstance(box, shade, motion, origin));
    }

    fn addNineSlice(
        self: *Renderer,
        box: ui.BoundingBox,
        picture: ui.commands.Image,
        slice: ui.NineSlice,
        motion: [4]f32,
        origin: [2]f32,
    ) Allocator.Error!void {
        const x = common.splitAxis(box.x, box.width, slice.border.left, slice.border.right);
        const y = common.splitAxis(box.y, box.height, slice.border.top, slice.border.bottom);
        const source = picture.source;
        const u = common.splitSpan(
            source.x,
            source.width,
            source.width * std.math.clamp(slice.source_left, 0, 1),
            source.width * std.math.clamp(slice.source_right, 0, 1),
        );
        const v = common.splitSpan(
            source.y,
            source.height,
            source.height * std.math.clamp(slice.source_top, 0, 1),
            source.height * std.math.clamp(slice.source_bottom, 0, 1),
        );

        for (0..3) |row| for (0..3) |column| {
            const width = x[column + 1] - x[column];
            const height = y[row + 1] - y[row];
            if (width <= 0 or height <= 0) continue;
            try self.instances.append(self.gpa, imageInstance(
                .{ x[column], y[row], width, height },
                .{ u[column], v[row], u[column + 1], v[row + 1] },
                motion,
                origin,
                picture.tint,
                common.nineSliceRadii(picture.corner_radius.array(), column, row),
            ));
        };
    }

    fn closeBatch(
        self: *Renderer,
        first: *u32,
        scissor: ?rhi.types.Rect,
        texture: ?rhi.types.Texture,
    ) Allocator.Error!void {
        const now: u32 = @intCast(self.instances.items.len);
        if (now > first.*) {
            try self.batches.append(self.gpa, .{
                .first = first.*,
                .count = now - first.*,
                .scissor = scissor,
                .texture = texture,
            });
        }
        first.* = now;
    }

    /// Grow the instance buffer if this frame needs more room than the last.
    fn reserve(self: *Renderer, wanted: u32) Error!void {
        if (wanted <= self.instance_capacity) return;

        var capacity = self.instance_capacity;
        while (capacity < wanted) capacity *= 2;

        const bigger = try self.device.createBuffer(.{
            .kind = .vertex,
            .size = @sizeOf(Instance) * capacity,
            .dynamic = true,
            .label = "fluxion-ui instances",
        });
        self.device.destroyBuffer(self.instance_buffer);
        self.instance_buffer = bigger;
        self.instance_capacity = capacity;
    }
};

/// A border's quad: its box grown by how far the line reaches outside it -
/// none inside, half its width in the middle, all of it outside - and its
/// four widths for the shader to cut the hole with.
fn borderInstance(box: ui.BoundingBox, line: ui.commands.Border, motion: [4]f32, origin: [2]f32) Instance {
    const left: f32 = @floatFromInt(line.width.left);
    const right: f32 = @floatFromInt(line.width.right);
    const top: f32 = @floatFromInt(line.width.top);
    const bottom: f32 = @floatFromInt(line.width.bottom);
    const reach: f32 = switch (line.position) {
        .inside => 0,
        .middle => 0.5,
        .outside => 1,
    };
    const grow = @max(@max(left, right), @max(top, bottom)) * reach;
    var radii = line.corner_radius.array();
    if (grow > 0) {
        for (&radii) |*r| r.* = if (r.* > 0) r.* + grow else 0;
    }
    return .{
        .rect = .{
            box.x - left * reach,
            box.y - top * reach,
            box.width + (left + right) * reach,
            box.height + (top + bottom) * reach,
        },
        .color = line.color.array(),
        .radii = radii,
        .uv = @splat(0),
        .motion = motion,
        .border = @max(@max(left, right), @max(top, bottom)),
        .textured = Instance.Kind.shape,
        .origin = origin,
        .fade = .{ left, top, right, bottom },
    };
}

/// A shadow's quad. See `Renderer.addShadow`.
fn shadowInstance(box: ui.BoundingBox, shade: ui.commands.Shadow, motion: [4]f32, origin: [2]f32) Instance {
    const sigma = @max(shade.blur / 2, 0.01);
    const reach = sigma * 3;
    var radii = shade.corner_radius.array();
    for (&radii) |*r| r.* = @min(r.*, @min(box.width, box.height) / 2);

    // The caster's middle relative to the quad's, which is the box's, and
    // its half size; a caster with no area cuts nothing out.
    const caster = shade.caster;
    const has_caster = caster.width > 0 and caster.height > 0;
    const middle_x = box.x + box.width / 2;
    const middle_y = box.y + box.height / 2;
    return .{
        .rect = .{ box.x - reach, box.y - reach, box.width + 2 * reach, box.height + 2 * reach },
        .color = shade.color.array(),
        .radii = radii,
        .uv = if (has_caster) .{
            caster.x + caster.width / 2 - middle_x,
            caster.y + caster.height / 2 - middle_y,
            caster.width / 2,
            caster.height / 2,
        } else @splat(0),
        .motion = motion,
        .border = sigma,
        .textured = Instance.Kind.shadow,
        .origin = origin,
        .fade = if (has_caster) shade.caster_radius.array() else @splat(0),
    };
}

fn glyphInstance(
    box: [4]f32,
    uv: [4]f32,
    motion: [4]f32,
    origin: [2]f32,
    color: ui.Color,
    kind: f32,
) Instance {
    return .{
        .rect = box,
        .color = color.array(),
        .radii = @splat(0),
        .uv = uv,
        .motion = motion,
        .border = 0,
        .textured = kind,
        .origin = origin,
    };
}

fn imageInstance(
    box: [4]f32,
    uv: [4]f32,
    motion: [4]f32,
    origin: [2]f32,
    tint: ui.Color,
    radii: [4]f32,
) Instance {
    return .{
        .rect = box,
        .color = tint.array(),
        .radii = radii,
        .uv = uv,
        .motion = motion,
        .border = 0,
        .textured = Instance.Kind.image,
        .origin = origin,
    };
}

inline fn boxArray(box: ui.BoundingBox) [4]f32 {
    return .{ box.x, box.y, box.width, box.height };
}

/// A scissor rectangle in whole pixels, inside whatever is already clipped.
///
/// Nested clips have to intersect rather than replace, or an inner one would
/// let through what its parent was hiding. Clamped to the surface, because a
/// backend given a rectangle off the edge is entitled to refuse it.
fn intersect(current: ?rhi.types.Rect, box: ui.BoundingBox, size: ui.Dimensions) rhi.types.Rect {
    var x0 = @max(0, @floor(box.x));
    var y0 = @max(0, @floor(box.y));
    var x1 = @min(size.width, @ceil(box.right()));
    var y1 = @min(size.height, @ceil(box.bottom()));

    if (current) |outer| {
        x0 = @max(x0, @as(f32, @floatFromInt(outer.x)));
        y0 = @max(y0, @as(f32, @floatFromInt(outer.y)));
        x1 = @min(x1, @as(f32, @floatFromInt(outer.x)) + @as(f32, @floatFromInt(outer.width)));
        y1 = @min(y1, @as(f32, @floatFromInt(outer.y)) + @as(f32, @floatFromInt(outer.height)));
    }

    return .{
        .x = @intFromFloat(x0),
        .y = @intFromFloat(y0),
        .width = @intFromFloat(@max(0, x1 - x0)),
        .height = @intFromFloat(@max(0, y1 - y0)),
    };
}

// -------------------------------------------------------------------------
// Shaders
// -------------------------------------------------------------------------

/// The one shader, in the one language, that every backend is compiled from.
///
/// What it draws is a signed distance to a rounded box - negative inside,
/// positive outside, and the value in pixels, so `0.5 - d` clamped to zero
/// and one is a one-pixel antialiased edge that needs no multisampling and no
/// extra geometry. Iñigo Quílez's, with the four corners split out.
const shader_source = @embedFile("shaders/ui.fxs");

// -------------------------------------------------------------------------
// Tests
// -------------------------------------------------------------------------
//
// Against the `none` backend, which accepts every call and draws nothing. It
// is exactly what a renderer's tests want: the instances and the scissor
// batches are the whole of what this file decides, and they can be looked at
// on a machine with no GPU, no window and no driver.

fn systemFont(gpa: Allocator) !?[]u8 {
    return fontFile(gpa, &.{
        "C:/Windows/Fonts/consola.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        // Where Fedora keeps its fonts: DejaVu, and Inter, which a Fedora
        // desktop has when it has nothing else.
        "/usr/share/fonts/dejavu-sans-fonts/DejaVuSans.ttf",
        "/usr/share/fonts/rsms-inter-fonts/Inter-Regular.ttf",
    });
}

/// The first of these that can be read, or null if none can.
fn fontFile(gpa: Allocator, candidates: []const []const u8) !?[]u8 {
    for (candidates) |path| {
        return std.Io.Dir.cwd().readFileAlloc(testing.io, path, gpa, .limited(32 << 20)) catch continue;
    }
    return null;
}

/// A device, a font and a renderer, or a skip.
const Fixture = struct {
    bytes: []u8,
    device: rhi.Device,
    face: font.Font,
    renderer: Renderer,

    fn init(gpa: Allocator) !?*Fixture {
        const bytes = try systemFont(gpa) orelse return null;
        errdefer gpa.free(bytes);

        const self = try gpa.create(Fixture);
        errdefer gpa.destroy(self);

        self.bytes = bytes;
        self.device = try .init(gpa, .{ .backend = .none });
        self.face = try .init(bytes);
        self.renderer = try .init(gpa, &self.device, &self.face);
        return self;
    }

    fn deinit(self: *Fixture, gpa: Allocator) void {
        self.renderer.deinit();
        self.device.deinit();
        gpa.free(self.bytes);
        gpa.destroy(self);
    }
};

const page: ui.Dimensions = .init(800, 600);

test "a rectangle becomes one instance where the layout put it" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{
        .{
            .bounding_box = .init(10, 20, 100, 50),
            .config = .{ .rectangle = .{
                .color = .hex(0xFF8800),
                .corner_radius = .all(8),
            } },
        },
    }, page);

    const instances = fixture.renderer.instances.items;
    try testing.expectEqual(1, instances.len);
    try testing.expectEqual([4]f32{ 10, 20, 100, 50 }, instances[0].rect);
    try testing.expectEqual([4]f32{ 8, 8, 8, 8 }, instances[0].radii);
    try testing.expectEqual(@as(f32, 0), instances[0].border);
    try testing.expectEqual(@as(f32, 0), instances[0].textured);

    // One batch, no scissor.
    try testing.expectEqual(1, fixture.renderer.batches.items.len);
    try testing.expectEqual(null, fixture.renderer.batches.items[0].scissor);
}

test "a gradient is the rectangle's quad, fading to its other colour the way it says" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{
        .{
            .bounding_box = .init(0, 0, 100, 20),
            .config = .{ .rectangle = .{ .color = .hex(0x000000), .gradient = .{ .to = .hex(0xFFFFFF) } } },
        },
        .{
            .bounding_box = .init(0, 30, 20, 100),
            .config = .{ .rectangle = .{ .color = .hex(0xFF0000), .gradient = .{ .to = .hex(0x0000FF), .toward = .down } } },
        },
        .{
            .bounding_box = .init(0, 0, 10, 10),
            .config = .{ .rectangle = .{ .color = .hex(0x00FF00) } },
        },
    }, page);

    const instances = fixture.renderer.instances.items;
    try testing.expectEqual(3, instances.len);
    try testing.expectEqual([4]f32{ 1, 0, 0, 0 }, instances[0].uv);
    try testing.expectEqual([4]f32{ 1, 1, 1, 1 }, instances[0].fade);
    try testing.expectEqual([4]f32{ 0, 1, 0, 0 }, instances[1].uv);
    // A plain fill weighs no corner: it stays its colour.
    try testing.expectEqual([4]f32{ 0, 0, 0, 0 }, instances[2].uv);
}

test "a border becomes the same quad with a width on it" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{
        .{
            .bounding_box = .init(0, 0, 100, 100),
            .config = .{ .border = .{
                .color = .white,
                .width = .all(3),
                .corner_radius = .all(6),
            } },
        },
    }, page);

    const instances = fixture.renderer.instances.items;
    try testing.expectEqual(1, instances.len);
    // The width is what tells the shader to cut the middle out, which is the
    // whole difference between a border and a filled box.
    try testing.expectEqual(@as(f32, 3), instances[0].border);
    try testing.expectEqual(@as(f32, 0), instances[0].textured);
}

test "a border on one side carries its four widths, for the shader to cut the hole with" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    // What a text field's accent line is: the bottom side only.
    try fixture.renderer.build(&.{.{
        .bounding_box = .init(10, 20, 100, 32),
        .config = .{ .border = .{ .color = .white, .width = .{ .bottom = 2 }, .corner_radius = .all(4) } },
    }}, page);

    const instance = fixture.renderer.instances.items[0];
    // Left, top, right, bottom - and inside, so the quad is the box.
    try testing.expectEqual([4]f32{ 0, 0, 0, 2 }, instance.fade);
    try testing.expectEqual([4]f32{ 10, 20, 100, 32 }, instance.rect);
    try testing.expectEqual(@as(f32, 2), instance.border);
    // No fade: a border's widths must not be read as a gradient.
    try testing.expectEqual([4]f32{ 0, 0, 0, 0 }, instance.uv);
}

test "a border outside its box, or across its edge, grows the quad by as much" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{
        .{
            .bounding_box = .init(10, 10, 50, 50),
            .config = .{ .border = .{ .color = .white, .width = .all(4), .position = .outside, .corner_radius = .all(6) } },
        },
        .{
            .bounding_box = .init(10, 10, 50, 50),
            .config = .{ .border = .{ .color = .white, .width = .all(4), .position = .middle } },
        },
    }, page);

    const outside = fixture.renderer.instances.items[0];
    try testing.expectEqual([4]f32{ 6, 6, 58, 58 }, outside.rect);
    // A rounded corner grows with it; the hole keeps the box's own.
    try testing.expectEqual(@as(f32, 10), outside.radii[0]);
    const middle = fixture.renderer.instances.items[1];
    try testing.expectEqual([4]f32{ 8, 8, 54, 54 }, middle.rect);
    // A square corner stays square.
    try testing.expectEqual(@as(f32, 0), middle.radii[0]);
}

test "a shadow is one soft quad reaching three deviations past its box, with its caster" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{.{
        .bounding_box = .init(100, 108, 200, 100),
        .config = .{ .shadow = .{
            .color = ui.Color.black.withAlpha(0.3),
            .blur = 20,
            .corner_radius = .all(8),
            .caster = .init(100, 100, 200, 100),
            .caster_radius = .all(8),
        } },
    }}, page);

    const instances = fixture.renderer.instances.items;
    try testing.expectEqual(1, instances.len);
    const shadow = instances[0];
    try testing.expectEqual(Instance.Kind.shadow, shadow.textured);
    // A blur of 20 is a deviation of 10, and the quad reaches 30 past.
    try testing.expectEqual(@as(f32, 10), shadow.border);
    try testing.expectEqual([4]f32{ 70, 78, 260, 160 }, shadow.rect);
    // The caster sits 8 above the shadow's middle, its half size beside.
    try testing.expectEqual([4]f32{ 0, -8, 100, 50 }, shadow.uv);
    try testing.expectEqual([4]f32{ 8, 8, 8, 8 }, shadow.fade);
    try testing.expectApproxEqAbs(@as(f32, 0.3), shadow.color[3], 1e-6);
}

test "letter spacing moves every glyph after the first along" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const plain: ui.RenderCommand = .{
        .bounding_box = .init(0, 0, 300, 20),
        .config = .{ .text = .{ .text = "HHH", .color = .white, .font_size = 16 } },
    };
    var spaced = plain;
    spaced.config.text.letter_spacing = 5;

    try fixture.renderer.build(&.{plain}, page);
    const before = try testing.allocator.dupe(Instance, fixture.renderer.instances.items);
    defer testing.allocator.free(before);
    try fixture.renderer.build(&.{spaced}, page);
    const after = fixture.renderer.instances.items;

    try testing.expectEqual(before.len, after.len);
    for (before, after, 0..) |b, a, i| {
        try testing.expectApproxEqAbs(b.rect[0] + 5 * @as(f32, @floatFromInt(i)), a.rect[0], 0.001);
    }
}

test "a line taller than the font puts the text in its middle, on a whole-pixel baseline" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const tight: ui.RenderCommand = .{
        .bounding_box = .init(0, 0.4, 300, 40),
        .config = .{ .text = .{ .text = "H", .color = .white, .font_size = 16 } },
    };
    var tall = tight;
    tall.config.text.line_height = 40;

    try fixture.renderer.build(&.{tight}, page);
    const top_tight = fixture.renderer.instances.items[0].rect[1];
    try fixture.renderer.build(&.{tall}, page);
    const top_tall = fixture.renderer.instances.items[0].rect[1];

    const metrics = fixture.face.at(16);
    const half_leading = (40 - (metrics.ascent() - metrics.descent())) / 2;
    // Moved down by about half the spare height - by whole pixels, since
    // each baseline is rounded - and each glyph's top on a whole pixel.
    try testing.expect(@abs(top_tall - top_tight - half_leading) <= 1);
    try testing.expectEqual(@round(top_tight), top_tight);
    try testing.expectEqual(@round(top_tall), top_tall);
}

test "text becomes one instance per glyph, advancing along the line" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{
        .{
            .bounding_box = .init(20, 30, 200, 20),
            .config = .{ .text = .{
                .text = "Hi",
                .color = .white,
                .font_size = 16,
            } },
        },
    }, page);

    const instances = fixture.renderer.instances.items;
    // Two letters, both with ink.
    try testing.expectEqual(2, instances.len);
    for (instances) |instance| {
        try testing.expectEqual(@as(f32, 1), instance.textured);
        // A glyph has a real patch of the atlas behind it.
        try testing.expect(instance.uv[2] > instance.uv[0]);
        try testing.expect(instance.uv[3] > instance.uv[1]);
    }

    // The second letter is to the right of the first, which is the pen
    // advancing - and the thing that would be wrong if the atlas entry's
    // advance were being ignored.
    try testing.expect(instances[1].rect[0] > instances[0].rect[0]);

    // Both are on the same line, near the box the layout gave them.
    for (instances) |instance| {
        try testing.expect(instance.rect[1] >= 30 - 1);
        try testing.expect(instance.rect[1] < 30 + 20);
    }

    // And the glyphs went into the atlas, so the texture needs uploading.
    try testing.expect(fixture.renderer.atlas.dirty);
    try testing.expectEqual(2, fixture.renderer.atlas.count());
}

test "a text outline is drawn behind the glyph" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{.{
        .bounding_box = .init(20, 30, 200, 20),
        .config = .{ .text = .{
            .text = "A",
            .color = .white,
            .font_size = 16,
            .outline = .{ .color = .black, .width = 2 },
        } },
    }}, page);

    const instances = fixture.renderer.instances.items;
    try testing.expectEqual(@as(usize, 9), instances.len);
    try testing.expectEqual(ui.Color.black.array(), instances[0].color);
    try testing.expectEqual(ui.Color.white.array(), instances[8].color);
    try testing.expect(instances[0].rect[0] < instances[8].rect[0]);
}

test "an emoji is drawn from the fallback face in its own colours, and its shadow is its shape" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);
    const bytes = std.Io.Dir.cwd().readFileAlloc(testing.io, "C:/Windows/Fonts/seguiemj.ttf", testing.allocator, .limited(64 << 20)) catch return error.SkipZigTest;
    defer testing.allocator.free(bytes);
    const emoji_face: font.Font = try .init(bytes);

    try fixture.renderer.setFaces(&.{ &fixture.face, &emoji_face });
    try fixture.renderer.setFallbacks(&.{1});

    const half_red: ui.Color = .{ .r = 1, .g = 0, .b = 0, .a = 0.5 };
    try fixture.renderer.build(&.{
        .{
            .bounding_box = .init(20, 30, 200, 20),
            .config = .{ .text = .{ .text = "A😀", .color = half_red, .font_size = 16 } },
        },
        .{
            .bounding_box = .init(20, 60, 200, 20),
            .config = .{ .text = .{ .text = "😀", .color = .black, .font_size = 16, .silhouette = true } },
        },
    }, page);

    const instances = fixture.renderer.instances.items;
    try testing.expectEqual(@as(usize, 3), instances.len);
    // The letter in the run's colour, from the run's own face.
    try testing.expectEqual(Instance.Kind.glyph, instances[0].textured);
    try testing.expectEqual(half_red.array(), instances[0].color);
    // The emoji in its own colours, with only the run's alpha, after it.
    try testing.expectEqual(Instance.Kind.color_glyph, instances[1].textured);
    try testing.expectEqual([4]f32{ 1, 1, 1, 0.5 }, instances[1].color);
    try testing.expect(instances[1].rect[0] > instances[0].rect[0]);
    // A shadow is the emoji's shape in the shadow's colour.
    try testing.expectEqual(Instance.Kind.glyph, instances[2].textured);
    try testing.expectEqual(ui.Color.black.array(), instances[2].color);
}

test "a space moves the pen and adds no instance" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{
        .{
            .bounding_box = .init(0, 0, 200, 20),
            .config = .{ .text = .{ .text = "a b", .color = .white, .font_size = 16 } },
        },
    }, page);

    // Two letters, not three: a blank glyph is not a draw call.
    const instances = fixture.renderer.instances.items;
    try testing.expectEqual(2, instances.len);
    // But the space was paid for, so the `b` is further along than it would
    // be if the space had been skipped entirely.
    try testing.expect(instances[1].rect[0] > instances[0].rect[0] + 8);
}

/// An "A" in face zero and another in face one.
fn inTwoFaces(renderer: *Renderer) !void {
    try renderer.build(&.{
        .{
            .bounding_box = .init(0, 0, 200, 20),
            .config = .{ .text = .{ .text = "A", .color = .white, .font_size = 16 } },
        },
        .{
            .bounding_box = .init(0, 20, 200, 20),
            .config = .{ .text = .{ .text = "A", .color = .white, .font_size = 16, .font = 1 } },
        },
    }, page);
}

test "a run is drawn from the face its index names" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    // The same font twice is enough to tell two slots apart: each keeps its
    // own glyphs, and a run takes them from the slot it names.
    const code: font.Font = try .init(fixture.bytes);
    try fixture.renderer.setFaces(&.{ &fixture.face, &code });

    try fixture.renderer.build(&.{.{
        .bounding_box = .init(0, 0, 200, 20),
        .config = .{ .text = .{ .text = "H", .color = .white, .font_size = 16, .font = 1 } },
    }}, page);

    const atlas = &fixture.renderer.atlas;
    try testing.expectEqual(1, atlas.count());
    const entry = atlas.entries.get(.{ .face = 1, .glyph = code.glyphFor('H'), .size = 16 }) orelse
        return error.TestUnexpectedResult;
    try testing.expectEqual(
        [4]f32{ entry.u0, entry.v0, entry.u1, entry.v1 },
        fixture.renderer.instances.items[0].uv,
    );
}

test "an index past the table is drawn in the first face" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    // Face seven of a table of one. Drawn, and from face zero's glyphs - the
    // face it is drawn in, and so the one whose forgetting has to reach it.
    try fixture.renderer.build(&.{.{
        .bounding_box = .init(0, 0, 200, 20),
        .config = .{ .text = .{ .text = "H", .color = .white, .font_size = 16, .font = 7 } },
    }}, page);

    const atlas = &fixture.renderer.atlas;
    try testing.expectEqual(1, fixture.renderer.instances.items.len);
    try testing.expectEqual(1, atlas.count());
    try testing.expect(atlas.entries.contains(.{ .face = 0, .glyph = fixture.face.glyphFor('H'), .size = 16 }));
}

test "no faces at all draws no text, and everything else as before" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.setFaces(&.{});
    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .rectangle = .{ .color = .white } } },
        .{
            .bounding_box = .init(0, 20, 200, 20),
            .config = .{ .text = .{ .text = "Hi", .color = .white, .font_size = 16 } },
        },
    }, page);

    try testing.expectEqual(1, fixture.renderer.instances.items.len);
    try testing.expectEqual(0, fixture.renderer.atlas.count());
}

test "another face at a slot is drawn fresh, and the other slots keep their glyphs" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const code: font.Font = try .init(fixture.bytes);
    const other: font.Font = try .init(fixture.bytes);
    const atlas = &fixture.renderer.atlas;
    const kept: Atlas.Key = .{ .face = 0, .glyph = fixture.face.glyphFor('A'), .size = 16 };

    try fixture.renderer.setFaces(&.{ &fixture.face, &code });
    try inTwoFaces(&fixture.renderer);
    try testing.expectEqual(2, atlas.count());

    // The same table again is no change at all.
    try fixture.renderer.setFaces(&.{ &fixture.face, &code });
    try testing.expectEqual(2, atlas.count());

    // Another face in slot one: its glyphs go, and slot zero's stay.
    try fixture.renderer.setFaces(&.{ &fixture.face, &other });
    try testing.expectEqual(1, atlas.count());
    try testing.expect(atlas.entries.contains(kept));

    // A table that no longer has a slot one forgets it as well.
    try inTwoFaces(&fixture.renderer);
    try testing.expectEqual(2, atlas.count());
    try fixture.renderer.setFaces(&.{&fixture.face});
    try testing.expectEqual(1, atlas.count());
    try testing.expect(atlas.entries.contains(kept));
}

test "forgetting a face draws it again, for a font read again in place" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const code: font.Font = try .init(fixture.bytes);
    const atlas = &fixture.renderer.atlas;

    try fixture.renderer.setFaces(&.{ &fixture.face, &code });
    try inTwoFaces(&fixture.renderer);
    try testing.expectEqual(2, atlas.count());

    // The same pointer with another font behind it: only the program knows.
    fixture.renderer.forgetFace(1);
    try testing.expectEqual(1, atlas.count());
    try testing.expect(atlas.entries.contains(.{ .face = 0, .glyph = fixture.face.glyphFor('A'), .size = 16 }));
}

test "a frame that does not fit the atlas empties it and is built again" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    // An atlas with no room left, however it got that way: a glyph at a size
    // nothing draws any more, and the pen at the bottom edge.
    const atlas = &fixture.renderer.atlas;
    const stale: Atlas.Key = .{ .face = 0, .glyph = fixture.face.glyphFor('W'), .size = 64 };
    _ = try atlas.glyph(&fixture.face, stale.face, stale.glyph, stale.size);
    atlas.pen_y = atlas.height;

    try fixture.renderer.build(&.{.{
        .bounding_box = .init(0, 0, 200, 20),
        .config = .{ .text = .{ .text = "Hi", .color = .white, .font_size = 16 } },
    }}, page);

    // Drawn, from an atlas holding this frame's two glyphs and not the old one.
    try testing.expectEqual(2, fixture.renderer.instances.items.len);
    try testing.expectEqual(2, atlas.count());
    try testing.expect(!atlas.entries.contains(stale));
}

test "a frame too big for an empty atlas still fails" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    // Eight pixels square, and a letter sixty-four tall: emptying cannot make
    // room, so the error comes back after the one try.
    fixture.renderer.atlas.deinit();
    fixture.renderer.atlas = try .init(testing.allocator, 8, 8);

    try testing.expectError(error.AtlasFull, fixture.renderer.build(&.{.{
        .bounding_box = .init(0, 0, 200, 80),
        .config = .{ .text = .{ .text = "W", .color = .white, .font_size = 64 } },
    }}, page));
}

test "a run is placed by its own face's measurements" {
    // Two fonts whose ascents differ by enough to put their baselines on
    // different pixels, so a run drawn in the second but put on the first
    // one's baseline would sit at the wrong height.
    const sans_bytes = try fontFile(testing.allocator, &.{
        "C:/Windows/Fonts/arial.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    }) orelse return error.SkipZigTest;
    defer testing.allocator.free(sans_bytes);
    const mono_bytes = try fontFile(testing.allocator, &.{
        "C:/Windows/Fonts/consola.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
    }) orelse return error.SkipZigTest;
    defer testing.allocator.free(mono_bytes);

    const sans: font.Font = try .init(sans_bytes);
    const mono: font.Font = try .init(mono_bytes);
    const faces = [_]*const font.Font{ &sans, &mono };
    if (@round(100 + sans.at(40).ascent()) == @round(100 + mono.at(40).ascent())) return error.SkipZigTest;

    var device: rhi.Device = try .init(testing.allocator, .{ .backend = .none });
    defer device.deinit();
    var renderer: Renderer = try .init(testing.allocator, &device, &sans);
    defer renderer.deinit();
    try renderer.setFaces(&faces);

    try renderer.build(&.{
        .{
            .bounding_box = .init(0, 100, 400, 50),
            .config = .{ .text = .{ .text = "H", .color = .white, .font_size = 40 } },
        },
        .{
            .bounding_box = .init(0, 100, 400, 50),
            .config = .{ .text = .{ .text = "H", .color = .white, .font_size = 40, .font = 1 } },
        },
    }, page);

    try testing.expectEqual(2, renderer.instances.items.len);
    for (faces, renderer.instances.items, 0..) |face, instance, slot| {
        const entry = renderer.atlas.entries.get(.{ .face = @intCast(slot), .glyph = face.glyphFor('H'), .size = 40 }) orelse
            return error.TestUnexpectedResult;
        // One ascent down the line, on a whole pixel, less how far above the
        // baseline the glyph's top row is - both in the run's own face.
        const top = @round(100 + face.at(40).ascent()) - @as(f32, @floatFromInt(entry.top));
        try testing.expectEqual(top, instance.rect[1]);
    }
}

test "a scissor pair splits the frame into batches" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const white: ui.commands.Rectangle = .{ .color = .white };

    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .rectangle = white } },
        .{ .bounding_box = .init(100, 100, 200, 200), .config = .scissor_start },
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .rectangle = white } },
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .rectangle = white } },
        .{ .bounding_box = .init(0, 0, 0, 0), .config = .scissor_end },
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .rectangle = white } },
    }, page);

    try testing.expectEqual(4, fixture.renderer.instances.items.len);

    // Three batches: before the clip, inside it, and after.
    const batches = fixture.renderer.batches.items;
    try testing.expectEqual(3, batches.len);

    try testing.expectEqual(null, batches[0].scissor);
    try testing.expectEqual(1, batches[0].count);

    try testing.expectEqual(2, batches[1].count);
    try testing.expectEqual(1, batches[1].first);
    const clip = batches[1].scissor.?;
    try testing.expectEqual(100, clip.x);
    try testing.expectEqual(200, clip.width);

    // And the clip is let go afterwards.
    try testing.expectEqual(null, batches[2].scissor);
    try testing.expectEqual(3, batches[2].first);
}

test "a clip inside a clip is the part they share" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(100, 100, 200, 200), .config = .scissor_start },
        .{ .bounding_box = .init(50, 150, 200, 200), .config = .scissor_start },
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .rectangle = .{ .color = .white } } },
        .{ .bounding_box = .zero, .config = .scissor_end },
        .{ .bounding_box = .zero, .config = .scissor_end },
    }, page);

    const batches = fixture.renderer.batches.items;
    try testing.expectEqual(1, batches.len);

    // The overlap of (100..300, 100..300) and (50..250, 150..350) is
    // (100..250, 150..300). An inner clip that replaced its parent instead
    // of intersecting it would let through what the parent was hiding.
    const clip = batches[0].scissor.?;
    try testing.expectEqual(100, clip.x);
    try testing.expectEqual(150, clip.y);
    try testing.expectEqual(150, clip.width);
    try testing.expectEqual(150, clip.height);
}

test "a clip is held inside the surface" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{
        // Half off the left and bottom of an 800 by 600 surface.
        .{ .bounding_box = .init(-100, 500, 400, 400), .config = .scissor_start },
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .rectangle = .{ .color = .white } } },
        .{ .bounding_box = .zero, .config = .scissor_end },
    }, page);

    const clip = fixture.renderer.batches.items[0].scissor.?;
    // A backend handed a rectangle off the edge is entitled to refuse it.
    try testing.expectEqual(0, clip.x);
    try testing.expectEqual(500, clip.y);
    try testing.expectEqual(300, clip.width);
    try testing.expectEqual(100, clip.height);
}

test "a box the program draws splits the frame, and the program draws there" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const white: ui.commands.Rectangle = .{ .color = .white };
    const frame = [_]ui.RenderCommand{
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .rectangle = white } },
        .{ .bounding_box = .init(100, 100, 200, 200), .config = .scissor_start },
        .{ .bounding_box = .init(120, 120, 50, 40), .config = .{ .custom = .{ .data = 4 } } },
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .rectangle = white } },
        .{ .bounding_box = .zero, .config = .scissor_end },
    };
    try fixture.renderer.build(&frame, page);

    // Before, the program's, and after: the one after still clipped.
    const batches = fixture.renderer.batches.items;
    try testing.expectEqual(3, batches.len);
    try testing.expectEqual(null, batches[0].custom);
    try testing.expectEqual(@as(?u32, 2), batches[1].custom);
    try testing.expectEqual(0, batches[1].count);
    try testing.expectEqual(100, batches[1].scissor.?.x);
    try testing.expectEqual(1, batches[2].count);
    try testing.expectEqual(100, batches[2].scissor.?.x);

    // And drawn, the program is handed the command where it falls.
    const Heard = struct {
        calls: u32 = 0,
        data: u32 = 0,
        clipped: bool = false,

        fn draw(context: ?*anyopaque, command: ui.RenderCommand, scissor: ?rhi.types.Rect, _: rhi.types.RenderTarget, _: ui.Dimensions) anyerror!void {
            const self: *@This() = @ptrCast(@alignCast(context.?));
            self.calls += 1;
            self.data = command.config.custom.data;
            self.clipped = scissor != null;
        }
    };
    var heard: Heard = .{};
    const surface = try fixture.device.createSurface(.{ .width = 800, .height = 600 });
    defer fixture.device.destroySurface(surface);
    try fixture.renderer.drawWith(.{ .surface = surface }, page, &frame, .black, .{ .context = &heard, .draw = Heard.draw });
    try testing.expectEqual(@as(u32, 1), heard.calls);
    try testing.expectEqual(@as(u32, 4), heard.data);
    try testing.expect(heard.clipped);

    // With nobody to draw it, it is nothing.
    try fixture.renderer.draw(.{ .surface = surface }, page, &frame, .black);
    try testing.expectEqual(@as(u32, 1), heard.calls);
}

test "an empty frame draws nothing at all" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    try fixture.renderer.build(&.{}, page);
    try testing.expectEqual(0, fixture.renderer.instances.items.len);
    try testing.expectEqual(0, fixture.renderer.batches.items.len);
}

test "a frame is built from scratch each time" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const one: ui.RenderCommand = .{
        .bounding_box = .init(0, 0, 10, 10),
        .config = .{ .rectangle = .{ .color = .white } },
    };

    for (0..3) |_| {
        try fixture.renderer.build(&.{ one, one }, page);
        // Two, not two more than last time.
        try testing.expectEqual(2, fixture.renderer.instances.items.len);
        try testing.expectEqual(1, fixture.renderer.batches.items.len);
    }
}

test "the whole thing runs end to end against a device that draws nothing" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const surface = try fixture.device.createSurface(.{ .width = 800, .height = 600 });
    defer fixture.device.destroySurface(surface);

    var layout: ui.Ui = .init(testing.allocator);
    defer layout.deinit();
    layout.setMeasurer(.monospace(0.5, 1.0));

    layout.begin(.{ .size = page });
    {
        layout.open(.{
            .width = .grow,
            .height = .grow,
            .padding = .all(20),
            .gap = 10,
            .direction = .top_to_bottom,
            .background_color = .hex(0x14161A),
        });
        defer layout.close();

        layout.text("Fluxion UI", .{ .font_size = 20, .color = .white });
        layout.empty(.{
            .width = .grow,
            .height = .fixed(40),
            .corner_radius = .all(8),
            .background_color = .hex(0x232830),
            .border = .all(.hex(0x2E343D), 1),
        });
    }
    const commands = try layout.end();

    // A real frame, through the whole renderer: instances built, buffers
    // written, a pass recorded and submitted. The `none` backend validates
    // every call and draws none of them, which is the point.
    try fixture.renderer.draw(.{ .surface = surface }, page, commands, .hex(0x000000));

    // The background, the panel, its border, and a glyph for every letter of
    // the title that has ink.
    try testing.expect(fixture.renderer.instances.items.len > 5);
    try testing.expect(fixture.renderer.atlas.count() > 0);
}

test "the WebGL backend is handed the shader in its own language" {
    // Off wasm, fluxion-rhi's WebGL backend runs against fluxion-webgl's
    // stub, which compiles anything and draws nothing - so this is not about
    // the picture. It is about the one thing that decides between a picture
    // and a blank canvas before a browser is ever opened: WebGL reads GLSL
    // ES and nothing else, and a renderer that hands over only GLSL and HLSL
    // is refused at `init`.
    const bytes = try systemFont(testing.allocator) orelse return error.SkipZigTest;
    defer testing.allocator.free(bytes);

    var device: rhi.Device = try .init(testing.allocator, .{ .backend = .webgl });
    defer device.deinit();
    try testing.expectEqual(rhi.Backend.webgl, device.backendTag());

    // The canvas, which the stub says is 800 by 600 - the same as `page`.
    const surface = try device.createSurface(.{});
    defer device.destroySurface(surface);

    var face: font.Font = try .init(bytes);
    var renderer: Renderer = try .init(testing.allocator, &device, &face);
    defer renderer.deinit();

    var layout: ui.Ui = .init(testing.allocator);
    defer layout.deinit();
    layout.setMeasurer(.monospace(0.5, 1.0));

    layout.begin(.{ .size = page });
    {
        layout.open(.{ .width = .grow, .height = .grow, .padding = .all(20) });
        defer layout.close();
        layout.text("Fluxion UI", .{ .font_size = 20, .color = .white });
    }
    const commands = try layout.end();

    // A whole frame through the backend: the atlas uploaded, the buffers
    // written, the uniform block and the sampler bound by slot, and drawn.
    try renderer.draw(.{ .surface = surface }, page, commands, .black);
    try device.present(surface);
}

test "a frame with more boxes than the buffer holds grows it" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const before = fixture.renderer.instance_capacity;

    var many: std.ArrayList(ui.RenderCommand) = .empty;
    defer many.deinit(testing.allocator);
    for (0..before + 100) |i| {
        const at: f32 = @floatFromInt(i % 700);
        try many.append(testing.allocator, .{
            .bounding_box = .init(at, at, 4, 4),
            .config = .{ .rectangle = .{ .color = .white } },
        });
    }

    const surface = try fixture.device.createSurface(.{ .width = 800, .height = 600 });
    defer fixture.device.destroySurface(surface);

    try fixture.renderer.draw(.{ .surface = surface }, page, many.items, .black);

    // It grew rather than dropping the ones that did not fit.
    try testing.expect(fixture.renderer.instance_capacity > before);
    try testing.expectEqual(before + 100, fixture.renderer.instances.items.len);
}

/// The GPU backends a device opens on with no window, which is where a frame
/// can be drawn into a texture and read straight back: the renderer's pixel
/// tests run on each of these this machine has. OpenGL, which needs a
/// window, is proved by `examples/ui/window.zig` in Fluxion Examples.
const gpu_backends = [_]rhi.Select{ .d3d11, .d3d12, .vulkan };

/// A device on `select`, or null where this machine has none.
fn gpuDevice(select: rhi.Select) !?rhi.Device {
    var device = rhi.Device.init(testing.allocator, .{ .backend = select }) catch return null;
    errdefer device.deinit();
    // Said out loud, because a test that quietly ran on another backend
    // would prove exactly nothing about the language it was handed.
    try testing.expectEqualStrings(@tagName(select), @tagName(device.backendTag()));
    return device;
}

test "the shader compiles and the frame reaches the pixels, on every GPU backend" {
    // Fluxion Shader writes the one shader in each backend's language, and a
    // mistake in one of them - a semantic that does not match, a constant
    // buffer packed differently, a `float2` where a `float4` was expected -
    // produces a blank window and no error anywhere else. So each backend
    // draws the frame into a texture that is read straight back.
    const bytes = try systemFont(testing.allocator) orelse return error.SkipZigTest;
    defer testing.allocator.free(bytes);
    for (gpu_backends) |select| {
        var device = try gpuDevice(select) orelse continue;
        defer device.deinit();
        try drawsTheSquare(&device, bytes);
    }
}

fn drawsTheSquare(device: *rhi.Device, bytes: []const u8) !void {
    const target = try device.createTexture(.{
        .width = 128,
        .height = 128,
        .usage = .{ .sampled = true, .render_target = true },
    });
    defer device.destroyTexture(target);

    var face: font.Font = try .init(bytes);
    var renderer: Renderer = try .init(testing.allocator, device, &face);
    defer renderer.deinit();

    const size: ui.Dimensions = .init(128, 128);

    var layout: ui.Ui = .init(testing.allocator);
    defer layout.deinit();
    layout.setMeasurer(.monospace(0.5, 1.0));

    layout.begin(.{ .size = size });
    {
        layout.open(.{ .width = .grow, .height = .grow, .padding = .all(24) });
        defer layout.close();
        // Orange rather than white. White is the same number in every
        // channel, so it would pass just as happily out of a backend that
        // handed the bytes back as BGRA - and the two backends disagreeing
        // about that is exactly the kind of thing this test is for.
        layout.empty(.{ .width = .grow, .height = .grow, .background_color = .hex(0xFF8000) });
    }
    const commands = try layout.end();

    try renderer.draw(.{ .texture = target }, size, commands, .black);

    const pixels = try device.readTexture(target, testing.allocator);
    defer testing.allocator.free(pixels);

    const channel = struct {
        fn at(data: []const u8, x: usize, y: usize, index: usize) u8 {
            return data[(y * 128 + x) * 4 + index];
        }
    }.at;

    // In the middle: the square, and in the order the format promised.
    try testing.expect(channel(pixels, 64, 64, 0) > 200);
    try testing.expectApproxEqAbs(128, @as(f32, @floatFromInt(channel(pixels, 64, 64, 1))), 8);
    try testing.expect(channel(pixels, 64, 64, 2) < 50);

    // In the corners: the clear colour. Both wrong means the shader did not
    // run; one wrong means it ran upside down or at the wrong scale.
    try testing.expect(channel(pixels, 2, 2, 0) < 50);
    try testing.expect(channel(pixels, 126, 126, 0) < 50);

    // And the edge is where the padding put it.
    try testing.expect(channel(pixels, 30, 64, 0) > 200);
    try testing.expect(channel(pixels, 10, 64, 0) < 50);
}

test "a gradient fades across its box and down it, on every GPU backend" {
    const bytes = try systemFont(testing.allocator) orelse return error.SkipZigTest;
    defer testing.allocator.free(bytes);
    for (gpu_backends) |select| {
        var device = try gpuDevice(select) orelse continue;
        defer device.deinit();
        try fadesAcrossAndDown(&device, bytes);
    }
}

fn fadesAcrossAndDown(device: *rhi.Device, bytes: []const u8) !void {
    const target = try device.createTexture(.{
        .width = 128,
        .height = 128,
        .usage = .{ .sampled = true, .render_target = true },
    });
    defer device.destroyTexture(target);

    var face: font.Font = try .init(bytes);
    var renderer: Renderer = try .init(testing.allocator, device, &face);
    defer renderer.deinit();

    const size: ui.Dimensions = .init(128, 128);
    var layout: ui.Ui = .init(testing.allocator);
    defer layout.deinit();
    layout.setMeasurer(.monospace(0.5, 1.0));

    layout.begin(.{ .size = size });
    {
        layout.open(.{ .width = .grow, .height = .grow, .direction = .top_to_bottom });
        defer layout.close();
        // Black to white across the top half; red to blue down the bottom.
        layout.empty(.{ .width = .grow, .height = .grow, .background_color = .hex(0x000000), .gradient = .{ .to = .hex(0xFFFFFF) } });
        layout.empty(.{ .width = .grow, .height = .grow, .background_color = .hex(0xFF0000), .gradient = .{ .to = .hex(0x0000FF), .toward = .down } });
    }
    const commands = try layout.end();
    try renderer.draw(.{ .texture = target }, size, commands, .black);

    const pixels = try device.readTexture(target, testing.allocator);
    defer testing.allocator.free(pixels);
    const channel = struct {
        fn at(data: []const u8, x: usize, y: usize, index: usize) f32 {
            return @floatFromInt(data[(y * 128 + x) * 4 + index]);
        }
    }.at;

    // Across: dark on the left, light on the right, half way in the middle.
    try testing.expect(channel(pixels, 2, 32, 1) < 20);
    try testing.expect(channel(pixels, 125, 32, 1) > 235);
    try testing.expectApproxEqAbs(128, channel(pixels, 64, 32, 1), 12);
    // Down: red at its top, blue at its bottom.
    try testing.expect(channel(pixels, 64, 66, 0) > 220 and channel(pixels, 64, 66, 2) < 35);
    try testing.expect(channel(pixels, 64, 125, 2) > 220 and channel(pixels, 64, 125, 0) < 35);
}

test "the shader turns a box too, on every GPU backend" {
    const bytes = try systemFont(testing.allocator) orelse return error.SkipZigTest;
    defer testing.allocator.free(bytes);
    for (gpu_backends) |select| {
        var device = try gpuDevice(select) orelse continue;
        defer device.deinit();
        try turnsTheBox(&device, bytes);
    }
}

fn turnsTheBox(device: *rhi.Device, bytes: []const u8) !void {
    const target = try device.createTexture(.{
        .width = 128,
        .height = 128,
        .usage = .{ .sampled = true, .render_target = true },
    });
    defer device.destroyTexture(target);

    var face: font.Font = try .init(bytes);
    var renderer: Renderer = try .init(testing.allocator, device, &face);
    defer renderer.deinit();

    const size: ui.Dimensions = .init(128, 128);

    var layout: ui.Ui = .init(testing.allocator);
    defer layout.deinit();
    layout.setMeasurer(.monospace(0.5, 1.0));

    layout.begin(.{ .size = size });
    {
        layout.open(.{ .width = .grow, .height = .grow, .align_y = .center });
        defer layout.close();
        layout.empty(.{
            .width = .grow,
            .height = .fixed(24),
            .background_color = .hex(0xFF8000),
            .rotate = .degrees(90),
        });
    }
    const commands = try layout.end();

    try renderer.draw(.{ .texture = target }, size, commands, .black);

    const pixels = try device.readTexture(target, testing.allocator);
    defer testing.allocator.free(pixels);

    const channel = struct {
        fn at(data: []const u8, x: usize, y: usize, index: usize) u8 {
            return data[(y * 128 + x) * 4 + index];
        }
    }.at;

    try testing.expect(channel(pixels, 64, 10, 0) > 200);
    try testing.expect(channel(pixels, 10, 64, 0) < 50);
}

test "the shader draws a picture too, on every GPU backend" {
    // The image branch of the shader, in each backend's language. A `float4`
    // sampled where a `float` was expected, a swizzle in the wrong order, a
    // texture bound to the wrong slot: all of them draw nothing and none of
    // them is an error.
    const bytes = try systemFont(testing.allocator) orelse return error.SkipZigTest;
    defer testing.allocator.free(bytes);
    for (gpu_backends) |select| {
        var device = try gpuDevice(select) orelse continue;
        defer device.deinit();
        try drawsThePicture(&device, bytes);
    }
}

fn drawsThePicture(device: *rhi.Device, bytes: []const u8) !void {
    const target = try device.createTexture(.{
        .width = 64,
        .height = 64,
        .usage = .{ .sampled = true, .render_target = true },
    });
    defer device.destroyTexture(target);

    // Orange on the left, blue on the right, and only the left is asked for.
    const sheet = try device.createTexture(.{
        .width = 2,
        .height = 1,
        .format = .rgba8_unorm,
        .usage = .{ .sampled = true },
    });
    defer device.destroyTexture(sheet);
    try device.updateTexture(sheet, &[_]u8{
        0xFF, 0x80, 0x00, 0xFF,
        0x00, 0x00, 0xFF, 0xFF,
    }, 2 * 4);

    var face: font.Font = try .init(bytes);
    var renderer: Renderer = try .init(testing.allocator, device, &face);
    defer renderer.deinit();
    renderer.setTextures(&.{sheet});

    const size: ui.Dimensions = .init(64, 64);

    var layout: ui.Ui = .init(testing.allocator);
    defer layout.deinit();
    layout.setMeasurer(.monospace(0.5, 1.0));

    layout.begin(.{ .size = size });
    layout.empty(.{
        .width = .grow,
        .height = .grow,
        .image = .{ .texture = 0, .source = .init(0, 0, 0.5, 1) },
    });
    const commands = try layout.end();

    try renderer.draw(.{ .texture = target }, size, commands, .black);

    const pixels = try device.readTexture(target, testing.allocator);
    defer testing.allocator.free(pixels);

    const middle = (32 * 64 + 32) * 4;
    try testing.expect(pixels[middle] > 200);
    try testing.expectApproxEqAbs(128, @as(f32, @floatFromInt(pixels[middle + 1])), 12);
    try testing.expect(pixels[middle + 2] < 50);
}

test "a picture is one instance, tinted, with the source rectangle as its uv" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const texture = try fixture.device.createTexture(.{
        .width = 4,
        .height = 4,
        .usage = .{ .sampled = true },
    });
    defer fixture.device.destroyTexture(texture);
    fixture.renderer.setTextures(&.{texture});

    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(10, 20, 30, 40), .config = .{ .image = .{
            .texture = 0,
            .source = .init(0.25, 0.5, 0.25, 0.5),
            .tint = .hex(0xFF8000),
        } } },
    }, .init(200, 200));

    const instances = fixture.renderer.instances.items;
    try testing.expectEqual(@as(usize, 1), instances.len);
    try testing.expectEqual(Instance.Kind.image, instances[0].textured);
    // The uv is the source rectangle as two corners, not as a position and a
    // size - which is what the vertex shader interpolates between.
    try testing.expectEqual([4]f32{ 0.25, 0.5, 0.5, 1.0 }, instances[0].uv);
    try testing.expectEqual(ui.Color.hex(0xFF8000).array(), instances[0].color);

    // And the batch asks for that texture rather than the atlas.
    try testing.expectEqual(@as(usize, 1), fixture.renderer.batches.items.len);
    try testing.expect(fixture.renderer.batches.items[0].texture != null);
}

test "a nine-slice keeps its borders and stretches its centre" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const texture = try fixture.device.createTexture(.{ .width = 12, .height = 12, .usage = .{ .sampled = true } });
    defer fixture.device.destroyTexture(texture);
    fixture.renderer.setTextures(&.{texture});

    try fixture.renderer.build(&.{.{
        .bounding_box = .init(10, 20, 100, 60),
        .config = .{ .image = .{
            .texture = 0,
            .corner_radius = .all(4),
            .nine_slice = .{
                .source_left = 0.25,
                .source_right = 0.25,
                .source_top = 0.25,
                .source_bottom = 0.25,
                .border = .all(12),
            },
        } },
    }}, .init(200, 200));

    const instances = fixture.renderer.instances.items;
    try testing.expectEqual(@as(usize, 9), instances.len);
    try testing.expectEqual([4]f32{ 10, 20, 12, 12 }, instances[0].rect);
    try testing.expectEqual([4]f32{ 4, 0, 0, 0 }, instances[0].radii);
    try testing.expectEqual([4]f32{ 22, 32, 76, 36 }, instances[4].rect);
    try testing.expectEqual([4]f32{ 0.25, 0.25, 0.75, 0.75 }, instances[4].uv);
    try testing.expectEqual([4]f32{ 98, 68, 12, 12 }, instances[8].rect);
    try testing.expectEqual(@as(usize, 1), fixture.renderer.batches.items.len);
}

test "the background of an image is a rectangle under it" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const texture = try fixture.device.createTexture(.{
        .width = 4,
        .height = 4,
        .usage = .{ .sampled = true },
    });
    defer fixture.device.destroyTexture(texture);
    fixture.renderer.setTextures(&.{texture});

    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .image = .{
            .texture = 0,
            .background_color = .hex(0x112233),
        } } },
    }, .init(200, 200));

    const instances = fixture.renderer.instances.items;
    try testing.expectEqual(@as(usize, 2), instances.len);
    try testing.expectEqual(Instance.Kind.shape, instances[0].textured);
    try testing.expectEqual(Instance.Kind.image, instances[1].textured);
}

test "a texture nobody registered draws the background and nothing else" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    // No table at all, and a command naming slot seven.
    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 10, 10), .config = .{ .image = .{
            .texture = 7,
            .background_color = .hex(0x112233),
        } } },
    }, .init(200, 200));

    // A missing picture rather than a crash.
    try testing.expectEqual(@as(usize, 1), fixture.renderer.instances.items.len);
    try testing.expectEqual(Instance.Kind.shape, fixture.renderer.instances.items[0].textured);
}

test "two pictures from one sheet stay one draw, and two sheets do not" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const one = try fixture.device.createTexture(.{ .width = 4, .height = 4, .usage = .{ .sampled = true } });
    defer fixture.device.destroyTexture(one);
    const two = try fixture.device.createTexture(.{ .width = 4, .height = 4, .usage = .{ .sampled = true } });
    defer fixture.device.destroyTexture(two);
    fixture.renderer.setTextures(&.{ one, two });

    // Two slices of the same sheet: one batch, which is the whole reason the
    // source rectangle is there.
    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 16, 16), .config = .{ .image = .{ .texture = 0, .source = .init(0, 0, 0.5, 1) } } },
        .{ .bounding_box = .init(16, 0, 16, 16), .config = .{ .image = .{ .texture = 0, .source = .init(0.5, 0, 0.5, 1) } } },
    }, .init(200, 200));
    try testing.expectEqual(@as(usize, 1), fixture.renderer.batches.items.len);

    // Two different sheets: two batches, because one texture is bound at a
    // time and there is nowhere else to put the second.
    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 16, 16), .config = .{ .image = .{ .texture = 0 } } },
        .{ .bounding_box = .init(16, 0, 16, 16), .config = .{ .image = .{ .texture = 1 } } },
    }, .init(200, 200));
    try testing.expectEqual(@as(usize, 2), fixture.renderer.batches.items.len);
}

test "a picture between two labels breaks the batch and the labels rejoin" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const sheet = try fixture.device.createTexture(.{ .width = 4, .height = 4, .usage = .{ .sampled = true } });
    defer fixture.device.destroyTexture(sheet);
    fixture.renderer.setTextures(&.{sheet});

    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 40, 20), .config = .{ .text = .{ .text = "one", .color = .white, .font_size = 16 } } },
        .{ .bounding_box = .init(0, 20, 16, 16), .config = .{ .image = .{ .texture = 0 } } },
        .{ .bounding_box = .init(0, 40, 40, 20), .config = .{ .text = .{ .text = "two", .color = .white, .font_size = 16 } } },
    }, .init(200, 200));

    // Atlas, sheet, atlas: three bindings and so three draws. A shape would
    // have joined whichever of them it landed in.
    try testing.expectEqual(@as(usize, 3), fixture.renderer.batches.items.len);
}

test "a wave moves a glyph and leaves the pen where it was" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    // A wave straight down, standing still, at its crest on the first letter.
    const effects = [_]ui.markup.Effect{.{ .wave = .{
        .cycle = .{ .width = 100, .frequency = 0, .amplitude = 0.5 },
    } }};

    fixture.renderer.setTime(0);
    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 200, 20), .config = .{ .text = .{
            .text = "ab",
            .color = .white,
            .font_size = 16,
            .effects = &effects,
        } } },
    }, .init(200, 200));

    try testing.expect(fixture.renderer.instances.items.len >= 2);
    // Copied, because the next build refills the same list - comparing two
    // slices of it would be comparing a thing with itself.
    const with = fixture.renderer.instances.items[0];

    // The same run with no effects, to compare against.
    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 200, 20), .config = .{ .text = .{
            .text = "ab",
            .color = .white,
            .font_size = 16,
        } } },
    }, .init(200, 200));
    const without = fixture.renderer.instances.items[0];

    // The box is untouched - a wave moves where a letter is drawn, not where
    // the next one starts, or the word would stretch as it went.
    try testing.expectEqual(without.rect, with.rect);
    // What changed is where the motion puts it: eight pixels down, which is
    // half an em at sixteen.
    try testing.expectApproxEqAbs(@as(f32, 8), with.origin[1] - without.origin[1], 0.01);
}

test "a typewriter hides the letters it has not reached" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const effects = [_]ui.markup.Effect{.{ .reveal = .{
        .kind = .type,
        .speed = 2,
        .clock = 1234,
    } }};

    const frame = struct {
        fn run(f: *Fixture, e: []const ui.markup.Effect) !usize {
            try f.renderer.build(&.{
                .{ .bounding_box = .init(0, 0, 200, 20), .config = .{ .text = .{
                    .text = "abcdef",
                    .color = .white,
                    .font_size = 16,
                    .effects = e,
                } } },
            }, .init(200, 200));
            return f.renderer.instances.items.len;
        }
    }.run;

    // The clock starts on the frame the effect is first seen, so nothing has
    // arrived yet.
    fixture.renderer.setTime(10);
    try testing.expectEqual(@as(usize, 0), try frame(fixture, &effects));

    // A second later, two letters at two a second.
    fixture.renderer.setTime(11);
    try testing.expectEqual(@as(usize, 2), try frame(fixture, &effects));

    // And eventually all of them.
    fixture.renderer.setTime(20);
    try testing.expectEqual(@as(usize, 6), try frame(fixture, &effects));
}

test "a gradient colours the letters differently from each other" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    const effects = [_]ui.markup.Effect{.{ .gradient = .{ .speed = 0 } }};

    fixture.renderer.setTime(0);
    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 200, 20), .config = .{ .text = .{
            .text = "abcd",
            .color = .white,
            .font_size = 16,
            .effects = &effects,
        } } },
    }, .init(200, 200));

    const instances = fixture.renderer.instances.items;
    try testing.expect(instances.len >= 2);
    // Ply's rainbow puts a stop at every character, so no two next to each
    // other are the same.
    try testing.expect(!std.meta.eql(instances[0].color, instances[1].color));
}

test "a run with no effects takes the path it always did" {
    const fixture = try Fixture.init(testing.allocator) orelse return error.SkipZigTest;
    defer fixture.deinit(testing.allocator);

    fixture.renderer.setTime(3.5);
    try fixture.renderer.build(&.{
        .{ .bounding_box = .init(0, 0, 200, 20), .config = .{ .text = .{
            .text = "plain",
            .color = .white,
            .font_size = 16,
        } } },
    }, .init(200, 200));

    // Whatever the clock says, an unanimated glyph is not turned.
    for (fixture.renderer.instances.items) |instance| {
        try testing.expectEqual([4]f32{ 1, 0, 0, 1 }, instance.motion);
        try testing.expectEqual([2]f32{ 0, 0 }, instance.origin);
    }
}

test {
    _ = common;
}
