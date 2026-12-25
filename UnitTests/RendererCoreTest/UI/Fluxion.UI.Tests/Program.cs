// SPDX-License-Identifier: MIT OR Apache-2.0
// The C# layer against the core: every struct the size of the C one, a frame
// laid out, controls pressed, dragged and typed into, a theme read back and a
// frame drawn into pixels. Run with `zig build test-managed`.
using Font = Fluxion.RendererCore.Fonts.Font;
using Fluxion.RendererCore.UI;

static unsafe class Program
{
    static int checks;

    static void Check(bool condition, string what)
    {
        checks++;
        if (!condition) throw new Exception("check failed: " + what);
    }

    static bool Laid<T>(int c) where T : unmanaged
    {
        if (sizeof(T) == c) return true;
        Console.WriteLine($"{typeof(T).Name} is {sizeof(T)} bytes, the C one {c}");
        return false;
    }

    static Ui Made()
    {
        var ui = new Ui();
        ui.SetMonospace(0.5f, 1.25f);
        return ui;
    }

    static int Main()
    {
        // The sizes on a 64-bit target, as sizeof gives them in C.
        if (IntPtr.Size == 8)
            Check(Laid<Str>(16) & Laid<Color>(16) & Laid<Box>(16) & Laid<Size>(8) & Laid<Transform>(24)
                  & Laid<Padding>(8) & Laid<Corners>(16) & Laid<Sizing>(24) & Laid<Gradient>(20) & Laid<Border>(28)
                  & Laid<Shadow>(32) & Laid<Scrollbar>(48) & Laid<Clip>(16) & Laid<Anchor>(4) & Laid<Fractions>(16)
                  & Laid<Floating>(56) & Laid<Pointer>(12) & Laid<Event>(20) & Laid<Callback>(16) & Laid<Rotation>(16)
                  & Laid<Scale>(12) & Laid<Ink>(20) & Laid<NineSlice>(24) & Laid<Image>(64) & Laid<Focus>(112)
                  & Laid<Declaration>(376) & Laid<Surface>(20) & Laid<Outline>(20) & Laid<TextStyle>(48) & Laid<Cycle>(16)
                  & Laid<Stop>(20) & Laid<Effect>(252) & Laid<RectangleCommand>(56) & Laid<ShadowCommand>(68)
                  & Laid<BorderCommand>(44) & Laid<TextCommand>(80) & Laid<ImageCommand>(96) & Laid<CustomCommand>(20)
                  & Laid<Command>(144) & Laid<Rich>(32) & Laid<Field>(104) & Laid<Scroll>(28) & Laid<EditAction>(24)
                  & Laid<EditView>(48) & Laid<Spill>(64) & Laid<PickerStyle>(104) & Laid<PickerOptions>(184)
                  & Laid<PickerState>(36) & Laid<Palette>(912) & Laid<Base>(256) & Laid<Metrics>(12) & Laid<Sizes>(56)
                  & Laid<Tone>(12) & Laid<Recipe>(224) & Laid<Dressing>(104) & Laid<Motion>(8) & Laid<ButtonOptions>(56)
                  & Laid<TextFieldOptions>(40) & Laid<NumberOptions>(88) & Laid<SliderOptions>(16) & Laid<ComboOptions>(56)
                  & Laid<PopupOptions>(48) & Laid<EntryOptions>(24) & Laid<DialogOptions>(56) & Laid<ToolbarOptions>(40)
                  & Laid<ScrollAreaOptions>(64) & Laid<TreeOptions>(28) & Laid<Column>(24) & Laid<Sort>(8)
                  & Laid<PixelClip>(16) & Laid<Target>(40) & Laid<Picture>(16) & Laid<AtlasEntry>(40) & Laid<Instance>(112)
                  & Laid<Scissor>(16) & Laid<Batch>(48) & Laid<Moved>(44), "every struct laid out as the C one");
        Layout();
        Controls();
        Theme();
        Drawing();
        DrawsWithAFont();
        DrawsWithManyFonts();
        Check(Batcher.Shader.Contains("attribute vec4 a_fade : 7;"), "the instances' shader shipped with them");
        Console.WriteLine($"Fluxion.UI: {checks} checks passed");
        return 0;
    }

    static void Layout()
    {
        using var ui = Made();
        ui.Begin(Surface.Of(200, 100));
        ui.Open(new Declaration { Id = Str.Of("outer"u8), Width = Sizing.Grow(), Height = Sizing.Grow(), Padding = Padding.All(8),
                                  BackgroundColor = Ui.Hex(0x202020) });
        ui.Text("hello"u8, new TextStyle { FontSize = 16 });
        ui.Text("plain"u8);
        ui.Close();
        ReadOnlySpan<Command> drawn = ui.End();
        Check(drawn.Length == 3, "three commands");
        Check(drawn[0].Kind == CommandKind.Rectangle && drawn[0].Box.Width == 200 && drawn[0].Box.Height == 100, "the background");
        Check(drawn[1].Kind == CommandKind.Text && drawn[1].As.Text.Bytes.SequenceEqual("hello"u8), "the words");
        Check(drawn[1].Box.X == 8 && drawn[1].Box.Width == 40, "where the words are");
        Check(drawn[2].As.Text.FontSize == 16 && drawn[2].As.Text.Color == new Color(1, 1, 1), "a style left out is every default");
        Check(ui.BoxOf("outer"u8, out Box outer) && outer.Width == 200, "a box by its name");
        Check(!ui.BoxOf("nothing"u8, out _), "no box for no name");

        ui.Begin(Surface.Of(200, 100));
        ui.Open(default);
        try
        {
            ui.End();
            Check(false, "an element left open");
        }
        catch (UiException e)
        {
            Check(e.Status == UiStatus.ElementLeftOpen, "an element left open");
        }
    }

    static bool ticked;
    static double amount = 5;
    static uint chosen;
    static readonly Str[] Items = [Str.Of("one"u8), Str.Of("two"u8), Str.Of("three"u8)];

    static void Scene(Ui ui)
    {
        ui.Open(new Declaration { Width = Sizing.Grow(), Height = Sizing.Grow(), Direction = Direction.TopToBottom, Gap = 4 });
        ui.Checkbox("tick"u8, ref ticked, "Tick"u8);
        ui.Number("amount"u8, ref amount);
        ui.Combo("combo"u8, ref chosen, Items);
        ui.Close();
    }

    static void Frame(Ui ui, float x, float y, bool down)
    {
        ui.Tick(1f / 60);
        ui.SetPointer(x, y, down);
        ui.Begin(Surface.Of(800, 600));
        Scene(ui);
        ui.End();
    }

    static void Click(Ui ui, ReadOnlySpan<byte> name)
    {
        Check(ui.BoxOf(name, out Box b), "laid out to be clicked");
        float x = b.X + b.Width / 2, y = b.Y + b.Height / 2;
        Frame(ui, x, y, false);
        Frame(ui, x, y, true);
        Frame(ui, x, y, false);
        Frame(ui, -100, -100, false);
    }

    static void Controls()
    {
        using var ui = Made();
        for (int i = 0; i < 3; i++) Frame(ui, -100, -100, false);
        Click(ui, "tick"u8);
        Check(ticked, "a box ticked");

        Check(ui.BoxOf("amount-grab"u8, out Box grab), "a number's letter");
        float gx = grab.X + grab.Width / 2, gy = grab.Y + grab.Height / 2;
        Frame(ui, gx, gy, false);
        Frame(ui, gx, gy, true);
        Frame(ui, gx + 10, gy, true);
        Frame(ui, gx + 30, gy, true);
        Frame(ui, gx + 30, gy, false);
        Check(amount > 5, "a number dragged up");

        Click(ui, "amount-number"u8);
        Frame(ui, -100, -100, false);
        Check(ui.IsFocused("amount-typing"u8), "a number clicked is typed into");
        ui.TextAction(new EditAction { Kind = EditKind.SelectAll });
        ui.TypeText("42.5"u8);
        ui.TextAction(new EditAction { Kind = EditKind.Submit });
        Frame(ui, -100, -100, false);
        Frame(ui, -100, -100, false);
        Check(amount == 42.5, "a number typed");

        Click(ui, "combo"u8);
        Frame(ui, -100, -100, false);
        Click(ui, "combo-item2"u8);
        Check(chosen == 2, "an item chosen");
    }

    static void Theme()
    {
        using var ui = Made();
        Palette light = Ui.PalettePreset(Palettes.Light);
        ui.SetPalette(light);
        string theme = ui.WriteTheme();
        using var other = Made();
        Check(other.ApplyTheme(theme, out _) == 0, "a theme written reads back");
        Check(other.Ink(Inks.Accent) == light.Ink[Inks.Accent] && other.Palette.Ink[Inks.Window] == light.Ink[Inks.Window], "to the same inks");
        Check(other.ApplyTheme("accent = #FF0000\nnonsense\n", out string problem) == 1 && problem == "line 2: nonsense", "a line it cannot read");
        Check(other.Ink(Inks.Accent) == Ui.Hex(0xFF0000), "the rest taken");
        Check(Ui.InkName(Inks.DimText) == "dim_text" && Ui.InkNamed("dim_text"u8) == Inks.DimText, "inks by name");
        Check(Ui.NumberText(1234.5678) == "1234.568" && Ui.Ago(1000, 1030) == "just now", "numbers and times");
        Check(Ui.HexOf(Ui.Hex(0x3273EB)).Equals("#3273EB", StringComparison.OrdinalIgnoreCase), "a colour in hex");
        other.SetMetrics(Ui.MetricsPreset(MetricsPreset.Roomy));
        Check(other.Sizes.FieldHeight == 28, "sizes from the metrics");
    }

    static void Drawing()
    {
        using var ui = Made();
        ui.Begin(Surface.Of(4, 4));
        ui.Open(default);
        ui.Empty(new Declaration { Width = Sizing.Fixed(2), Height = Sizing.Fixed(2), BackgroundColor = Ui.Hex(0xFF0000) });
        ui.Close();
        ReadOnlySpan<Command> drawn = ui.End();
        using var raster = new Raster(null);
        uint[] pixels = new uint[16];
        fixed (uint* p = pixels)
        {
            Target target = Ui.TargetOf(p, 4, 4);
            Check(raster.Draw(target, drawn, Ui.Hex(0x0000FF)) == 0, "drawn");
        }
        Check(pixels[0] == 0xFFFF0000 && pixels[5] == 0xFFFF0000 && pixels[3] == 0xFF0000FF && pixels[15] == 0xFF0000FF, "into the pixels");
    }

    // Fluxion Font's test font: "A" a square, "B" a triangle, 1000 units an em.
    static readonly byte[] Fixture = Convert.FromHexString("000100000008000000000000636d6170000000000000008c0000002c676c796600000000000000b8000000486865616400000000000001000000003668686561000000000000013800000024686d7478000000000000015c0000000c6b65726e0000000000000168000000186c6f63610000000000000180000000086d61787000000000000001880000000600000001000300010000000c00040020000000040004000100000042ffff00000041ffffffc00001000000000002006400000384038400020006000001000101010101006401900190fe0c000000c8000000000384fc7c006400c80000ff3800ffff0064ffec01f401ae000b00010032ffec20000001000000010000000000005f0f3cf5000003e8000000000000000000000000000000000000ffec03e80384000000080002000000000000000100000320ff38005a03e800000000000000010000000000000000000000000000000301f4000003e800640258003200000001000000140001000100060000000000010002ffba00000000001a00240000500000030000");

    static void DrawsWithAFont()
    {
        using var font = new Font(Fixture);
        using var ui = Made();
        ui.Begin(Surface.Of(32, 32));
        ui.Text("AB"u8, new TextStyle { FontSize = 24, Color = Ui.Hex(0xFFFFFF) });
        ReadOnlySpan<Command> drawn = ui.End();
        using var raster = new Raster(font);
        raster.SetFaces(font, font);
        uint[] pixels = new uint[32 * 32];
        fixed (uint* p = pixels)
            Check(raster.Draw(Ui.TargetOf(p, 32, 32), drawn, Ui.Hex(0x000000)) == 0, "drawn with a face");
        Check(pixels.Any(x => x != 0xFF000000), "the glyphs inked");
    }

    // A letter the text's own font lacks, in the last of as many others as a program for many languages has.
    static void DrawsWithManyFonts()
    {
        string fonts = Environment.GetFolderPath(Environment.SpecialFolder.Fonts), latin = Path.Combine(fonts, "arial.ttf"), symbols = Path.Combine(fonts, "seguisym.ttf");
        if (!File.Exists(latin) || !File.Exists(symbols)) return;
        using var own = new Font(File.ReadAllBytes(latin));
        using var last = new Font(File.ReadAllBytes(symbols));
        using var ui = Made();
        ui.Begin(Surface.Of(32, 32));
        ui.Text("\u2601"u8, new TextStyle { FontSize = 24, Color = Ui.Hex(0xFFFFFF) });
        Command[] drawn = [.. ui.End()];
        uint[] Pixels(int others)
        {
            using var raster = new Raster(own);
            Font[] faces = [.. Enumerable.Repeat(own, others), last];
            raster.SetFaces(faces);
            raster.SetFallbacks([.. Enumerable.Range(1, others).Select(slot => (ushort)slot)]);
            uint[] pixels = new uint[32 * 32];
            fixed (uint* p = pixels)
                Check(raster.Draw(Ui.TargetOf(p, 32, 32), drawn, Ui.Hex(0x000000)) == 0, "drawn with many faces");
            return pixels;
        }
        Check(Pixels(20).SequenceEqual(Pixels(1)), "the last of twenty fonts gives the letter all others lack");
    }
}
