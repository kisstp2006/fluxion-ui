# Fluxion UI

An immediate-mode UI: a layout engine, a kit of controls drawn from a theme that can change while the program runs,
and two renderers. A C core with a C ABI, a C3 module over it and a thin C# layer for .NET that is fit for NativeAOT.

```c
#include "fluxion_ui_kit.h"

static bool vsync;
static double speed = 2;

fx_ui *ui = fx_ui_create();
fx_ui_set_monospace(ui, 0.5f, 1.25f);          /* or fx_ui_set_measurer with Fluxion Font */

fx_ui_tick(ui, 1.0f / 60);
fx_ui_set_pointer(ui, mouse_x, mouse_y, mouse_down);
fx_ui_begin(ui, FX_UI_SURFACE(1280, 720));
fx_ui_open(ui, &(fx_ui_declaration){ .width = FX_UI_GROW, .height = FX_UI_GROW, .padding = FX_UI_PAD_ALL(24),
                                     .direction = FX_UI_TOP_TO_BOTTOM, .gap = 8 });
if (fx_ui_button(ui, FX_UI_STR("save"), FX_UI_STR("Save"), NULL)) save();
fx_ui_checkbox(ui, FX_UI_STR("vsync"), &vsync, FX_UI_STR("Vertical sync"));
fx_ui_number(ui, FX_UI_STR("speed"), &speed, &(fx_ui_number_options){ .has_range = true, .max = 10 });
fx_ui_close(ui);
const fx_ui_command *commands;
size_t count;
if (fx_ui_end(ui, &commands, &count) == FX_UI_OK) draw(commands, count);
```

```c3
import fluxion::renderercore::ui;

ui::Ui gui = ui::create();
defer gui.destroy();
gui.begin(ui::surface(1280, 720));
gui.open(&&(ui::Declaration){ .width = ui::grow(), .height = ui::grow(), .padding = ui::pad_all(24) });
gui.checkbox("vsync", &vsync, "Vertical sync");
gui.close();
ui::Command[] commands = gui.finish()!!;
```

```csharp
using Fluxion.RendererCore.UI;

using var ui = new Ui();
ui.Begin(Surface.Of(1280, 720));
ui.Open(new Declaration { Width = Sizing.Grow(), Height = Sizing.Grow(), Padding = Padding.All(24) });
ui.Checkbox("vsync"u8, ref vsync, "Vertical sync"u8);
ui.Close();
ReadOnlySpan<Command> commands = ui.End();   // throws UiException with the status if a frame is not whole
```

## What this is

The layout is a port of [Ply](https://github.com/TheRedDeveloper/ply-engine)'s, whose algorithm is in turn
[Clay](https://github.com/nicbarker/clay)'s. Ply is 0BSD, which asks for nothing at all, including attribution - this
credits it because it is worth reading, not because it has to.

A frame comes out as a flat list of commands - rectangles, borders, text, pictures, shadows, scissor pairs - already
ordered back to front. Something else turns those into pixels: `fluxion_ui_draw.h` does it on the CPU, into any
32-bit target, and `fluxion_ui_rhi.h` through [Fluxion RHI](https://github.com/kisstp2006/fluxion-rhi) on the GPU. A
renderer of a program's own reads the same commands, or builds on `fx_ui_batcher`, which the RHI renderer is made of.

It was a Zig library. The C core gives the Zig library's commands to the bit: the tests replay twelve scenes the Zig
library wrote (`Data/UnitTests/UI/zig_trace.bin`, 145 421 words) and fail on a single bit. `Tools/ZigTrace` writes them
again from the last Zig version, through a shim that gives it `fluxion_ui.h`. The pixels and the quads of its renderers
are checked the same way against those it drew last (`raster.bin`, which the test program writes with `--write`), where
the system's Segoe UI is of the same version.

## The layers

| Layer | Where | What it is |
| --- | --- | --- |
| C core | `Code/RendererCore/UI/Implementation/` | One translation unit (`fluxion_ui_unit.c`): layout, text, markup, editing, input, the kit, the theme, the renderers. Builds freestanding for `wasm32` as well. |
| C ABI | `Code/RendererCore/UI/*.h` | `fluxion_ui.h` (the frame), `fluxion_ui_kit.h` (controls and theme), `fluxion_ui_draw.h` (CPU renderer, atlas, batcher), `fluxion_ui_rhi.h` (GPU renderer). `fx_ui_` names, `FX_UI_API` exports. |
| C3 | `Code/RendererCore/UI/C3/fluxion_ui.c3` | `fluxion::renderercore::ui`: the same calls as methods on `Ui`, slices for strings, faults for statuses. |
| C# | `Code/RendererCore/UI/Managed/` | `Fluxion.UI`: blittable structs laid out as the C ones, `LibraryImport` with runtime marshalling off, `ReadOnlySpan<byte>` for strings, `ref` for values a control changes. Trimmable and fit for NativeAOT. |

In C a declaration is a struct whose zero is every default, and the groups that are rarely used - border, shadow,
floating, image, rotation, scale, focus, gradient, scrollbar, callbacks - are pointers that are null when unused.
Options to a control are a pointer too, and null is every default.

## The kit

`fluxion_ui_kit.h` is what a program and an editor are built from, made of the library's own elements:

- **Words and marks**: `note`, `message`, `heading`, `chip`, `badge`, `keys`, `dot`, `progress`, `spinner`, `separator`,
  `callout`, `facts`, `path_text`, `empty_state`, `tooltip`, `indent_guides`, and `ago`/`number_text` to say a time
  and a number.
- **Pressing and choosing**: `button`, `icon_button`, `strip_button`, `link`, `checkbox`, `tick_box`, `radio`,
  `toggle`, `segmented`, `dropdown`, `combo`, `popup`, `context_menu` with `entry` and `submenu`.
- **Values**: `text_field`, `search_field`, `rename_field`, `number` (dragged by its letter, typed into, ranged and
  stepped), `vector`, `slider`, `color_field` with the picker.
- **Holding others**: `dialog`, `card`, `toolbar`, `panel_bar`, `footer`, `tool_strip`, `scroll_area`, `collapsing`,
  `fold_body`, `tab_bar`/`tabs`, `breadcrumbs`, `tree_node`, `table` (sortable columns), `virtual_list` (only the rows
  in view are declared), `splitter`, `property`, `toast`/`toasts`.

### Changing how it looks while it runs

Every control is drawn from the theme in effect, and picks a change up on its next frame:

- a **palette** of named inks (`accent`, `dim_text`, `field_hover` …), four presets, or one derived from a dozen base
  colours with `fx_ui_palette_derive`; sixteen user inks for a program's own; `fx_ui_kit_blend_palette` to move
  between two;
- **metrics** - font size, control and row height, corner radius, spacing - from which every size is worked out;
- a **recipe** for each look (panel, button, tab, popup, card … and up to 96 of a program's own) in each state
  (normal, hover, active, selected, disabled, a drop's target): fill, edge and text as an ink taken some way toward
  another and seen through some alpha, the sides with an edge, corners, elevation and how it moves;
- a **dress hook** called on every declaration a look dresses, to change it further;
- **motion**: colours that glide between states, menus that drop in, dialogs that pop up, folds that open, with a
  pace that slows or stops all of it;
- a theme's **text**, read a line at a time and written back so that it reads back the same:

```text
palette = light
accent = #3273EB
metrics = compact
metrics.font_size = 14
look.button.fill.hover = accent~text:0.12@0.9
look.button.corners = large
```

A line that cannot be read is counted and the first one is said (`line 3: nonsense = 3`); the rest are still taken.

## What was fixed on the way

- The atlas cleared all of its 4 MiB (16 MiB for CJK) when it filled; it clears the rows it used.
- Stale scroll and field entries were dropped 64 a frame; they are dropped as they go stale.
- Finding a floating element's target, the element under the pointer and the focused one were linear searches over
  every element, several times a frame; they are a lookup by id.
- The chain of elements under the pointer scanned every hit on each move; it walks back in paint order and stops
  early.
- The colour picker's `font_size - 1` wrapped round at a size of zero, and clamping the floats' sizes asserted where
  the least was more than the most.
- Markup read underscores, hex and `inf` as numbers; it reads decimal numbers only.

## Speed

Against the last Zig version, on Windows on a Ryzen 7 3750H (Zen+), the same cases from the same seed, each run in
turn with the Zig one, pinned to one core (`zig build bench`). Milliseconds a frame or an operation; the C core
compiled with Zig's clang at `-O3`, Zig at ReleaseFast for the same CPU.

| Case | Zig | C | Zig / C |
| --- | --- | --- | --- |
| 1 000 boxes, a frame | 0.369 | 0.180 | 2.05 |
| 10 000 boxes, a frame | 6.371 | 3.291 | 1.94 |
| 1 000 lines of text, a frame | 0.390 | 0.222 | 1.76 |
| 10 000 lines of text, a frame | 13.355 | 3.247 | 4.11 |
| 10 000 lines of text, one changed | 7.541 | 3.241 | 2.33 |
| 10 000 lines of text, the first frame | 17.775 | 8.506 | 2.09 |
| 10 000 elements, a pointer move | 2.283 | 1.332 | 1.71 |
| 10 000 elements, a frame with the pointer | 428.7 | 213.3 | 2.01 |
| A key typed into a field | 0.777 | 0.445 | 1.75 |
| ASCII into the atlas, 16 px | 0.466 | 0.220 | 2.12 |
| 3 000 CJK glyphs into the atlas, 24 px | 22.647 | 22.050 | 1.03 |

The C# layer calls straight into the core: a frame costs what the C one does, plus a call per declaration.

## Build

```bash
zig build test              # the C tests, the Zig traces replayed to the bit, and the wasm32 build
zig build test-c3 -Dc3c=c3c # the C3 module's tests
zig build test-managed      # the C# layer's tests (.NET 10)
zig build test-aot          # the same, compiled ahead of time (NativeAOT)
zig build test-rhi          # a frame on every GPU backend this machine has, against the CPU renderer
zig build native            # the core as a static and a shared library, with its headers
zig build bench [-- --out ui.json]
```

```bash
cd Tools/ZigTrace && zig build trace -- zig_trace.bin zig_raster.bin   # the Zig library's trace, and its pixels, again
python Tools/Bindings/gen_cs.py Code/RendererCore/UI Code/RendererCore/UI/Managed   # Native.cs and Methods.cs
python Tools/Bindings/gen_c3.py Code/RendererCore/UI > declarations.c3              # the C3 module's declarations
```

On Windows, NativeAOT links with MSVC's linker and finds it through `vswhere`, which has to be on the path
(`C:\Program Files (x86)\Microsoft Visual Studio\Installer`).

| Folder | What is in it |
| --- | --- |
| `Code/RendererCore/UI/` | The headers, the core, the C3 module and the C# layer. |
| `UnitTests/RendererCoreTest/UI/` | The C, C3, C# and RHI tests, and the trace replay. |
| `Tools/Bench/` | The benchmark. |
| `Tools/ZigTrace/` | The scene file over the last Zig version, which wrote `Data/UnitTests/UI/`. |
| `Tools/Bindings/` | The generators of the C# layer's declarations and wrappers and the C3 module's declarations. |
| `Data/UnitTests/UI/` | The Zig library's trace and pixels. |

## Requirements

Zig 0.17 to build; C11 for the core. .NET 10 for the C# layer, c3c 0.8 for the C3 module.

On an x86-64 computer it is built for processors with AVX2 and FMA (x86-64-v3),
whichever computer that is. `-Dcpu=` names another, `-Dcpu=native` its own; with
`-Dtarget=` alone it is the plainest of that kind.

## License

`SPDX-License-Identifier: MIT OR Apache-2.0`

MIT OR Apache-2.0, at your option: [LICENSE-MIT](LICENSE-MIT) and [LICENSE-APACHE](LICENSE-APACHE) - permissive: use it,
change it, ship it, in anything, under whichever of the two suits you.

Every Fluxion library is under the same two. [Ply](https://github.com/TheRedDeveloper/ply-engine), whose layout this
is a port of, is 0BSD and asks for nothing.
