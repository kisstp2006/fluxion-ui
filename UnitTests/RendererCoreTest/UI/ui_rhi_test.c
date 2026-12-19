/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* One frame drawn by fluxion_ui_rhi on every GPU backend this machine opens,
 * read back, and held against the same frame from the CPU renderer: the two
 * are different rasterisers, so they are allowed to disagree a little at an
 * edge and not at all about where things are. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fluxion_ui_rhi.h"

enum { W = 320, H = 200 };

static uint8_t *read_file(const char *path, size_t *len) {
    FILE *in = fopen(path, "rb");
    if (!in) return NULL;
    fseek(in, 0, SEEK_END);
    *len = (size_t)ftell(in);
    fseek(in, 0, SEEK_SET);
    uint8_t *bytes = malloc(*len);
    if (fread(bytes, 1, *len, in) != *len) free(bytes), bytes = NULL;
    fclose(in);
    return bytes;
}

#define S(x) FX_UI_STR(x)
#define OPEN(...) fx_ui_open(ui, &(fx_ui_declaration){ __VA_ARGS__ })
#define EMPTY(...) fx_ui_empty(ui, &(fx_ui_declaration){ __VA_ARGS__ })
#define CLOSE() fx_ui_close(ui)
#define TEXT(s, ...) fx_ui_text(ui, S(s), &(fx_ui_text_style){ __VA_ARGS__ })

static void scene(fx_ui *ui) {
    fx_ui_begin(ui, FX_UI_SURFACE(W, H));
    OPEN(.width = FX_UI_GROW, .height = FX_UI_GROW, .wrap = true, .gap = 8, .wrap_gap = 8, .padding = FX_UI_PAD_ALL(8),
         .background_color = fx_ui_hex(0x202428));
    EMPTY(.width = FX_UI_FIXED(60), .height = FX_UI_FIXED(40), .background_color = fx_ui_hex(0x3366AA), .corner_radius = FX_UI_RADIUS(10));
    EMPTY(.width = FX_UI_FIXED(60), .height = FX_UI_FIXED(40), .background_color = fx_ui_hex(0xFFFFFF),
          .gradient = &(fx_ui_gradient){ fx_ui_hex(0x000000), FX_UI_TOWARD_DOWN });
    EMPTY(.width = FX_UI_FIXED(60), .height = FX_UI_FIXED(40), .border = FX_UI_BORDER(fx_ui_hex(0xFF8800), 3), .corner_radius = FX_UI_RADIUS(8));
    EMPTY(.width = FX_UI_FIXED(60), .height = FX_UI_FIXED(40), .background_color = fx_ui_hex(0x555555), .shadow = FX_UI_SHADOW_DEFAULT,
          .corner_radius = FX_UI_RADIUS(6));
    EMPTY(.width = FX_UI_FIXED(40), .height = FX_UI_FIXED(40), .image = &(fx_ui_image){ .texture = 0 });
    OPEN(.width = FX_UI_FIXED(70), .height = FX_UI_FIXED(40), .background_color = fx_ui_hex(0x993333), .rotate = &FX_UI_TURN(0.4f));
    CLOSE();
    OPEN(.width = FX_UI_FIXED(200), .height = FX_UI_FIXED(30), .clip = FX_UI_CLIP_BOTH);
    TEXT("Hello, árvíztűrő GPU", .font_size = 20, .wrap = FX_UI_WRAP_NONE);
    CLOSE();
    CLOSE();
}

int main(void) {
    size_t len;
    uint8_t *bytes = read_file("C:/Windows/Fonts/segoeui.ttf", &len);
    if (!bytes) bytes = read_file("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", &len);
    fx_font face;
    if (!bytes || fx_font_init(&face, bytes, len)) return puts("rhi: skipped, no font"), 0;
    fx_ui *ui = fx_ui_create();
    fx_ui_set_monospace(ui, 0.5f, 1.25f);
    scene(ui);
    const fx_ui_command *commands;
    size_t count;
    if (fx_ui_end(ui, &commands, &count)) return puts("layout failed"), 1;

    /* An opaque checker of a picture: the CPU renderer's premultiplied
     * pixels and the GPU's straight ones are then the same bytes. */
    static uint8_t rgba[8 * 8 * 4];
    static fx_ui_pixel image[8 * 8];
    for (int k = 0; k < 64; k++) rgba[k * 4] = (uint8_t)(k * 4), rgba[k * 4 + 1] = (uint8_t)(255 - k * 4), rgba[k * 4 + 2] = 80, rgba[k * 4 + 3] = 255;
    fx_ui_from_rgba(rgba, 64, image);
    static fx_ui_pixel cpu[W * H];
    fx_ui_raster *raster = fx_ui_raster_create(&face);
    fx_ui_raster_set_images(raster, &(fx_ui_picture){ image, 8, 8 }, 1);
    fx_ui_target t = fx_ui_target_of(cpu, W, H);
    fx_ui_raster_draw(raster, &t, commands, count, &(fx_ui_color){ 0, 0, 0, 1 }, NULL, NULL);
    fx_ui_raster_destroy(raster);

    static const fx_rhi_backend backends[] = { FX_RHI_D3D11, FX_RHI_D3D12, FX_RHI_VULKAN };
    static const char *const names[] = { "Direct3D 11", "Direct3D 12", "Vulkan" };
    int failed = 0, drawn = 0;
    for (int b = 0; b < 3; b++) {
        fx_rhi_device *device;
        if (fx_rhi_device_open(&(fx_rhi_device_desc){ .backend = backends[b] }, &device)) continue;
        fx_rhi_texture target, picture;
        char log[2048] = "";
        fx_ui_rhi *renderer = NULL;
        int status = fx_rhi_create_texture(device,
                                           &(fx_rhi_texture_desc){ .width = W, .height = H, .format = FX_RHI_RGBA8_UNORM,
                                                                   .usage = FX_RHI_USAGE_RENDER_TARGET | FX_RHI_USAGE_SAMPLED },
                                           &target) ||
                     fx_rhi_create_texture(device,
                                           &(fx_rhi_texture_desc){ .width = 8, .height = 8, .format = FX_RHI_RGBA8_UNORM, .data = rgba,
                                                                   .data_size = sizeof rgba },
                                           &picture);
        if (!status) status = fx_ui_rhi_create(device, &face, FX_RHI_RGBA8_UNORM, log, sizeof log, &renderer);
        static uint8_t gpu[W * H * 4];
        if (!status) {
            fx_ui_rhi_set_textures(renderer, &picture, 1);
            fx_rhi_color_attachment into = fx_rhi_color_to_texture(target);
            /* Twice: the second frame finds its glyphs in the atlas. */
            status = fx_ui_rhi_draw(renderer, &into, W, H, commands, count, &(fx_ui_color){ 0, 0, 0, 1 }, NULL, NULL);
            if (!status) status = fx_ui_rhi_draw(renderer, &into, W, H, commands, count, &(fx_ui_color){ 0, 0, 0, 1 }, NULL, NULL);
            if (!status) status = fx_rhi_read_texture(device, target, NULL, gpu, sizeof gpu) ? FX_UI_RHI_FAILED : 0;
        }
        if (status) {
            printf("%s: status %d %s %s\n", names[b], status, log, fx_rhi_device_diagnostics(device));
            failed++;
        } else {
            static uint8_t want[W * H * 4];
            fx_ui_to_rgba(cpu, W * H, want);
            uint64_t total = 0;
            uint32_t far = 0;
            for (size_t i = 0; i < sizeof want; i++) {
                int d = abs((int)gpu[i] - (int)want[i]);
                total += (uint64_t)d;
                far += d > 96;
            }
            double mean = (double)total / sizeof want;
            /* Edges and glyphs filtered a little differently, and nothing in
             * the wrong place: a misplaced box is thousands of far bytes. */
            bool same = mean < 2.0 && far < W * H / 100;
            printf("%s: mean difference %.3f, %u bytes far off: %s\n", names[b], mean, far, same ? "ok" : "DIFFERENT");
            failed += !same;
            drawn++;
            if (getenv("FX_UI_RHI_DUMP")) {
                FILE *out = fopen(getenv("FX_UI_RHI_DUMP"), "wb");
                if (out) fwrite(gpu, 1, sizeof gpu, out), fclose(out);
            }
        }
        fx_ui_rhi_destroy(renderer);
        fx_rhi_destroy_texture(device, picture);
        fx_rhi_destroy_texture(device, target);
        fx_rhi_device_close(device);
    }
    if (!drawn) puts("rhi: no GPU backend opened");
    fx_ui_destroy(ui);
    free(bytes);
    return failed != 0;
}
