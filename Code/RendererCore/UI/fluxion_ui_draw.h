/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* Drawing a frame's commands: on the CPU into a buffer of pixels, with no GPU
 * and no window (a framebuffer, a shared-memory window, a test); and a glyph
 * atlas for a GPU renderer to upload. Glyphs come from Fluxion Font.
 *
 *   fx_ui_raster *r = fx_ui_raster_create(&face);
 *   fx_ui_target t = fx_ui_target_of(pixels, 640, 480);
 *   fx_ui_raster_draw(r, &t, commands, count, &(fx_ui_color){ 0, 0, 0, 1 }, NULL, NULL);
 */
#ifndef FLUXION_UI_DRAW_H
#define FLUXION_UI_DRAW_H

#include "fluxion_ui.h"
#include "fluxion_font.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Pixels --------------------------------------------------------------- */

/* Premultiplied 0xAARRGGBB. */
typedef uint32_t fx_ui_pixel;

/* A rectangle of whole pixels, the ends excluded. */
typedef struct fx_ui_pixel_clip { int32_t x0, y0, x1, y1; } fx_ui_pixel_clip;

/* Where to draw: `stride` pixels from one row to the next. Drawing stays in
 * `region` when `has_region`, for a frame that redraws only what changed. */
typedef struct fx_ui_target {
    fx_ui_pixel *pixels;
    uint32_t width, height, stride;
    bool has_region;
    fx_ui_pixel_clip region;
} fx_ui_target;
FX_UI_API fx_ui_target fx_ui_target_of(fx_ui_pixel *pixels, uint32_t width, uint32_t height);

/* A picture an image command names by its place in fx_ui_raster_set_images. */
typedef struct fx_ui_picture { const fx_ui_pixel *pixels; uint32_t width, height; } fx_ui_picture;

FX_UI_API fx_ui_pixel fx_ui_pack(fx_ui_color color);
FX_UI_API fx_ui_pixel fx_ui_premultiply(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
/* Straight RGBA to premultiplied pixels and back, `count` of them. */
FX_UI_API void fx_ui_from_rgba(const uint8_t *rgba, size_t count, fx_ui_pixel *out);
FX_UI_API void fx_ui_to_rgba(const fx_ui_pixel *pixels, size_t count, uint8_t *out);

/* ---- The CPU renderer ----------------------------------------------------- */

typedef struct fx_ui_raster fx_ui_raster;

/* A custom command drawn by the program, inside `clip`. */
typedef int (*fx_ui_custom_draw_fn)(void *context, const fx_ui_command *command, fx_ui_pixel_clip clip, const fx_ui_target *target);

/* The fonts are the program's, and outlive the renderer. */
FX_UI_API fx_ui_raster *fx_ui_raster_create(const fx_font *face);
FX_UI_API void fx_ui_raster_destroy(fx_ui_raster *raster);
/* The fonts a text command's `font` picks from; a slot past them is slot 0. */
FX_UI_API int fx_ui_raster_set_faces(fx_ui_raster *raster, const fx_font *const *faces, size_t count);
/* How many slots are tried for a character a text's own font has not; those past them are passed over. */
#define FX_UI_MAX_FALLBACKS 31
/* Slots tried, in order, for a character the text's own font has not. */
FX_UI_API int fx_ui_raster_set_fallbacks(fx_ui_raster *raster, const uint16_t *slots, size_t count);
/* The colour of a colour glyph's foreground layers, straight RGBA. */
FX_UI_API void fx_ui_raster_set_foreground(fx_ui_raster *raster, const uint8_t rgba[4]);
FX_UI_API void fx_ui_raster_forget_face(fx_ui_raster *raster, uint16_t slot);
/* Held, not copied: they outlive every draw. */
FX_UI_API void fx_ui_raster_set_images(fx_ui_raster *raster, const fx_ui_picture *images, size_t count);
/* The clock markup effects move by. */
FX_UI_API void fx_ui_raster_set_time(fx_ui_raster *raster, double seconds);
/* The commands drawn over `clear` (none when null): FX_UI_OK, or a status of
 * Fluxion Font's or the custom drawer's. */
FX_UI_API int fx_ui_raster_draw(fx_ui_raster *raster, const fx_ui_target *target, const fx_ui_command *commands, size_t count,
                                const fx_ui_color *clear, fx_ui_custom_draw_fn custom, void *context);

/* ---- A glyph atlas -------------------------------------------------------- */

/* Where a glyph is in the atlas, in fractions of it; where it sits from the
 * pen; how far the pen moves. A blank glyph (a space) has no size. */
typedef struct fx_ui_atlas_entry {
    float u0, v0, u1, v1;
    uint32_t width, height;
    int32_t left, top;
    float advance;
    bool colored;
} fx_ui_atlas_entry;

typedef struct fx_ui_atlas fx_ui_atlas;
enum { FX_UI_ATLAS_FULL = 100 };

/* `width` by `height` premultiplied RGBA bytes, kept a row of shelves. */
FX_UI_API fx_ui_atlas *fx_ui_atlas_create(uint32_t width, uint32_t height);
FX_UI_API void fx_ui_atlas_destroy(fx_ui_atlas *atlas);
/* A glyph of the font in `slot` at `size`, drawn into the atlas the first
 * time: FX_UI_OK, FX_UI_ATLAS_FULL (clear it and draw the frame again) or a
 * status of Fluxion Font's. */
FX_UI_API int fx_ui_atlas_glyph(fx_ui_atlas *atlas, const fx_font *face, uint16_t slot, uint16_t glyph, uint16_t size, fx_ui_atlas_entry *out);
/* The same glyph's silhouette grown by `width` pixels all round, for an
 * outline behind it: at most FX_UI_MOST_OUTLINE. */
FX_UI_API int fx_ui_atlas_edge(fx_ui_atlas *atlas, const fx_font *face, uint16_t slot, uint16_t glyph, uint16_t size, uint16_t width, fx_ui_atlas_entry *out);
FX_UI_API void fx_ui_atlas_set_foreground(fx_ui_atlas *atlas, const uint8_t rgba[4]);
FX_UI_API void fx_ui_atlas_forget(fx_ui_atlas *atlas, uint16_t slot);
FX_UI_API void fx_ui_atlas_clear(fx_ui_atlas *atlas);
FX_UI_API uint32_t fx_ui_atlas_count(const fx_ui_atlas *atlas);
/* Its pixels, and whether they changed since fx_ui_atlas_mark_clean. */
FX_UI_API const uint8_t *fx_ui_atlas_pixels(const fx_ui_atlas *atlas, uint32_t *width, uint32_t *height);
FX_UI_API bool fx_ui_atlas_dirty(const fx_ui_atlas *atlas);
/* The rows that changed, `first` up to `end`, for an upload of only them:
 * false when none did. */
FX_UI_API bool fx_ui_atlas_dirty_rows(const fx_ui_atlas *atlas, uint32_t *first, uint32_t *end);
FX_UI_API void fx_ui_atlas_mark_clean(fx_ui_atlas *atlas);

/* ---- A frame as instanced quads, for a GPU ------------------------------- */

/* One quad: every rectangle, border, shadow, glyph and picture is the unit
 * square under one of these, and a fragment shader tells them apart by
 * `kind` (see fluxion_ui_rhi.c for the one that draws them). 96 bytes, for a
 * vertex buffer as it is. */
typedef struct fx_ui_instance {
    /* Where, in pixels from the top left. */
    float rect[4];
    float color[4];
    /* Top-left, top-right, bottom-right, bottom-left. */
    float radii[4];
    /* A glyph's or a picture's corners in its texture; a shape's fade, as
     * (1, 0) across or (0, 1) down; a shadow's caster, its middle from the
     * quad's middle and its half size. */
    float uv[4];
    /* The axes the quad is turned by, (x.x, x.y, y.x, y.y). */
    float motion[4];
    /* A border's widest side, a shadow's deviation; zero fills. */
    float border;
    float kind;
    /* Where the origin lands after `motion`. */
    float origin[2];
    /* The colour a shape fades to; a border's widths (left, top, right,
     * bottom); a shadow's caster's corners. */
    float fade[4];
} fx_ui_instance;

enum {
    FX_UI_INSTANCE_SHAPE = 0,
    FX_UI_INSTANCE_GLYPH = 1,
    FX_UI_INSTANCE_IMAGE = 2,
    FX_UI_INSTANCE_COLOR_GLYPH = 3,
    FX_UI_INSTANCE_SHADOW = 4,
};

typedef struct fx_ui_scissor { int32_t x, y; uint32_t width, height; } fx_ui_scissor;

/* A run of instances drawn under one scissor with one texture: the glyph
 * atlas when it has none. One with `custom` set has no instances: the custom
 * command there is the program's to draw. */
typedef struct fx_ui_batch {
    uint32_t first, count;
    bool has_scissor, has_texture;
    fx_ui_scissor scissor;
    uint64_t texture;
    uint32_t custom; /* the command's place in the list, or UINT32_MAX */
} fx_ui_batch;

typedef struct fx_ui_batcher fx_ui_batcher;

/* With a glyph atlas `atlas_size` square (zero is 1024). */
FX_UI_API fx_ui_batcher *fx_ui_batcher_create(const fx_font *face, uint32_t atlas_size);
FX_UI_API void fx_ui_batcher_destroy(fx_ui_batcher *batcher);
FX_UI_API int fx_ui_batcher_set_faces(fx_ui_batcher *batcher, const fx_font *const *faces, size_t count);
FX_UI_API int fx_ui_batcher_set_fallbacks(fx_ui_batcher *batcher, const uint16_t *slots, size_t count);
FX_UI_API void fx_ui_batcher_forget_face(fx_ui_batcher *batcher, uint16_t slot);
FX_UI_API void fx_ui_batcher_set_time(fx_ui_batcher *batcher, double seconds);
/* What an image command's `texture` number means: a handle of the program's
 * (an fx_rhi_texture's bits, say). Held, not copied. A number past them draws
 * the background alone. */
FX_UI_API void fx_ui_batcher_set_textures(fx_ui_batcher *batcher, const uint64_t *textures, size_t count);
/* The frame's instances and batches, for a target `width` by `height`. A
 * frame that does not fit the atlas empties it and is built again; one that
 * does not fit an empty one is FX_UI_ATLAS_FULL. */
FX_UI_API int fx_ui_batcher_build(fx_ui_batcher *batcher, const fx_ui_command *commands, size_t count, float width, float height);
FX_UI_API const fx_ui_instance *fx_ui_batcher_instances(const fx_ui_batcher *batcher, size_t *count);
FX_UI_API const fx_ui_batch *fx_ui_batcher_batches(const fx_ui_batcher *batcher, size_t *count);
FX_UI_API fx_ui_atlas *fx_ui_batcher_atlas(fx_ui_batcher *batcher);

/* ---- Markup effects, for a renderer of its own ---------------------------- */

/* How one character moves under its effects at `time`: the clocks a reveal
 * starts are kept in `clocks`. */
typedef struct fx_ui_moved {
    fx_math_vec2 offset, scale;
    float rotate, opacity;
    bool has_color, hidden;
    fx_ui_color color;
} fx_ui_moved;
typedef struct fx_ui_clocks fx_ui_clocks;
FX_UI_API fx_ui_clocks *fx_ui_clocks_create(void);
FX_UI_API void fx_ui_clocks_destroy(fx_ui_clocks *clocks);
FX_UI_API fx_ui_moved fx_ui_move(fx_ui_clocks *clocks, double time, const fx_ui_effect *effects, size_t count, float index, float em);
/* A glyph's box turned, sized and moved about its middle. */
FX_UI_API fx_ui_transform fx_ui_glyph_transform(const float box[4], const fx_ui_moved *moved);

#ifdef __cplusplus
}
#endif

#endif
