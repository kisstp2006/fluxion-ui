// SPDX-License-Identifier: MIT OR Apache-2.0
using System.Numerics;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Text;
using Font = Fluxion.RendererCore.Fonts.Font;

namespace Fluxion.RendererCore.UI;

/// <summary>A run of UTF-8 bytes, as the core takes text: read as given and
/// copied where it is kept, so it need live only through the call.</summary>
[StructLayout(LayoutKind.Sequential)]
public readonly unsafe struct Str(byte* ptr, nuint len)
{
    public readonly byte* Ptr = ptr;
    public readonly nuint Len = len;
    public ReadOnlySpan<byte> Span => new(Ptr, (int)Len);
    public override string ToString() => Len == 0 ? "" : Encoding.UTF8.GetString(Span);

    /// <summary>Bytes that never move, as a u8 literal's: "save"u8.</summary>
    public static Str Of(ReadOnlySpan<byte> fixedBytes) =>
        new((byte*)Unsafe.AsPointer(ref MemoryMarshal.GetReference(fixedBytes)), (nuint)fixedBytes.Length);
}

/// <summary>What fx_ui_end said went wrong first.</summary>
public enum UiStatus { Ok, OutOfMemory, ElementLeftOpen, NothingToClose, TooDeep, RatioOnBothAxes }

public sealed class UiException(int status) : Exception(Ui.StatusName(status))
{
    public UiStatus Status { get; } = (UiStatus)status;
}

// ---- The unions --------------------------------------------------------------

[InlineArray(Limits.MaxStops)]
public struct Stop12 { private Stop first; }

[StructLayout(LayoutKind.Sequential)] public struct WaveEffect { public Cycle Cycle; public float Direction; }
[StructLayout(LayoutKind.Sequential)] public struct JitterEffect { public Vector2 Radius; public float Rotation; }
[StructLayout(LayoutKind.Sequential)] public struct TransformEffect { public Vector2 Translate, Scale; public float Rotate; }
[StructLayout(LayoutKind.Sequential)] public struct GradientEffect { public float Speed; public byte Count; public Stop12 Stops; }
[StructLayout(LayoutKind.Sequential)] public struct RevealEffect { public byte Kind; public bool Out; public float Speed, Trail, Delay; public uint Clock; }

[StructLayout(LayoutKind.Explicit)]
public struct EffectData
{
    [FieldOffset(0)] public WaveEffect Wave;
    [FieldOffset(0)] public Cycle Pulse;
    [FieldOffset(0)] public Cycle Swing;
    [FieldOffset(0)] public JitterEffect Jitter;
    [FieldOffset(0)] public TransformEffect Transform;
    [FieldOffset(0)] public GradientEffect Gradient;
    [FieldOffset(0)] public RevealEffect Reveal;
}

/// <summary>A markup effect, as a text command carries it: As by its Kind.</summary>
[StructLayout(LayoutKind.Sequential)]
public struct Effect { public byte Kind; public EffectData As; }

[StructLayout(LayoutKind.Explicit)]
public struct CommandData
{
    [FieldOffset(0)] public ShadowCommand Shadow;
    [FieldOffset(0)] public RectangleCommand Rectangle;
    [FieldOffset(0)] public BorderCommand Border;
    [FieldOffset(0)] public TextCommand Text;
    [FieldOffset(0)] public ImageCommand Image;
    [FieldOffset(0)] public CustomCommand Custom;
}

/// <summary>One thing to draw, in order: As by its Kind.</summary>
[StructLayout(LayoutKind.Sequential)]
public struct Command
{
    public Box Box;
    public Transform Transform;
    public uint Id;
    public short ZIndex;
    public byte Kind;
    public CommandData As;
}

public unsafe partial struct TextCommand
{
    public readonly ReadOnlySpan<byte> Bytes => new(Text, (int)Len);
}

// ---- What the C header's macros give ----------------------------------------

public partial struct Sizing
{
    public static Sizing Grow(float weight = 0) => new() { Kind = SizingKind.GrowKind, Weight = weight };
    public static Sizing Fixed(float size) => new() { Kind = SizingKind.FixedKind, Min = size, Max = size };
    public static Sizing Percent(float of, float pixels = 0) => new() { Kind = SizingKind.PercentKind, Fraction = of, Extra = pixels };
    public static Sizing Fit(float min = 0, float max = 0) => new() { Kind = SizingKind.Fit, Min = min, Max = max };
    public static Sizing Ratio(float ofOther) => new() { Kind = SizingKind.RatioKind, Fraction = ofOther };
}

public partial struct Padding
{
    public static Padding All(ushort n) => new() { Left = n, Right = n, Top = n, Bottom = n };
    public static Padding Xy(ushort x, ushort y) => new() { Left = x, Right = x, Top = y, Bottom = y };
}

public partial struct Corners
{
    public static Corners All(float r) => new() { TopLeft = r, TopRight = r, BottomRight = r, BottomLeft = r };
}

public partial struct Surface
{
    public static Surface Of(float width, float height, float scale = 1) => new() { Width = width, Height = height, Scale = scale };
}

public partial struct Transform
{
    public static Transform Identity => new() { XAxis = Vector2.UnitX, YAxis = Vector2.UnitY };
}

public partial struct Color : IEquatable<Color>
{
    public Color(float r, float g, float b, float a = 1) => (R, G, B, A) = (r, g, b, a);
    public readonly bool Equals(Color other) => R == other.R && G == other.G && B == other.B && A == other.A;
    public override readonly bool Equals(object? other) => other is Color c && Equals(c);
    public override readonly int GetHashCode() => HashCode.Combine(R, G, B, A);
    public static bool operator ==(Color a, Color b) => a.Equals(b);
    public static bool operator !=(Color a, Color b) => !a.Equals(b);
}

// ---- The interface ----------------------------------------------------------

/// <summary>An immediate-mode interface and its kit: begin, declare, end.
/// Everything is as fluxion_ui.h and fluxion_ui_kit.h say; text is UTF-8
/// ("save"u8), options are structs left at zero for every default.</summary>
public sealed unsafe partial class Ui() : Owned(Native.fx_ui_create())
{
    private protected override void Free(void* handle) => Native.fx_ui_destroy(handle);

    public static string StatusName(int status) => Marshal.PtrToStringUTF8((nint)Native.fx_ui_status_name(status))!;
    public static string InkName(byte ink) => Marshal.PtrToStringUTF8((nint)Native.fx_ui_ink_name(ink))!;

    /// <summary>The frame laid out: its commands, which stay until the next Begin.</summary>
    public ReadOnlySpan<Command> End()
    {
        Command* commands;
        nuint count;
        int status = Native.fx_ui_end(Handle, &commands, &count);
        if (status != 0) throw new UiException(status);
        return new(commands, (int)count);
    }

    /// <summary>The elements under the pointer, outermost first.</summary>
    public ReadOnlySpan<uint> PointerOver()
    {
        nuint count;
        uint* ids = Native.fx_ui_pointer_over(Handle, &count);
        return new(ids, (int)count);
    }

    public ref readonly Palette Palette => ref *Native.fx_ui_kit_palette(Handle);
    public ref readonly Sizes Sizes => ref *Native.fx_ui_kit_sizes(Handle);

    public void SetMeasurer(delegate* unmanaged[Cdecl]<void*, byte*, nuint, TextStyle*, Size> measure,
                            delegate* unmanaged[Cdecl]<void*, TextStyle*, float> lineHeight, void* context = null) =>
        Native.fx_ui_set_measurer(Handle, measure, lineHeight, context);

    /// <summary>A few facts as a table: label and fact, label and fact.</summary>
    public void Facts(ReadOnlySpan<byte> id, ReadOnlySpan<Str> labelsAndFacts, float labelWidth)
    {
        fixed (byte* id_ = id)
        fixed (Str* rows = labelsAndFacts)
            Native.fx_ui_facts(Handle, new Str(id_, (nuint)id.Length), rows, (nuint)labelsAndFacts.Length / 2, labelWidth);
    }

    /// <summary>A theme's text applied over what is in effect: the count of
    /// lines it could not read, and the first of them.</summary>
    public int ApplyTheme(ReadOnlySpan<byte> text, out string problem)
    {
        byte* said = stackalloc byte[256];
        said[0] = 0;
        int bad;
        fixed (byte* text_ = text)
            bad = Native.fx_ui_kit_apply_theme(Handle, new Str(text_, (nuint)text.Length), said, 256);
        problem = Marshal.PtrToStringUTF8((nint)said)!;
        return bad;
    }

    public int ApplyTheme(string text, out string problem) => ApplyTheme(Encoding.UTF8.GetBytes(text), out problem);

    /// <summary>The palette and metrics in effect, as a theme's text.</summary>
    public string WriteTheme()
    {
        nuint len = Native.fx_ui_kit_write_theme(Handle, null, 0);
        byte[] text = new byte[(int)len + 1];
        fixed (byte* p = text) Native.fx_ui_kit_write_theme(Handle, p, (nuint)text.Length);
        return Encoding.UTF8.GetString(text, 0, (int)len);
    }

    public static string HexOf(Color color)
    {
        byte* text = stackalloc byte[10];
        return Encoding.UTF8.GetString(text, (int)Native.fx_ui_hex_of(text, color));
    }

    public static string Ago(long then, long now)
    {
        byte* text = stackalloc byte[32];
        return Encoding.UTF8.GetString(text, (int)Native.fx_ui_ago(text, then, now));
    }

    public static string NumberText(double value, bool whole = false, byte places = 0)
    {
        byte* text = stackalloc byte[48];
        return Encoding.UTF8.GetString(text, (int)Native.fx_ui_number_text(text, value, whole, places));
    }

    public static (float H, float S, float V) ToHsv(Color color)
    {
        float* hsv = stackalloc float[3];
        Native.fx_ui_to_hsv(color, hsv);
        return (hsv[0], hsv[1], hsv[2]);
    }

    /// <summary>A hue and saturation wheel `side` across, RGBA, for a texture.</summary>
    public static byte[] WheelPixels(uint side)
    {
        byte[] pixels = new byte[side * side * 4];
        fixed (byte* p = pixels) Native.fx_ui_wheel_pixels(side, p);
        return pixels;
    }

    /// <summary>Straight RGBA to premultiplied pixels and back.</summary>
    public static void FromRgba(ReadOnlySpan<byte> rgba, Span<uint> pixels)
    {
        if (pixels.Length * 4 > rgba.Length) throw new ArgumentException("four bytes a pixel", nameof(rgba));
        fixed (byte* from = rgba)
        fixed (uint* to = pixels)
            Native.fx_ui_from_rgba(from, (nuint)pixels.Length, to);
    }

    public static void ToRgba(ReadOnlySpan<uint> pixels, Span<byte> rgba)
    {
        if (pixels.Length * 4 > rgba.Length) throw new ArgumentException("four bytes a pixel", nameof(rgba));
        fixed (uint* from = pixels)
        fixed (byte* to = rgba)
            Native.fx_ui_to_rgba(from, (nuint)pixels.Length, to);
    }

    /// <summary>Where to draw: pixels the caller keeps still (pinned, or native)
    /// for as long as the target is used.</summary>
    public static Target TargetOf(uint* pixels, uint width, uint height) => Native.fx_ui_target_of(pixels, width, height);

    /// <summary>A glyph's box (x, y, width, height) turned, sized and moved about its middle.</summary>
    public static Transform GlyphTransform(Vector4 box, in Moved moved)
    {
        fixed (Moved* m = &moved) return Native.fx_ui_glyph_transform((float*)&box, m);
    }
}

/// <summary>A handle on native memory of the core's, freed once.</summary>
public abstract unsafe class Owned : IDisposable
{
    private void* handle;
    private protected Owned(void* handle) => this.handle = handle != null ? handle : throw new OutOfMemoryException();
    internal void* Handle => handle != null ? handle : throw new ObjectDisposedException(GetType().Name);
    private protected abstract void Free(void* handle);

    public void Dispose()
    {
        if (handle != null) Free(handle);
        handle = null;
        Release();
        GC.SuppressFinalize(this);
    }

    ~Owned() => Dispose();
    private protected virtual void Release() { }

    /// <summary>A copy on the native heap that lives as long as its owner.</summary>
    /// <summary>The faces' fx_font pointers, in room when they fit.</summary>
    private protected static ReadOnlySpan<nint> Handles(ReadOnlySpan<Font> faces, Span<nint> room)
    {
        var f = faces.Length <= room.Length ? room[..faces.Length] : new nint[faces.Length];
        for (int i = 0; i < faces.Length; i++) f[i] = faces[i].Handle;
        return f;
    }

    private protected static T* Keep<T>(ref T* kept, ReadOnlySpan<T> items) where T : unmanaged
    {
        NativeMemory.Free(kept);
        kept = (T*)NativeMemory.Alloc((nuint)Math.Max(items.Length, 1), (nuint)sizeof(T));
        items.CopyTo(new Span<T>(kept, items.Length));
        return kept;
    }
}

// ---- Renderers --------------------------------------------------------------

/// <summary>The CPU renderer: commands into premultiplied 0xAARRGGBB pixels.</summary>
public sealed unsafe partial class Raster(Font? face) : Owned(Native.fx_ui_raster_create(face == null ? null : (void*)face.Handle))
{
    private Picture* images;
    private protected override void Free(void* handle) => Native.fx_ui_raster_destroy(handle);
    private protected override void Release() { NativeMemory.Free(images); images = null; }

    /// <summary>The faces a text style's font number picks; the first is the default.</summary>
    public void SetFaces(params ReadOnlySpan<Font> faces)
    {
        var f = Handles(faces, stackalloc nint[8]);
        fixed (nint* p = f)
            if (Native.fx_ui_raster_set_faces(Handle, (void**)p, (nuint)f.Length) != 0) throw new OutOfMemoryException();
    }

    public void SetForeground(uint rgba)
    {
        byte* c = stackalloc byte[4] { (byte)(rgba >> 24), (byte)(rgba >> 16), (byte)(rgba >> 8), (byte)rgba };
        Native.fx_ui_raster_set_foreground(Handle, c);
    }

    /// <summary>The pictures image commands name by their place; their pixels
    /// are the program's and must outlive every draw.</summary>
    public void SetImages(ReadOnlySpan<Picture> pictures) => Native.fx_ui_raster_set_images(Handle, Keep(ref images, pictures), (nuint)pictures.Length);
}

/// <summary>A glyph atlas for a GPU renderer to upload.</summary>
public sealed unsafe partial class Atlas : Owned
{
    private readonly bool owned;
    public Atlas(uint width, uint height) : base(Native.fx_ui_atlas_create(width, height)) => owned = true;
    internal Atlas(void* borrowed) : base(borrowed) { }
    private protected override void Free(void* handle) { if (owned) Native.fx_ui_atlas_destroy(handle); }

    public void SetForeground(uint rgba)
    {
        byte* c = stackalloc byte[4] { (byte)(rgba >> 24), (byte)(rgba >> 16), (byte)(rgba >> 8), (byte)rgba };
        Native.fx_ui_atlas_set_foreground(Handle, c);
    }

    /// <summary>Its premultiplied RGBA bytes, a row of `Width` after another.</summary>
    public ReadOnlySpan<byte> Pixels(out uint width, out uint height)
    {
        uint w, h;
        byte* p = Native.fx_ui_atlas_pixels(Handle, &w, &h);
        (width, height) = (w, h);
        return new(p, (int)(w * h * 4));
    }
}

/// <summary>A frame as instanced quads and batches, for a GPU.</summary>
public sealed unsafe partial class Batcher(Font? face, uint atlasSize = 0) : Owned(Native.fx_ui_batcher_create(face == null ? null : (void*)face.Handle, atlasSize))
{
    private const string ShaderResource = "Fluxion.UI.ui.fxs";
    private static string? shader;
    private ulong* textures;
    private protected override void Free(void* handle) => Native.fx_ui_batcher_destroy(handle);

    /// <summary>The Fluxion Shader source that draws <see cref="Instances"/>, Data/Base/Shaders/UI/ui.fxs: a unit
    /// square for each, which its kind makes a rectangle, a border, a shadow, a glyph, a colour glyph or a picture.
    /// The C core's GPU renderer draws with the same file.</summary>
    public static string Shader => shader ??= ReadShader();

    private static string ReadShader()
    {
        using var stream = typeof(Batcher).Assembly.GetManifestResourceStream(ShaderResource)
            ?? throw new InvalidOperationException($"no {ShaderResource} in the assembly");
        using var reader = new StreamReader(stream);
        return reader.ReadToEnd();
    }
    private protected override void Release() { NativeMemory.Free(textures); textures = null; }

    /// <summary>The faces a text style's font number picks; the first is the default.</summary>
    public void SetFaces(params ReadOnlySpan<Font> faces)
    {
        var f = Handles(faces, stackalloc nint[8]);
        fixed (nint* p = f)
            if (Native.fx_ui_batcher_set_faces(Handle, (void**)p, (nuint)f.Length) != 0) throw new OutOfMemoryException();
    }

    /// <summary>What an image command's texture number means: a handle of the program's.</summary>
    public void SetTextures(ReadOnlySpan<ulong> handles) => Native.fx_ui_batcher_set_textures(Handle, Keep(ref textures, handles), (nuint)handles.Length);

    public ReadOnlySpan<Instance> Instances()
    {
        nuint count;
        Instance* p = Native.fx_ui_batcher_instances(Handle, &count);
        return new(p, (int)count);
    }

    public ReadOnlySpan<Batch> Batches()
    {
        nuint count;
        Batch* p = Native.fx_ui_batcher_batches(Handle, &count);
        return new(p, (int)count);
    }

    /// <summary>Its glyph atlas, which lives as long as it does.</summary>
    public Atlas Atlas => new(Native.fx_ui_batcher_atlas(Handle));
}

/// <summary>The clocks a reveal effect starts, for a renderer of its own.</summary>
public sealed unsafe partial class Clocks() : Owned(Native.fx_ui_clocks_create())
{
    private protected override void Free(void* handle) => Native.fx_ui_clocks_destroy(handle);
}
