// SPDX-License-Identifier: MIT OR Apache-2.0

// Only the types rhi.zig's frame building names, for tracing it without a GPU.
pub const types = struct {
    pub const Error = error{GpuFailure};
    pub const Texture = struct { id: u32 };
    pub const Sampler = struct { id: u32 };
    pub const Shader = struct { id: u32 };
    pub const Pipeline = struct { id: u32 };
    pub const Buffer = struct { id: u32 };
    pub const Rect = struct { x: i32, y: i32, width: u32, height: u32 };
    pub const RenderTarget = union(enum) { texture: Texture };
};
pub const Device = struct {};
pub const CommandList = struct {};
