/* SPDX-License-Identifier: MIT OR Apache-2.0 */
/* A frame's commands drawn through Fluxion RHI: one pipeline, one shader, one
 * instanced quad per rectangle, border, shadow, glyph and picture, and a draw
 * call per scissor or texture change. Built from fx_ui_batcher, which a
 * renderer of a program's own uses the same way.
 *
 *   fx_ui_rhi *ui_renderer;
 *   fx_ui_rhi_create(device, &face, FX_RHI_RGBA8_UNORM, NULL, 0, &ui_renderer);
 *   fx_rhi_color_attachment target = fx_rhi_color_to_surface(surface);
 *   fx_ui_rhi_draw(ui_renderer, &target, 1280, 720, commands, count, &(fx_ui_color){ 0, 0, 0, 1 }, NULL, NULL);
 *   fx_rhi_present(device, surface);
 */
#ifndef FLUXION_UI_RHI_H
#define FLUXION_UI_RHI_H

#include "fluxion_ui_draw.h"
#include "fluxion_rhi.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct fx_ui_rhi fx_ui_rhi;

/* What a draw says went wrong besides FX_UI_* and Fluxion Font's statuses:
 * the device refused (fx_rhi_device_diagnostics says why), or the shader did
 * not compile (its log is in `log`). */
enum { FX_UI_RHI_FAILED = 101, FX_UI_SHADER_FAILED = 102 };

/* A renderer for targets of `format`. The shader compiler's log, when it
 * fails, goes to `log` (`capacity` bytes, may be null). */
FX_UI_API int fx_ui_rhi_create(fx_rhi_device *device, const fx_font *face, fx_rhi_format format, char *log, size_t capacity, fx_ui_rhi **out);
FX_UI_API void fx_ui_rhi_destroy(fx_ui_rhi *renderer);
/* Its faces, fallbacks, time and atlas. */
FX_UI_API fx_ui_batcher *fx_ui_rhi_batcher(fx_ui_rhi *renderer);
/* What an image command's `texture` number means. Held, not copied. */
FX_UI_API void fx_ui_rhi_set_textures(fx_ui_rhi *renderer, const fx_rhi_texture *textures, size_t count);

/* A custom command, drawn by the program between two of the renderer's
 * passes into the same target (loading what is there), under `scissor` when
 * it is not null. */
typedef int (*fx_ui_rhi_custom_fn)(void *context, const fx_ui_command *command, const fx_ui_scissor *scissor, const fx_rhi_color_attachment *target,
                                   float width, float height);

/* Draw the commands into `target`, `width` by `height` pixels (the size the
 * layout was given), over `clear` or, null, over what is there. Presenting is
 * the caller's. */
FX_UI_API int fx_ui_rhi_draw(fx_ui_rhi *renderer, const fx_rhi_color_attachment *target, float width, float height, const fx_ui_command *commands,
                             size_t count, const fx_ui_color *clear, fx_ui_rhi_custom_fn custom, void *context);

#ifdef __cplusplus
}
#endif

#endif
