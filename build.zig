// SPDX-License-Identifier: BSD-2-Clause

const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    // fluxion-math: `Vec2`, and nothing else yet. A layout is arithmetic, and
    // this is the package whose job that is.
    const math = b.dependency("fluxion_math", .{
        .target = target,
        .optimize = optimize,
    });

    // fluxion-font: where one emoji's characters end, which is where a caret
    // stops - and, for the renderer, the glyphs themselves.
    const typeface = b.dependency("fluxion_font", .{
        .target = target,
        .optimize = optimize,
    });

    // The importable module. Consumers do:
    //   const ui = @import("fluxion_ui");
    //
    // There is no renderer in here and there will not be. What comes out of a
    // frame is a list of `commands.RenderCommand`, and what draws them is
    // somebody else - see the README. A ready-made one for fluxion-rhi is in
    // `src/render/rhi.zig`: it names the rhi and the shader compiler, which this
    // package does not depend on, so a program that wants it builds it from that
    // file with its own - `b.createModule(.{ .root_source_file =
    // ui.path("src/render/rhi.zig"), ... })`.
    const mod = b.addModule("fluxion_ui", .{
        .root_source_file = b.path("src/root.zig"),
        .target = target,
        .optimize = optimize,
        .imports = &.{
            .{ .name = "fluxion_math", .module = math.module("fluxion_math") },
            .{ .name = "fluxion_font", .module = typeface.module("fluxion_font") },
        },
    });

    // -------------------------------------------------------------------
    // The CPU renderer
    // -------------------------------------------------------------------

    // A third module: the same picture as `fluxion_ui_rhi`, drawn on the
    // CPU into a buffer of pixels. Consumers do:
    //   const raster = @import("fluxion_ui_raster");
    //
    // Nothing lazy about it. It needs the font, which the library fetches
    // anyway, and no GPU - which is the whole point of it: a shared-memory
    // window, a framebuffer on a machine with no driver, a test.
    const raster_mod = b.addModule("fluxion_ui_raster", .{
        .root_source_file = b.path("src/render/raster.zig"),
        .target = target,
        .optimize = optimize,
        .imports = &.{
            .{ .name = "fluxion_ui", .module = mod },
            .{ .name = "fluxion_font", .module = typeface.module("fluxion_font") },
        },
    });

    // zig build test
    const tests = b.addTest(.{
        .name = "fluxion-ui-tests",
        .root_module = mod,
    });
    const run_tests = b.addRunArtifact(tests);
    const test_step = b.step("test", "Run the library test suite");
    test_step.dependOn(&run_tests.step);

    // The CPU renderer's tests draw into buffers and read the pixels back,
    // so they run everywhere - no GPU, no window, no display.
    const raster_tests = b.addTest(.{
        .name = "fluxion-ui-raster-tests",
        .root_module = raster_mod,
    });
    test_step.dependOn(&b.addRunArtifact(raster_tests).step);

    // zig build bench [-- --out ui.json]: frames at 1k and 10k elements,
    // input, and the glyph atlas, timed. Always optimised, the library and
    // what it is built on too: a debug build's timings say nothing.
    {
        const bench_optimize: std.lang.Optimize = if (optimize == .debug) .fast else optimize;
        const bench_math = b.dependency("fluxion_math", .{ .target = target, .optimize = bench_optimize });
        const bench_font = b.dependency("fluxion_font", .{ .target = target, .optimize = bench_optimize });
        const bench_lib = b.createModule(.{
            .root_source_file = b.path("src/root.zig"),
            .target = target,
            .optimize = bench_optimize,
            .imports = &.{
                .{ .name = "fluxion_math", .module = bench_math.module("fluxion_math") },
                .{ .name = "fluxion_font", .module = bench_font.module("fluxion_font") },
            },
        });
        const bench_atlas = b.createModule(.{
            .root_source_file = b.path("src/render/Atlas.zig"),
            .target = target,
            .optimize = bench_optimize,
            .imports = &.{.{ .name = "fluxion_font", .module = bench_font.module("fluxion_font") }},
        });
        const bench = b.addExecutable(.{
            .name = "fluxion-ui-bench",
            .root_module = b.createModule(.{
                .root_source_file = b.path("bench/bench.zig"),
                .target = target,
                .optimize = bench_optimize,
                .imports = &.{
                    .{ .name = "fluxion_ui", .module = bench_lib },
                    .{ .name = "fluxion_font", .module = bench_font.module("fluxion_font") },
                    .{ .name = "ui_atlas", .module = bench_atlas },
                },
            }),
        });
        const run_bench = b.addRunArtifact(bench);
        run_bench.addPassthruArgs();
        b.step("bench", "Time frames at 1k and 10k elements, input, and the glyph atlas").dependOn(&run_bench.step);
    }

    // zig build docs -> zig-out/docs
    const docs_lib = b.addLibrary(.{
        .name = "fluxion-ui",
        .root_module = mod,
    });
    const install_docs = b.addInstallDirectory(.{
        .source_dir = docs_lib.getEmittedDocs(),
        .install_dir = .prefix,
        .install_subdir = "docs",
    });
    const docs_step = b.step("docs", "Generate API documentation into zig-out/docs");
    docs_step.dependOn(&install_docs.step);
}
