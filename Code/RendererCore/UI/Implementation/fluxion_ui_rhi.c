/* SPDX-License-Identifier: BSD-2-Clause */
/* The commands through Fluxion RHI: fx_ui_batcher's instances in one buffer,
 * drawn a batch at a time under one shader that tells a rectangle, a border,
 * a shadow, a glyph, a colour glyph and a picture apart by the instance's
 * kind. */

#include <stdlib.h>
#include <string.h>

#include "fluxion_ui_rhi.h"
#include "fluxion_shader.h"

/* One source, compiled at startup to GLSL, GLSL ES, HLSL and SPIR-V by
 * Fluxion Shader, so the four backends' versions cannot drift apart. */
static const char ui_shader[] =
    "attribute vec2 a_corner : 0;\n"
    "attribute vec4 a_rect : 1;\n"
    "attribute vec4 a_color : 2;\n"
    "attribute vec4 a_radii : 3;\n"
    "attribute vec4 a_uv : 4;\n"
    "attribute vec4 a_params : 5;\n"
    "attribute vec4 a_motion : 6;\n"
    "attribute vec4 a_fade : 7;\n"
    "varying vec2 v_local;\n"
    "varying vec2 v_half;\n"
    "varying vec4 v_color;\n"
    "varying vec4 v_radii;\n"
    "varying vec2 v_uv;\n"
    "varying float v_border;\n"
    "varying float v_textured;\n"
    /* A border's four widths; a shadow's caster, its box and its corners. */
    "varying vec4 v_sides;\n"
    "varying vec4 v_caster;\n"
    "uniform Frame : 0 { vec4 u_viewport; }\n"
    "texture2d u_atlas : 0;\n"
    "float roundedBox(vec2 p, vec2 b, vec4 r) {\n"
    "    float radius = (p.x > 0.0) ? ((p.y < 0.0) ? r.y : r.z) : ((p.y < 0.0) ? r.x : r.w);\n"
    "    vec2 q = abs(p) - b + radius;\n"
    "    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;\n"
    "}\n"
    "vertex {\n"
    "    vec2 pixel = a_rect.xy + a_corner * a_rect.zw;\n"
    "    pixel = vec2(a_motion.x * pixel.x + a_motion.z * pixel.y, a_motion.y * pixel.x + a_motion.w * pixel.y) + a_params.zw;\n"
    "    v_local = (a_corner - 0.5) * a_rect.zw;\n"
    "    v_half = a_rect.zw * 0.5;\n"
    "    float t = (a_params.y < 0.5) ? dot(a_corner, a_uv.xy) : 0.0;\n"
    "    v_color = mix(a_color, a_fade, t);\n"
    "    v_radii = a_radii;\n"
    "    v_uv = mix(a_uv.xy, a_uv.zw, a_corner);\n"
    "    v_border = a_params.x;\n"
    "    v_textured = a_params.y;\n"
    "    v_sides = a_fade;\n"
    "    v_caster = a_uv;\n"
    "    position = vec4(pixel.x / u_viewport.x * 2.0 - 1.0, 1.0 - pixel.y / u_viewport.y * 2.0, 0.0, 1.0);\n"
    "}\n"
    "fragment {\n"
    /* A shadow: the box's distance through the logistic curve, within a
     * percent of a Gaussian blur's edge, cut out under its caster. */
    "    if (v_textured > 3.5) {\n"
    "        float sigma = max(v_border, 0.01);\n"
    "        vec2 core = max(v_half - vec2(3.0 * sigma), vec2(0.0));\n"
    "        float d = roundedBox(v_local, core, v_radii);\n"
    "        float soft = 1.0 / (1.0 + exp(min(1.702 * d / sigma, 60.0)));\n"
    "        if (v_caster.z > 0.0) {\n"
    "            float caster = roundedBox(v_local - v_caster.xy, v_caster.zw, v_sides);\n"
    "            soft = soft * (1.0 - clamp(0.5 - caster, 0.0, 1.0));\n"
    "        }\n"
    "        target = vec4(v_color.rgb, v_color.a * soft);\n"
    /* An emoji: premultiplied in the atlas, divided back out for the
     * straight-alpha blend. */
    "    } else if (v_textured > 2.5) {\n"
    "        vec4 texel = sample(u_atlas, v_uv);\n"
    "        target = vec4(texel.rgb / max(texel.a, 0.0001), texel.a * v_color.a);\n"
    "    } else if (v_textured > 0.5 && v_textured < 1.5) {\n"
    "        target = vec4(v_color.rgb, v_color.a * sample(u_atlas, v_uv).a);\n"
    "    } else {\n"
    "        float outer = roundedBox(v_local, v_half, v_radii);\n"
    "        float alpha = clamp(0.5 - outer, 0.0, 1.0);\n"
    "        if (v_textured > 1.5) {\n"
    "            vec4 texel = sample(u_atlas, v_uv);\n"
    "            target = vec4(texel.rgb * v_color.rgb, texel.a * v_color.a * alpha);\n"
    "        } else {\n"
    "            if (v_border > 0.0) {\n"
    "                vec4 s = v_sides;\n"
    "                vec2 inner_half = max(v_half - vec2(s.x + s.z, s.y + s.w) * 0.5, vec2(0.0));\n"
    "                vec2 inner_centre = vec2(s.x - s.z, s.y - s.w) * 0.5;\n"
    "                vec4 inner_radii = max(v_radii - vec4(max(s.x, s.y), max(s.z, s.y), max(s.z, s.w), max(s.x, s.w)), vec4(0.0));\n"
    "                float inner = roundedBox(v_local - inner_centre, inner_half, inner_radii);\n"
    "                alpha *= clamp(0.5 + inner, 0.0, 1.0);\n"
    "            }\n"
    "            target = vec4(v_color.rgb, v_color.a * alpha);\n"
    "        }\n"
    "    }\n"
    "}\n";

struct fx_ui_rhi {
    fx_rhi_device *device;
    fx_ui_batcher *batcher;
    fx_rhi_texture atlas;
    fx_rhi_sampler sampler;
    fx_rhi_shader shader;
    fx_rhi_pipeline pipeline;
    fx_rhi_buffer quad, instances, frame;
    uint32_t capacity;
};

static void *ui_shader_realloc(void *context, void *memory, size_t old_size, size_t new_size) {
    (void)context, (void)old_size;
    if (new_size == 0) return free(memory), NULL;
    return realloc(memory, new_size);
}

static int ui_compile(fx_ui_rhi *r, char *log, size_t capacity) {
    fx_shader_options options = fx_shader_default_options();
    const fx_shader_allocator memory = { ui_shader_realloc, NULL };
    const fx_shader_module *module = NULL;
    int status = fx_shader_compile(ui_shader, sizeof ui_shader - 1, &options, &memory, &module);
    if (!module) return status == FX_SHADER_OUT_OF_MEMORY ? FX_UI_OUT_OF_MEMORY : FX_UI_SHADER_FAILED;
    if (status != FX_SHADER_OK) {
        if (log && capacity) {
            size_t len = module->log.len < capacity - 1 ? module->log.len : capacity - 1;
            memcpy(log, module->log.ptr, len), log[len] = 0;
        }
        fx_shader_free(module);
        return FX_UI_SHADER_FAILED;
    }
    const fx_shader_output *out = module->outputs;
    fx_rhi_shader_desc desc = {
        .glsl = { out[FX_SHADER_GLSL_330].vertex, out[FX_SHADER_GLSL_330].fragment },
        .glsl_es = { out[FX_SHADER_GLSL_ES_300].vertex, out[FX_SHADER_GLSL_ES_300].fragment },
        .hlsl = { out[FX_SHADER_HLSL_50].vertex, out[FX_SHADER_HLSL_50].fragment },
        .spirv = { out[FX_SHADER_SPIRV_VULKAN].vertex, out[FX_SHADER_SPIRV_VULKAN].vertex_length, out[FX_SHADER_SPIRV_VULKAN].fragment,
                   out[FX_SHADER_SPIRV_VULKAN].fragment_length },
        .label = "fluxion-ui",
    };
    status = fx_rhi_create_shader(r->device, &desc, &r->shader) ? FX_UI_RHI_FAILED : FX_UI_OK;
    fx_shader_free(module);
    return status;
}

static fx_rhi_result ui_instance_buffer(fx_ui_rhi *r, uint32_t capacity) {
    fx_rhi_buffer_desc desc = { FX_RHI_VERTEX_BUFFER, true, sizeof(fx_ui_instance) * (size_t)capacity, NULL, 0, "fluxion-ui instances" };
    fx_rhi_buffer bigger;
    fx_rhi_result result = fx_rhi_create_buffer(r->device, &desc, &bigger);
    if (result) return result;
    if (r->instances.bits) fx_rhi_destroy_buffer(r->device, r->instances);
    r->instances = bigger, r->capacity = capacity;
    return FX_RHI_OK;
}

FX_UI_API int fx_ui_rhi_create(fx_rhi_device *device, const fx_font *face, fx_rhi_format format, char *log, size_t capacity, fx_ui_rhi **out) {
    *out = NULL;
    fx_ui_rhi *r = calloc(1, sizeof *r);
    if (!r || !(r->batcher = fx_ui_batcher_create(face, 1024))) return free(r), FX_UI_OUT_OF_MEMORY;
    r->device = device;
    int status = ui_compile(r, log, capacity);
    if (status) return fx_ui_rhi_destroy(r), status;
    uint32_t width, height;
    fx_ui_atlas_pixels(fx_ui_batcher_atlas(r->batcher), &width, &height);
    static const float quad[8] = { 0, 0, 1, 0, 0, 1, 1, 1 };
    static const char *const blocks[] = { "Frame" }, *const textures[] = { "u_atlas" };
    static const fx_rhi_vertex_buffer_layout buffers[] = { { sizeof(float) * 2, FX_RHI_PER_VERTEX }, { sizeof(fx_ui_instance), FX_RHI_PER_INSTANCE } };
    static const fx_rhi_vertex_attribute attributes[] = {
        { 0, FX_RHI_FLOAT2, 0, 0 },
        { 1, FX_RHI_FLOAT4, offsetof(fx_ui_instance, rect), 1 },
        { 2, FX_RHI_FLOAT4, offsetof(fx_ui_instance, color), 1 },
        { 3, FX_RHI_FLOAT4, offsetof(fx_ui_instance, radii), 1 },
        { 4, FX_RHI_FLOAT4, offsetof(fx_ui_instance, uv), 1 },
        { 5, FX_RHI_FLOAT4, offsetof(fx_ui_instance, border), 1 },
        { 6, FX_RHI_FLOAT4, offsetof(fx_ui_instance, motion), 1 },
        { 7, FX_RHI_FLOAT4, offsetof(fx_ui_instance, fade), 1 },
    };
    fx_rhi_texture_desc atlas = { .width = width, .height = height, .format = FX_RHI_RGBA8_UNORM, .label = "fluxion-ui glyphs" };
    fx_rhi_pipeline_desc pipeline = {
        .shader = r->shader,
        .attributes = attributes,
        .attribute_count = 8,
        .buffers = buffers,
        .buffer_count = 2,
        .topology = FX_RHI_TRIANGLE_STRIP,
        .blend = FX_RHI_BLEND_ALPHA,
        .uniform_blocks = blocks,
        .uniform_block_count = 1,
        .textures = textures,
        .texture_count = 1,
        .color_formats = { format },
        .label = "fluxion-ui",
    };
    fx_rhi_buffer_desc quad_desc = { FX_RHI_VERTEX_BUFFER, false, sizeof quad, quad, sizeof quad, "fluxion-ui quad" };
    fx_rhi_buffer_desc frame_desc = { FX_RHI_UNIFORM_BUFFER, true, sizeof(float) * 4, NULL, 0, "fluxion-ui frame" };
    if (fx_rhi_create_texture(device, &atlas, &r->atlas) || fx_rhi_create_sampler(device, &(fx_rhi_sampler_desc){ 0 }, &r->sampler) ||
        fx_rhi_create_pipeline(device, &pipeline, &r->pipeline) || fx_rhi_create_buffer(device, &quad_desc, &r->quad) ||
        fx_rhi_create_buffer(device, &frame_desc, &r->frame) || ui_instance_buffer(r, 1024))
        return fx_ui_rhi_destroy(r), FX_UI_RHI_FAILED;
    *out = r;
    return FX_UI_OK;
}

FX_UI_API void fx_ui_rhi_destroy(fx_ui_rhi *r) {
    if (!r) return;
    fx_rhi_device *d = r->device;
    if (r->frame.bits) fx_rhi_destroy_buffer(d, r->frame);
    if (r->instances.bits) fx_rhi_destroy_buffer(d, r->instances);
    if (r->quad.bits) fx_rhi_destroy_buffer(d, r->quad);
    if (r->pipeline.bits) fx_rhi_destroy_pipeline(d, r->pipeline);
    if (r->shader.bits) fx_rhi_destroy_shader(d, r->shader);
    if (r->sampler.bits) fx_rhi_destroy_sampler(d, r->sampler);
    if (r->atlas.bits) fx_rhi_destroy_texture(d, r->atlas);
    fx_ui_batcher_destroy(r->batcher);
    free(r);
}

FX_UI_API fx_ui_batcher *fx_ui_rhi_batcher(fx_ui_rhi *r) { return r->batcher; }

FX_UI_API void fx_ui_rhi_set_textures(fx_ui_rhi *r, const fx_rhi_texture *textures, size_t count) {
    _Static_assert(sizeof(fx_rhi_texture) == sizeof(uint64_t), "a texture is its handle's bits");
    fx_ui_batcher_set_textures(r->batcher, (const uint64_t *)textures, count);
}

/* A pass into `target` with everything the batches share bound. */
static void ui_begin_pass(fx_ui_rhi *r, const fx_rhi_color_attachment *target, float width, float height, const fx_ui_color *clear) {
    fx_rhi_device *d = r->device;
    fx_rhi_pass_desc pass = { .color_count = 1, .colors = { *target } };
    pass.colors[0].load = clear ? FX_RHI_LOAD_CLEAR : FX_RHI_LOAD_KEEP;
    if (clear) pass.colors[0].clear_color[0] = clear->r, pass.colors[0].clear_color[1] = clear->g, pass.colors[0].clear_color[2] = clear->b,
               pass.colors[0].clear_color[3] = clear->a;
    fx_rhi_begin(d);
    fx_rhi_cmd_begin_pass(d, &pass);
    fx_rhi_cmd_set_viewport(d, (fx_rhi_viewport){ 0, 0, width, height, 0, 1 });
    fx_rhi_cmd_set_pipeline(d, r->pipeline);
    fx_rhi_cmd_set_vertex_buffer(d, 0, r->quad, 0);
    fx_rhi_cmd_set_uniform_buffer(d, 0, r->frame, 0, sizeof(float) * 4);
    fx_rhi_cmd_set_texture(d, 0, r->atlas, r->sampler);
}

static int ui_end_pass(fx_ui_rhi *r) {
    fx_rhi_cmd_set_scissor(r->device, NULL);
    fx_rhi_cmd_end_pass(r->device);
    return fx_rhi_submit(r->device) ? FX_UI_RHI_FAILED : FX_UI_OK;
}

FX_UI_API int fx_ui_rhi_draw(fx_ui_rhi *r, const fx_rhi_color_attachment *target, float width, float height, const fx_ui_command *commands,
                             size_t count, const fx_ui_color *clear, fx_ui_rhi_custom_fn custom, void *context) {
    fx_rhi_device *d = r->device;
    int status = fx_ui_batcher_build(r->batcher, commands, count, width, height);
    if (status) return status;
    /* Only the rows of the atlas that changed: the Zig renderer sent all four
     * megabytes of it whenever one glyph was added. */
    fx_ui_atlas *atlas = fx_ui_batcher_atlas(r->batcher);
    uint32_t first, end, aw, ah;
    const uint8_t *pixels = fx_ui_atlas_pixels(atlas, &aw, &ah);
    if (fx_ui_atlas_dirty_rows(atlas, &first, &end)) {
        fx_rhi_texture_region rows = { 0, 0, first, 0, aw, end - first, 1 };
        if (fx_rhi_write_texture(d, r->atlas, &rows, pixels + (size_t)first * aw * 4, (size_t)(end - first) * aw * 4, (size_t)aw * 4, 0))
            return FX_UI_RHI_FAILED;
    }
    fx_ui_atlas_mark_clean(atlas);
    size_t instance_count, batch_count;
    const fx_ui_instance *instances = fx_ui_batcher_instances(r->batcher, &instance_count);
    const fx_ui_batch *batches = fx_ui_batcher_batches(r->batcher, &batch_count);
    if (instance_count > r->capacity) {
        uint32_t capacity = r->capacity;
        while (capacity < instance_count) capacity *= 2;
        if (ui_instance_buffer(r, capacity)) return FX_UI_RHI_FAILED;
    }
    const float viewport[4] = { width, height, 0, 0 };
    if ((instance_count && fx_rhi_update_buffer(d, r->instances, 0, instances, instance_count * sizeof *instances)) ||
        fx_rhi_update_buffer(d, r->frame, 0, viewport, sizeof viewport))
        return FX_UI_RHI_FAILED;
    ui_begin_pass(r, target, width, height, clear);
    for (size_t k = 0; k < batch_count; k++) {
        const fx_ui_batch *b = &batches[k];
        if (b->custom != UINT32_MAX) {
            if (!custom) continue;
            if ((status = ui_end_pass(r))) return status;
            if ((status = custom(context, &commands[b->custom], b->has_scissor ? &b->scissor : NULL, target, width, height))) return status;
            ui_begin_pass(r, target, width, height, NULL);
            continue;
        }
        if (b->count == 0) continue;
        fx_rhi_cmd_set_scissor(d, b->has_scissor ? &(fx_rhi_rect){ b->scissor.x, b->scissor.y, b->scissor.width, b->scissor.height } : NULL);
        fx_rhi_cmd_set_texture(d, 0, b->has_texture ? (fx_rhi_texture){ b->texture } : r->atlas, r->sampler);
        fx_rhi_cmd_set_vertex_buffer(d, 1, r->instances, b->first * (uint32_t)sizeof(fx_ui_instance));
        fx_rhi_cmd_draw(d, 4, b->count, 0);
    }
    return ui_end_pass(r);
}
