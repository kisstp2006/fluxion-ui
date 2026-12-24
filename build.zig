// SPDX-License-Identifier: MIT OR Apache-2.0

const std = @import("std");

// -ffp-contract=off: no multiply and add is fused, so every number is the one
// the arithmetic as written gives, as the Zig library's were.
// -fno-math-errno: a floor is the instruction, with no errno check.
const c_flags: []const []const u8 = &.{ "-std=c11", "-Wall", "-Wextra", "-Werror", "-ffp-contract=off", "-fno-math-errno" };
const core_dir = "Code/RendererCore/UI/";
const impl_dir = core_dir ++ "Implementation/";
const test_dir = "UnitTests/RendererCoreTest/UI/";
const trace = "Data/UnitTests/UI/zig_trace.bin";
const raster_trace = "Data/UnitTests/UI/zig_raster.bin";

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{ .default_target = oldestProcessor(b) });
    const optimize = b.standardOptimizeOption(.{});
    // The core is always optimised: a Debug build of it says nothing.
    const core_optimize: std.lang.Optimize = if (optimize == .debug) .fast else optimize;
    const wasm = target.result.cpu.arch.isWasm();
    const font = b.dependency("fluxion_font", .{ .target = target });

    const static = coreLibrary(b, target, core_optimize, "fluxion_ui_static", .static);
    const shared = coreLibrary(b, target, core_optimize, "fluxion_ui", .dynamic);
    shared.root_module.linkLibrary(nativeOf(font, "fluxion_font_static"));
    const native = b.step("native", "Build the C core as a static and a shared library, with its headers");
    native.dependOn(&b.addInstallArtifact(static, .{}).step);
    if (!wasm) native.dependOn(&b.addInstallArtifact(shared, .{}).step);
    b.getInstallStep().dependOn(native);

    // zig build test: the C API from C, against what the Zig library did.
    const test_step = b.step("test", "Run the C API tests, and build the core for a browser");
    const c_test_mod = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    includes(b, c_test_mod);
    c_test_mod.addCSourceFiles(.{ .root = b.path(test_dir), .files = &.{"ui_trace.c"}, .flags = c_flags });
    c_test_mod.linkLibrary(static);
    c_test_mod.linkLibrary(nativeOf(font, "fluxion_font_static"));
    const c_test = b.addExecutable(.{ .name = "fluxion-ui-c-tests", .root_module = c_test_mod });
    const run_c_test = b.addRunArtifact(c_test);
    run_c_test.addFileArg(b.path(trace));
    run_c_test.addFileArg(b.path(raster_trace));
    run_c_test.expectExitCode(0);
    test_step.dependOn(&run_c_test.step);
    const kit_test_mod = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    includes(b, kit_test_mod);
    kit_test_mod.addCSourceFile(.{ .file = b.path(test_dir ++ "ui_kit_test.c"), .flags = c_flags });
    kit_test_mod.linkLibrary(static);
    kit_test_mod.linkLibrary(nativeOf(font, "fluxion_font_static"));
    const run_kit_test = b.addRunArtifact(b.addExecutable(.{ .name = "fluxion-ui-kit-tests", .root_module = kit_test_mod }));
    run_kit_test.expectExitCode(0);
    test_step.dependOn(&run_kit_test.step);
    for ([_]std.Target.Os.Tag{ .freestanding, .wasi }) |os| {
        const page = b.resolveTargetQuery(.{ .cpu_arch = .wasm32, .os_tag = os });
        test_step.dependOn(&coreLibrary(b, page, .small, "fluxion_ui_page", .static).step);
    }

    // zig build test-c3: the C3 module's tests, against the static library.
    const c3c = b.option([]const u8, "c3c", "Path to the C3 compiler (c3c)") orelse "c3c";
    const c3 = b.addSystemCommand(&.{ c3c, "compile-test", "--test-quiet" });
    c3.addFileArg2(b.path(core_dir ++ "C3/fluxion_ui.c3"), .{ .make_absolute = true });
    c3.addFileArg2(b.path(test_dir ++ "fluxion_ui_test.c3"), .{ .make_absolute = true });
    c3.addFileArg2(font.path("Code/RendererCore/Fonts/C3/fluxion_font.c3"), .{ .make_absolute = true });
    c3.addFileArg2(b.dependency("fluxion_math", .{}).path("Code/Foundation/Math/C3/fluxion_math.c3"), .{ .make_absolute = true });
    c3.addArg("-l");
    c3.addFileArg2(static.getEmittedBin(), .{ .make_absolute = true });
    c3.addArg("-l");
    c3.addFileArg2(nativeOf(font, "fluxion_font_static").getEmittedBin(), .{ .make_absolute = true });
    if (target.result.os.tag == .windows) c3.addArgs(&.{ "-l", "kernel32" });
    c3.addArg("--obj-out");
    _ = c3.addOutputDirectoryArg2("c3-obj", .{ .make_absolute = true });
    c3.addArg("-o");
    _ = c3.addOutputFileArg2("fluxion-ui-c3-tests", .{ .make_absolute = true });
    const c3_scratch = b.addWriteFiles();
    _ = c3_scratch.add("README", "c3c working directory");
    c3.setCwd(c3_scratch.getDirectory());
    b.step("test-c3", "Run the C3 module's tests").dependOn(&c3.step);

    // zig build test-managed: the C# layer against the shared library.
    const dotnet = b.option([]const u8, "dotnet", "Path to the .NET SDK's dotnet") orelse "dotnet";
    const managed = b.addSystemCommand(&.{ dotnet, "run", "--project" });
    managed.addFileArg(b.path(test_dir ++ "Fluxion.UI.Tests/Fluxion.UI.Tests.csproj"));
    managed.addArgs(&.{ "--configuration", "Release" });
    managed.addDirectoryArg2(shared.getEmittedBin().dirname(), .{ .prefix = "--property:FluxionUiNativeDir=", .make_absolute = true });
    fontProject(managed, font);
    b.step("test-managed", "Run the C# layer's tests (.NET 10)").dependOn(&managed.step);
    // zig build test-aot: the same compiled ahead of time, as the engine is.
    const publish = b.addSystemCommand(&.{ dotnet, "publish", "--configuration", "Release", "--use-current-runtime", "--property:PublishAot=true" });
    publish.addFileArg(b.path(test_dir ++ "Fluxion.UI.Tests/Fluxion.UI.Tests.csproj"));
    publish.addDirectoryArg2(shared.getEmittedBin().dirname(), .{ .prefix = "--property:FluxionUiNativeDir=", .make_absolute = true });
    fontProject(publish, font);
    const published = publish.addOutputDirectoryArg2("aot", .{ .prefix = "--output=", .make_absolute = true });
    const run_aot = std.Build.Step.Run.create(b, "run the C# tests ahead of time");
    run_aot.addFileArg(published.path(b, if (target.result.os.tag == .windows) "Fluxion.UI.Tests.exe" else "Fluxion.UI.Tests"));
    run_aot.has_side_effects = true;
    b.step("test-aot", "Run the C# layer's tests compiled ahead of time (NativeAOT)").dependOn(&run_aot.step);

    // zig build bench [-- --out ui.json]: the Zig library's cases from its seed.
    const bench_mod = b.createModule(.{ .target = target, .optimize = core_optimize, .link_libc = true });
    includes(b, bench_mod);
    bench_mod.addCSourceFile(.{ .file = b.path("Tools/Bench/bench.c"), .flags = c_flags ++ &[_][]const u8{"-O3"} });
    bench_mod.linkLibrary(static);
    bench_mod.linkLibrary(nativeOf(font, "fluxion_font_static"));
    const bench = b.addExecutable(.{ .name = "fluxion-ui-bench", .root_module = bench_mod });
    const run_bench = b.addRunArtifact(bench);
    run_bench.addPassthruArgs();
    b.step("bench", "Time frames at 1k and 10k elements, input, and typing").dependOn(&run_bench.step);

    // zig build rhi / test-rhi: the GPU renderer over Fluxion RHI and Fluxion
    // Shader, which only a program drawing through them needs.
    const rhi_dep = b.lazyDependency("fluxion_rhi", .{ .target = target }) orelse return;
    const shader_dep = b.lazyDependency("fluxion_shader", .{ .target = target }) orelse return;
    const rhi_mod = b.createModule(.{ .target = target, .optimize = core_optimize, .link_libc = true, .pic = true });
    includes(b, rhi_mod);
    // C11 still, with C23's #embed for its shader, Data/Base/Shaders/UI/ui.fxs.
    rhi_mod.addCSourceFile(.{ .file = b.path(impl_dir ++ "fluxion_ui_rhi.c"), .flags = c_flags ++ &[_][]const u8{ "-O3", "-Wno-c23-extensions" } });
    rhi_mod.linkLibrary(nativeOf(rhi_dep, "fluxion_rhi_static"));
    rhi_mod.linkLibrary(nativeOf(shader_dep, "fluxion_shader_static"));
    const rhi_lib = b.addLibrary(.{ .name = "fluxion_ui_rhi_static", .linkage = .static, .root_module = rhi_mod });
    rhi_lib.installHeader(b.path(core_dir ++ "fluxion_ui_rhi.h"), "fluxion_ui_rhi.h");
    b.step("rhi", "Build the GPU renderer over Fluxion RHI").dependOn(&b.addInstallArtifact(rhi_lib, .{}).step);
    const rhi_test_mod = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = true });
    includes(b, rhi_test_mod);
    rhi_test_mod.addCSourceFile(.{ .file = b.path(test_dir ++ "ui_rhi_test.c"), .flags = c_flags });
    for ([_]*std.Build.Step.Compile{ rhi_lib, static, nativeOf(font, "fluxion_font_static"), nativeOf(rhi_dep, "fluxion_rhi_static"), nativeOf(shader_dep, "fluxion_shader_static") }) |lib|
        rhi_test_mod.linkLibrary(lib);
    if (target.result.os.tag == .windows) for ([_][]const u8{ "user32", "gdi32", "opengl32" }) |lib| rhi_test_mod.linkSystemLibrary(lib, .{});
    const run_rhi_test = b.addRunArtifact(b.addExecutable(.{ .name = "fluxion-ui-rhi-tests", .root_module = rhi_test_mod }));
    run_rhi_test.expectExitCode(0);
    b.step("test-rhi", "Draw a frame on every GPU backend this machine has, against the CPU renderer").dependOn(&run_rhi_test.step);
}

/// Fluxion.Font as pinned, and its shared library, for the C# layer's
/// reference to it.
fn fontProject(run: *std.Build.Step.Run, font: *std.Build.Dependency) void {
    run.addFileArg2(font.path("Code/RendererCore/Fonts/Managed/Fluxion.Font.csproj"), .{ .prefix = "--property:FluxionFontProject=", .make_absolute = true });
    run.addDirectoryArg2(nativeOf(font, "fluxion_font").getEmittedBin().dirname(), .{ .prefix = "--property:FluxionFontNativeDir=", .make_absolute = true });
}

/// The headers the core and everything over it include: its own, Fluxion
/// Font's, Fluxion Math's and the Foundation's, with its stand-ins for a C
/// library where a browser build has none.
fn includes(b: *std.Build, m: *std.Build.Module) void {
    m.addIncludePath(b.path(core_dir));
    const foundation = b.dependency("fluxion_foundation", .{});
    m.addIncludePath(foundation.path("Code/Foundation/Basics"));
    m.addIncludePath(foundation.path("Code/Foundation/Testing"));
    m.addIncludePath(b.dependency("fluxion_math", .{}).path("Code/Foundation/Math"));
    m.addIncludePath(b.dependency("fluxion_font", .{}).path("Code/RendererCore/Fonts"));
    if (m.resolved_target.?.result.os.tag == .freestanding) m.addIncludePath(foundation.path("Code/Foundation/Basics/freestanding"));
}

/// A library a dependency builds for its `native` step.
fn nativeOf(dep: *std.Build.Dependency, name: []const u8) *std.Build.Step.Compile {
    const native = dep.builder.top_level_steps.get("native") orelse @panic("no native step");
    for (native.step.dependencies.items) |step| {
        const install = step.cast(std.Build.Step.InstallArtifact) orelse continue;
        if (std.mem.eql(u8, install.artifact.name, name)) return install.artifact;
    }
    std.debug.panic("no {s} in the native step", .{name});
}

fn coreLibrary(
    b: *std.Build,
    target: std.Build.ResolvedTarget,
    optimize: std.lang.Optimize,
    name: []const u8,
    linkage: std.builtin.LinkMode,
) *std.Build.Step.Compile {
    const shared = linkage == .dynamic;
    const m = b.createModule(.{ .target = target, .optimize = optimize, .link_libc = target.result.os.tag != .freestanding, .pic = true });
    includes(b, m);
    // A fast build of the core is -O3, what Zig's ReleaseFast gives Zig code
    // (Zig gives C -O2).
    const fast: []const []const u8 = if (optimize == .fast) &.{"-O3"} else &.{};
    const exported: []const []const u8 = if (shared) &.{ "-DFX_UI_SHARED", "-DFX_UI_BUILD" } else &.{};
    const flags = std.mem.concat(b.allocator, []const u8, &.{ c_flags, fast, exported }) catch @panic("out of memory");
    // One translation unit, which includes the others: see fluxion_ui_unit.c.
    m.addCSourceFiles(.{ .root = b.path(impl_dir), .files = &.{"fluxion_ui_unit.c"}, .flags = flags });
    const lib = b.addLibrary(.{ .name = name, .linkage = linkage, .root_module = m });
    // Its stack probes (__chkstk_ms on Windows) come from compiler-rt, which a
    // C3 or C program linking the static library would not otherwise have.
    if (!shared) lib.bundle_compiler_rt = true;
    lib.installHeader(b.path(core_dir ++ "fluxion_ui.h"), "fluxion_ui.h");
    lib.installHeader(b.path(core_dir ++ "fluxion_ui_draw.h"), "fluxion_ui_draw.h");
    lib.installHeader(b.path(core_dir ++ "fluxion_ui_kit.h"), "fluxion_ui_kit.h");
    lib.installHeader(b.dependency("fluxion_font", .{}).path("Code/RendererCore/Fonts/fluxion_font.h"), "fluxion_font.h");
    lib.installHeader(b.dependency("fluxion_math", .{}).path("Code/Foundation/Math/fluxion_math.h"), "fluxion_math.h");
    lib.installHeader(b.dependency("fluxion_foundation", .{}).path("Code/Foundation/Basics/fluxion_basics.h"), "fluxion_basics.h");
    return lib;
}

/// The oldest processor the library runs on, stated so that it does not depend
/// on the building computer's own: x86-64-v3 (AVX2 and FMA), as the games
/// compiled ahead of time are for. `-Dcpu` names another. A computer of another
/// kind builds for itself.
fn oldestProcessor(b: *std.Build) std.Target.Query {
    if (b.graph.host.result.cpu.arch != .x86_64) return .{};
    return .{ .cpu_model = .{ .explicit = &std.Target.x86.cpu.x86_64_v3 } };
}
