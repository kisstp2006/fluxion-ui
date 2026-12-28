// SPDX-License-Identifier: MIT OR Apache-2.0

//! zig build trace -- <out>: the scene file the C tests replay
//! (UnitTests/RendererCoreTest/UI/ui_trace.c), run over the last Zig version
//! of this library through shim.zig, which gives it fluxion_ui.h. Its output
//! is Data/UnitTests/UI/zig_trace.bin; the pixels it writes beside it are the
//! Zig library's, which drew the edges of letters otherwise.

const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});
    const old = b.dependency("fluxion_ui_zig", .{ .target = target, .optimize = optimize });
    const font = old.builder.dependency("fluxion_font", .{ .target = target, .optimize = optimize }).module("fluxion_font");
    const ui = old.module("fluxion_ui");
    const header = b.path("../../Code/RendererCore/UI");
    const basics = b.dependency("fluxion_foundation", .{}).path("Code/Foundation/Basics");
    const math = b.dependency("fluxion_math", .{}).path("Code/Foundation/Math");

    // The renderers, with stand-ins for the GPU packages: the CPU one is
    // traced, and the RHI one only builds its frames.
    const render = b.addWriteFiles();
    _ = render.addCopyDirectory(old.path("src/render"), "render", .{});
    const all = render.add("render/all.zig",
        \\pub const raster = @import("raster.zig");
        \\pub const Atlas = @import("Atlas.zig");
        \\pub const rhi = @import("rhi.zig");
        \\
    );
    const render_mod = b.createModule(.{
        .root_source_file = all,
        .target = target,
        .optimize = optimize,
        .imports = &.{
            .{ .name = "fluxion_ui", .module = ui },
            .{ .name = "fluxion_font", .module = font },
            .{ .name = "fluxion_rhi", .module = b.createModule(.{ .root_source_file = b.path("fake/rhi.zig") }) },
            .{ .name = "fluxion_shader", .module = b.createModule(.{ .root_source_file = b.path("fake/shader.zig") }) },
        },
    });

    const c = b.addTranslateC(.{ .root_source_file = header.path(b, "fluxion_ui.h"), .target = target, .optimize = optimize });
    c.addIncludePath(basics);
    c.addIncludePath(math);
    const shim = b.addLibrary(.{ .name = "fluxion_ui_zig", .linkage = .static, .root_module = b.createModule(.{
        .root_source_file = b.path("shim.zig"),
        .target = target,
        .optimize = optimize,
        .link_libc = true,
        .imports = &.{
            .{ .name = "fluxion_ui", .module = ui },
            .{ .name = "fluxion_font", .module = font },
            .{ .name = "render", .module = render_mod },
            .{ .name = "c", .module = c.createModule() },
        },
    }) });

    const exe_mod = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    for ([_]std.Build.LazyPath{ header, basics, math }) |dir| exe_mod.addIncludePath(dir);
    exe_mod.addCSourceFile(.{ .file = b.path("../../UnitTests/RendererCoreTest/UI/ui_trace.c"), .flags = &.{ "-std=c11", "-ffp-contract=off", "-DUI_TRACE_ZIG" } });
    exe_mod.linkLibrary(shim);
    const run = b.addRunArtifact(b.addExecutable(.{ .name = "ui-trace-zig", .root_module = exe_mod }));
    run.addArg("--write");
    run.addPassthruArgs();
    b.step("trace", "Write the Zig library's trace and pixels").dependOn(&run.step);
}
