// SPDX-License-Identifier: MIT OR Apache-2.0
// The C3 module against the core: a frame laid out, a control pressed, a
// theme read back and a frame drawn into pixels. Run with
// `zig build test-c3 -Dc3c=<path to c3c>`.
module fluxion::renderercore::ui::tests;
import fluxion::renderercore::ui, fluxion::renderercore::font;
import std::core::test;

fn ui::Ui made()
{
	ui::Ui gui = ui::create();
	gui.set_monospace(0.5f, 1.25f);
	return gui;
}

fn void lays_out_a_frame() @test
{
	ui::Ui gui = made();
	defer gui.destroy();
	gui.begin(ui::surface(200, 100));
	gui.open(&&(ui::Declaration){ .id = "outer", .width = ui::grow(), .height = ui::grow(), .padding = ui::pad_all(8),
	                              .background_color = ui::hex(0x202020) });
	gui.text("hello", &&(ui::TextStyle){ .font_size = 16 });
	gui.close();
	ui::Command[] drawn = gui.finish()!!;
	assert(drawn.len == 2);
	assert(drawn[0].kind == ui::COMMAND_RECTANGLE && drawn[0].box.width == 200 && drawn[0].box.height == 100);
	assert(drawn[1].kind == ui::COMMAND_TEXT && drawn[1].as.text.string() == "hello");
	assert(drawn[1].box.x == 8 && drawn[1].box.width == 40);
	assert(gui.box("outer")!!.width == 200);
	test::@error(gui.box("nothing"), ui::NOT_FOUND);

	gui.begin(ui::surface(200, 100));
	gui.open(&&(ui::Declaration){});
	test::@error(gui.finish(), ui::ELEMENT_LEFT_OPEN);
}

fn void presses_a_checkbox() @test
{
	ui::Ui gui = made();
	defer gui.destroy();
	bool on;
	float[2] at;
	for (int frame = 0; frame < 6; frame++)
	{
		gui.tick(1.0f / 60);
		gui.set_pointer(at[0], at[1], frame == 3);
		gui.begin(ui::surface(400, 300));
		gui.checkbox("vsync", &on, "Vertical sync");
		gui.finish()!!;
		ui::Box b = gui.box("vsync")!!;
		at = { b.x + b.width / 2, b.y + b.height / 2 };
	}
	assert(on);
}

fn void reads_a_theme_back() @test
{
	ui::Ui gui = made();
	defer gui.destroy();
	ui::Palette light = ui::palette_preset(ui::PALETTE_LIGHT);
	gui.set_palette(&light);
	char[8192] text;
	String theme = gui.theme_text(&text);
	ui::Ui other = made();
	defer other.destroy();
	assert(other.apply_theme_text(theme) == 0);
	assert(other.ink(ui::INK_ACCENT) == light.ink[ui::INK_ACCENT]);
	char[128] problem;
	assert(other.apply_theme_text("accent = #FF0000\nnonsense\n", &problem) == 1);
	assert(other.ink(ui::INK_ACCENT) == ui::hex(0xFF0000));
	assert(((ZString)&problem).str_view() == "line 2: nonsense");
	assert(ui::ink_name(ui::INK_DIM_TEXT).str_view() == "dim_text");
}

fn void draws_into_pixels() @test
{
	ui::Ui gui = made();
	defer gui.destroy();
	gui.begin(ui::surface(4, 4));
	// The outermost element is the surface; the square is in it.
	gui.open(&&(ui::Declaration){});
	gui.empty(&&(ui::Declaration){ .width = ui::fixed(2), .height = ui::fixed(2), .background_color = ui::hex(0xFF0000) });
	gui.close();
	ui::Command[] drawn = gui.finish()!!;
	ui::Raster raster = ui::raster_create((font::Font)null);
	defer raster.destroy();
	uint[16] pixels;
	ui::Target target = ui::target_of(&pixels, 4, 4);
	assert(raster.draw(&target, drawn.ptr, drawn.len, &&ui::hex(0x0000FF), null, null) == 0);
	assert(pixels[0] == 0xFFFF0000 && pixels[5] == 0xFFFF0000 && pixels[3] == 0xFF0000FF && pixels[15] == 0xFF0000FF);
}
