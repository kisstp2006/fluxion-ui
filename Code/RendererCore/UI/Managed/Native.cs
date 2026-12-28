// SPDX-License-Identifier: MIT OR Apache-2.0
// The C API's constants, structs and functions, as fluxion_ui.h,
// fluxion_ui_kit.h and fluxion_ui_draw.h declare them. Every struct is laid
// out as the C one is: pass it, or a pointer to it, as it is.
using System.Numerics;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.Marshalling;

[assembly: DisableRuntimeMarshalling]

namespace Fluxion.RendererCore.UI;

public static class Limits
{
    public const int
        AbiVersion = 1, MaxDepth = 256, MaxStops = 12, MaxIcons = 256;
}

public static class AlignX
{
    public const int
        Left = 0, CenterX = 1, Right = 2;
}

public static class AlignY
{
    public const int
        Top = 0, CenterY = 1, Bottom = 2;
}

public static class SizingKind
{
    public const int
        Fit = 0, GrowKind = 1, FixedKind = 2, PercentKind = 3, RatioKind = 4;
}

public static class Direction
{
    public const int
        LeftToRight = 0, TopToBottom = 1;
}

public static class Toward
{
    public const int
        Right = 0, Down = 1;
}

public static class BorderPosition
{
    public const int
        Inside = 0, Middle = 1, Outside = 2;
}

public static class Cursor
{
    public const int
        None = 0, Arrow = 1, Ibeam = 2, Crosshair = 3, PointingHand = 4, ResizeEw = 5, ResizeNs = 6,
        ResizeNwse = 7, ResizeNesw = 8, ResizeAll = 9, NotAllowed = 10;
}

public static class Attach
{
    public const int
        Parent = 0, Root = 1, Id = 2;
}

public static class FloatClip
{
    public const int
        None = 0, Target = 1, LikeChildren = 2;
}

public static class PointerState
{
    public const int
        Idle = 0, PressedThisFrame = 1, Pressed = 2, ReleasedThisFrame = 3;
}

public static class KeysTaken
{
    public const int
        Navigation = 0, All = 1;
}

public static class WrapMode
{
    public const int
        Words = 0, Newline = 1, None = 2;
}

public static class EffectKind
{
    public const int
        Wave = 0, Pulse = 1, Swing = 2, Jitter = 3, Transform = 4, Gradient = 5, Reveal = 6;
}

public static class RevealKind
{
    public const int
        Type = 0, Fade = 1, Scale = 2;
}

public static class CommandKind
{
    public const int
        None = 0, Shadow = 1, Rectangle = 2, Border = 3, Text = 4, Image = 5, Custom = 6, ScissorStart = 7,
        ScissorEnd = 8;
}

public static class Way
{
    public const int
        Next = 0, Previous = 1, Up = 2, Down = 3, LeftWay = 4, RightWay = 5, NoWay = 255;
}

public static class EditKind
{
    public const int
        Move = 0, Backspace = 1, Delete = 2, BackspaceWord = 3, DeleteWord = 4, SelectAll = 5, Copy = 6,
        Cut = 7, Paste = 8, Submit = 9, Undo = 10, Redo = 11;
}

public static class MoveTo
{
    public const int
        Left = 0, Right = 1, WordLeft = 2, WordRight = 3, Start = 4, End = 5, TextStart = 6, TextEnd = 7,
        Up = 8, Down = 9;
}

public static class PickMode
{
    public const int
        Square = 0, Wheel = 1;
}

public static class Inks
{
    public const int
        None = 0, Window = 1, Bar = 2, Panel = 3, Header = 4, Tab = 5, Scene = 6, Menu = 7, Hover = 8,
        RowHover = 9, Border = 10, Accent = 11, Selected = 12, List = 13, ListAlt = 14, Chip = 15,
        Status = 16, Text = 17, DimText = 18, DisabledText = 19, Good = 20, Warning = 21, Bad = 22,
        Field = 23, FieldHover = 24, FieldActive = 25, Button = 26, ButtonHover = 27, ButtonPressed = 28,
        ButtonEdge = 29, HandleHover = 30, Scrollbar = 31, ComponentBar = 32, ComponentBarHover = 33,
        XAxis = 34, YAxis = 35, ZAxis = 36, WAxis = 37, Guide = 38, Backdrop = 39, Drop = 40, User0 = 41,
        Count = 57;
}

public static class Palettes
{
    public const int
        Dark = 0, Grey = 1, Classic = 2, Light = 3, Presets = 4;
}

public static class MetricsPreset
{
    public const int
        Standard = 0, Compact = 1, Roomy = 2, Classic = 3, Presets = 4;
}

public static class Look
{
    public const int
        Default = 0, Panel = 1, Bar = 2, Header = 3, Scene = 4, Well = 5, Button = 6, Primary = 7,
        Ghost = 8, Rail = 9, Row = 10, Item = 11, Tile = 12, Listing = 13, Tab = 14, Chip = 15, Popup = 16,
        Tooltip = 17, Dialog = 18, DialogFoot = 19, Card = 20, Sheet = 21, CardHeader = 22, Segment = 23,
        Toolbar = 24, Rule = 25, IconTile = 26, Plate = 27, Marker = 28, Ground = 29, Inset = 30,
        Sunk = 31, Stripe = 32, Groove = 33, HeadBlock = 34, Danger = 35, Count = 36, Max = 96;
}

public static class State
{
    public const int
        Normal = 0, Hover = 1, Active = 2, Selected = 3, Disabled = 4, Target = 5, Count = 6;
}

public static class Sides
{
    public const int
        All = 0, Foot = 1, Head = 2, Left = 3, Right = 4;
}

public static class CornerStyle
{
    public const int
        Small = 0, Sharp = 1, Normal = 2, Large = 3, Top = 4, Foot = 5, Pill = 6;
}

public static class Elevation
{
    public const int
        Flat = 0, Raised = 1, Floating = 2;
}

public static class Moves
{
    public const int
        Still = 0, Fades = 1, Drops = 2, Pops = 3, Shows = 4, Lands = 5;
}

public static class Layer
{
    public const int
        OverPanel = 5, Menu = 10, Popup = 15, ContextMenu = 16, Dialog = 20, Drop = 25, Dragged = 30,
        InDialog = 40, Toast = 50;
}

public static class Motions
{
    public const int
        Hover = 0, Select = 1, Reveal = 2, Turn = 3, Slide = 4, Fold = 5, HandOver = 6, Count = 7;
}

public static class Curve
{
    public const int
        Linear = 0, EaseOut = 1, EaseInOut = 2, EaseIn = 3, BackOut = 4;
}

public static class Icon
{
    public const int
        None = 0, Check = 1, ChevronDown = 2, ChevronRight = 3, ChevronUp = 4, ChevronLeft = 5, Close = 6,
        Plus = 7, Minus = 8, Search = 9, Info = 10, Warning = 11, Error = 12, Dot = 13, Menu = 14,
        More = 15, Count = 16;
}

public static class Tones
{
    public const int
        Plain = 0, Good = 1, Warning = 2, Bad = 3;
}

public static class DropHow
{
    public const int
        Between = 0, Into = 1;
}

public static class TabResult
{
    public const int
        None = 0, Clicked = 1, Closed = 2;
}

public static class NodeFlags
{
    public const int
        Clicked = 1, Toggled = 2, Double = 4;
}

public static class AtlasStatus
{
    public const int
        Full = 100;
}

public static class InstanceKind
{
    public const int
        Shape = 0, Glyph = 1, Image = 2, ColorGlyph = 3, Shadow = 4;
}

[InlineArray(57)]
public struct Color57 { private Color first; }
[InlineArray(6)]
public struct Tone6 { private Tone first; }
[InlineArray(4)]
public struct Float4 { private float first; }
[InlineArray(2)]
public struct Float2 { private float first; }

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Color
{
    public float R;
    public float G;
    public float B;
    public float A;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Box
{
    public float X;
    public float Y;
    public float Width;
    public float Height;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Size
{
    public float Width;
    public float Height;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Transform
{
    public Vector2 XAxis;
    public Vector2 YAxis;
    public Vector2 Origin;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Padding
{
    public ushort Left;
    public ushort Right;
    public ushort Top;
    public ushort Bottom;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Corners
{
    public float TopLeft;
    public float TopRight;
    public float BottomRight;
    public float BottomLeft;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Sizing
{
    public byte Kind;
    public float Min;
    public float Max;
    public float Fraction;
    public float Extra;
    public float Weight;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Gradient
{
    public Color To;
    public byte Toward;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Border
{
    public Color Color;
    public Padding Width;
    public byte Position;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Shadow
{
    public Color Color;
    public float Blur;
    public Vector2 Offset;
    public float Spread;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Scrollbar
{
    public float Width;
    public float CornerRadius;
    public Color ThumbColor;
    public Color TrackColor;
    public float MinThumbSize;
    public float HideAfterSeconds;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Clip
{
    public bool Horizontal;
    public bool Vertical;
    public bool NoDragScroll;
    public bool ScrollX;
    public bool ScrollY;
    public Scrollbar* Scrollbar;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Anchor
{
    public byte ElementX;
    public byte ElementY;
    public byte ParentX;
    public byte ParentY;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Fractions
{
    public float ElementX;
    public float ElementY;
    public float TargetX;
    public float TargetY;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Floating
{
    public byte Attach;
    public Str To;
    public Anchor Anchor;
    public Fractions* Fractions;
    public Vector2 Offset;
    public short ZIndex;
    public byte Clip;
    public bool KeepOnScreen;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Pointer
{
    public Vector2 Position;
    public byte State;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Event
{
    public uint Id;
    public Pointer Pointer;
    public bool OnTarget;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Callback
{
    public delegate* unmanaged[Cdecl]<void*, Event*, void> Call;
    public void* Context;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Rotation
{
    public float Radians;
    public Vector2 Pivot;
    public bool FlipX;
    public bool FlipY;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Scale
{
    public float Factor;
    public Vector2 Pivot;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Ink
{
    public float Opacity;
    public Color Tint;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct NineSlice
{
    public float SourceLeft;
    public float SourceRight;
    public float SourceTop;
    public float SourceBottom;
    public Padding Border;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Image
{
    public uint Texture;
    public Color BackgroundColor;
    public Box Source;
    public Color Tint;
    public NineSlice* NineSlice;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Focus
{
    public bool Numbered;
    public short TabIndex;
    public Str Up;
    public Str Down;
    public Str Left;
    public Str Right;
    public Str Next;
    public Str Previous;
    public bool NotATabStop;
    public byte Keys;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Declaration
{
    public Str Id;
    public Sizing Width;
    public Sizing Height;
    public Padding Padding;
    public ushort Gap;
    public byte AlignX;
    public byte AlignY;
    public byte Direction;
    public bool Wrap;
    public ushort WrapGap;
    public float Contain;
    public float Cover;
    public Color BackgroundColor;
    public Gradient* Gradient;
    public Corners CornerRadius;
    public Border Border;
    public Shadow Shadow;
    public Clip Clip;
    public byte Cursor;
    public Floating* Floating;
    public Callback OnHover;
    public Callback OnPress;
    public Callback OnRelease;
    public Callback OnFocus;
    public Callback OnUnfocus;
    public Image* Image;
    public uint Custom;
    public Rotation* Rotate;
    public Rotation* RotateShape;
    public Scale* Scale;
    public Ink* Ink;
    public bool Capture;
    public bool Passthrough;
    public bool PreserveFocus;
    public Focus* Focus;
    public short ZIndex;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Surface
{
    public float Width;
    public float Height;
    public float Scale;
    public Padding SafeArea;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Outline
{
    public Color Color;
    public ushort Width;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct TextStyle
{
    public Color Color;
    public Outline Outline;
    public ushort FontSize;
    public ushort LetterSpacing;
    public ushort LineHeight;
    public ushort Font;
    public byte Wrap;
    public byte Alignment;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Cycle
{
    public float Width;
    public float Frequency;
    public float Amplitude;
    public float Phase;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Stop
{
    public float At;
    public Color Color;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct RectangleCommand
{
    public Color Color;
    public bool HasGradient;
    public Gradient Gradient;
    public Corners CornerRadius;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct ShadowCommand
{
    public Color Color;
    public float Blur;
    public Corners CornerRadius;
    public Box Caster;
    public Corners CasterRadius;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct BorderCommand
{
    public Color Color;
    public Padding Width;
    public Corners CornerRadius;
    public byte Position;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct TextCommand
{
    public byte* Text;
    public uint Len;
    public uint First;
    public Color Color;
    public ushort FontSize;
    public ushort LetterSpacing;
    public ushort LineHeight;
    public ushort Font;
    public bool HasOutline;
    public bool Silhouette;
    public Outline Outline;
    public Effect* Effects;
    public uint EffectCount;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct ImageCommand
{
    public Color BackgroundColor;
    public Corners CornerRadius;
    public uint Texture;
    public Box Source;
    public Color Tint;
    public bool HasNineSlice;
    public NineSlice NineSlice;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct CustomCommand
{
    public uint Data;
    public Color Tint;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Rich
{
    public bool HasBoldFont;
    public ushort BoldFont;
    public bool Limited;
    public nuint Visible;
    public delegate* unmanaged[Cdecl]<void*, byte*, nuint, Image*, bool> FindPicture;
    public void* PictureContext;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Field
{
    public Str Placeholder;
    public nuint MaxLength;
    public bool Password;
    public bool Multiline;
    public bool DragSelect;
    public bool Markup;
    public ushort FontSize;
    public ushort LineHeight;
    public Color TextColor;
    public Color PlaceholderColor;
    public Color CursorColor;
    public Color SelectionColor;
    public Scrollbar* Scrollbar;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Scroll
{
    public Vector2 Position;
    public Size Content;
    public Size Viewport;
    public bool ScrollX;
    public bool ScrollY;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct EditAction
{
    public byte Kind;
    public byte To;
    public bool Select;
    public Str Text;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct EditView
{
    public Str Value;
    public Str Shown;
    public nuint Cursor;
    public nuint Anchor;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Spill
{
    public uint Id;
    public Str Text;
    public float OverX;
    public float OverY;
    public Box Box;
    public Box Within;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct PickerStyle
{
    public ushort FontSize;
    public Color Text;
    public Color Dim;
    public Color Field;
    public Color Border;
    public Color Accent;
    public Color Checker;
    public float Radius;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct PickerOptions
{
    public Str Id;
    public float Size;
    public bool Alpha;
    public PickerStyle Style;
    public bool HasWheelImage;
    public uint WheelImage;
    public Color* Swatches;
    public nuint SwatchCount;
    public Str SquareName;
    public Str WheelName;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct PickerState
{
    public float Hue;
    public float Saturation;
    public float Value;
    public float Alpha;
    public byte Mode;
    public byte Held;
    public Color Before;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Palette
{
    public Color57 Ink;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Base
{
    public Color Ground;
    public Color Surface;
    public Color Panel;
    public Color Raised;
    public Color Line;
    public Color Text;
    public Color DimText;
    public Color FaintText;
    public Color Accent;
    public Color Good;
    public Color Warning;
    public Color Bad;
    public Color XAxis;
    public Color YAxis;
    public Color ZAxis;
    public Color WAxis;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Metrics
{
    public ushort FontSize;
    public ushort ControlHeight;
    public ushort RowHeight;
    public ushort CornerRadius;
    public float Spacing;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Sizes
{
    public ushort FontSize;
    public ushort SmallSize;
    public ushort SmallerSize;
    public ushort SmallestSize;
    public ushort NameSize;
    public ushort TitleSize;
    public float FieldHeight;
    public float RowHeight;
    public float HeaderHeight;
    public float MenubarHeight;
    public float TreeRow;
    public float Radius;
    public float RadiusSmall;
    public ushort Hair;
    public ushort Tight;
    public ushort Normal;
    public ushort Loose;
    public ushort Wide;
    public ushort Section;
    public ushort StrongFont;
    public ushort IconFont;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Tone
{
    public byte Ink;
    public byte Toward;
    public float By;
    public float Alpha;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Recipe
{
    public Tone6 Fill;
    public Tone6 Edge;
    public Tone6 Text;
    public byte Sides;
    public byte Corners;
    public byte Elevation;
    public byte Moves;
    public ushort EdgeWidth;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Dressing
{
    public Color Fill;
    public Color Edge;
    public Color Text;
    public Padding EdgeWidth;
    public Corners Corners;
    public Shadow Shadow;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Motion
{
    public float Seconds;
    public byte Curve;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct ButtonOptions
{
    public bool Disabled;
    public bool Primary;
    public bool Danger;
    public ushort Icon;
    public Sizing Width;
    public byte Look;
    public Str Tip;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct TextFieldOptions
{
    public Str Placeholder;
    public bool Multiline;
    public bool Password;
    public bool Roomy;
    public bool KeepsTab;
    public bool Bad;
    public float LeastWidth;
    public nuint MaxLength;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct NumberOptions
{
    public Str Letter;
    public byte Tint;
    public bool Whole;
    public bool Angle;
    public bool HasRange;
    public double Min;
    public double Max;
    public double Step;
    public double Speed;
    public byte Places;
    public Str Unit;
    public bool ReadOnly;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct SliderOptions
{
    public double Step;
    public bool Whole;
    public bool ShowValue;
    public bool Vertical;
    public byte Places;
    public float Length;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct ComboOptions
{
    public bool Search;
    public Str Placeholder;
    public Sizing Width;
    public float MaxHeight;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct PopupOptions
{
    public Sizing Width;
    public float MaxHeight;
    public bool Above;
    public bool FromLeft;
    public short ZIndex;
    public Str To;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct EntryOptions
{
    public Str Keys;
    public bool Disabled;
    public bool Danger;
    public bool Checkable;
    public bool Checked;
    public ushort Icon;
    public bool IconRoom;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct DialogOptions
{
    public float Width;
    public ushort Icon;
    public uint Picture;
    public byte Tone;
    public Str About;
    public Str Badge;
    public uint Depth;
    public bool Closable;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct ToolbarOptions
{
    public Str Id;
    public bool HasPadding;
    public Padding Padding;
    public ushort Gap;
    public byte Background;
    public bool LineAbove;
    public float LeastHeight;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct ScrollAreaOptions
{
    public byte Look;
    public Padding Padding;
    public ushort Gap;
    public bool Drag;
    public bool Across;
    public Sizing Width;
    public Sizing Height;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct TreeOptions
{
    public uint Depth;
    public bool HasChildren;
    public bool Selected;
    public ushort Icon;
    public Color IconColor;
    public bool Guides;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Column
{
    public Str Title;
    public float Width;
    public bool Sortable;
    public bool Grow;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Sort
{
    public uint Column;
    public bool Descending;
    public bool Sorted;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct PixelClip
{
    public int X0;
    public int Y0;
    public int X1;
    public int Y1;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Target
{
    public uint* Pixels;
    public uint Width;
    public uint Height;
    public uint Stride;
    public bool HasRegion;
    public PixelClip Region;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Picture
{
    public uint* Pixels;
    public uint Width;
    public uint Height;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct AtlasEntry
{
    public float U0;
    public float V0;
    public float U1;
    public float V1;
    public uint Width;
    public uint Height;
    public int Left;
    public int Top;
    public float Advance;
    public bool Colored;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Instance
{
    public Float4 Rect;
    public Float4 Color;
    public Float4 Radii;
    public Float4 Uv;
    public Float4 Motion;
    public float Border;
    public float Kind;
    public Float2 Origin;
    public Float4 Fade;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Scissor
{
    public int X;
    public int Y;
    public uint Width;
    public uint Height;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Batch
{
    public uint First;
    public uint Count;
    public bool HasScissor;
    public bool HasTexture;
    public Scissor Scissor;
    public ulong Texture;
    public uint Custom;
}

[StructLayout(LayoutKind.Sequential)]
public unsafe partial struct Moved
{
    public Vector2 Offset;
    public Vector2 Scale;
    public float Rotate;
    public float Opacity;
    public bool HasColor;
    public bool Hidden;
    public Color Color;
}

internal static unsafe partial class Native
{
    private const string Lib = "fluxion_ui";

    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial uint fx_ui_abi_version();
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial byte* fx_ui_status_name(int status);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_hex(uint rgb);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_hexa(uint rgba);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_bytes(byte r, byte g, byte b, byte a);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_oklch(float l, float c, float h_degrees);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_hsv(float h, float s, float v, float a);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_to_hsv(Color color, float* hsv);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_lerp(Color from, Color to, float t);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_measurer(void* ui, delegate* unmanaged[Cdecl]<void*, byte*, nuint, TextStyle*, Size> measure, delegate* unmanaged[Cdecl]<void*, TextStyle*, float> line_height, void* context);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_monospace(void* ui, float advance, float line_spacing);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial float fx_ui_cycle_at(Cycle cycle, double seconds, float index);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_gradient_sample(Effect* gradient, float position);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_command_visible(Command* command);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void* fx_ui_create();
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_destroy(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_begin(void* ui, Surface surface);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_open(void* ui, Declaration* declaration);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_close(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_empty(void* ui, Declaration* declaration);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_text(void* ui, Str text, TextStyle* style);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_markup(void* ui, Str markup, TextStyle* style);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_rich_text(void* ui, Str markup, TextStyle* style, Rich* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_text_input(void* ui, Declaration* declaration, Field* field);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial int fx_ui_end(void* ui, Command** commands, nuint* count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial uint fx_ui_identify(Str name);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_tick(void* ui, float dt);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_pointer(void* ui, float x, float y, [MarshalAs(UnmanagedType.U1)] bool down);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Pointer fx_ui_pointer_state(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_touch(void* ui, [MarshalAs(UnmanagedType.U1)] bool touch);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_shift(void* ui, [MarshalAs(UnmanagedType.U1)] bool held);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_scroll_hovered(void* ui, float dx, float dy);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_scroll_by(void* ui, Str name, float dx, float dy);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_scroll_to(void* ui, Str name, float x, float y);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_scroll_of(void* ui, Str name, Scroll* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_dragging_content(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_dragging_scrollbar(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_hovered(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_pressed(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_just_pressed(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_just_released(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_focused(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_is_pointer_over(void* ui, Str name);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_is_pointer_within(void* ui, Str name);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_is_element_pressed(void* ui, Str name);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_is_element_released(void* ui, Str name);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_is_focused(void* ui, Str name);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_box_of(void* ui, Str name, Box* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_wants_pointer(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_wants_keyboard(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_holds_every_key(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial uint* fx_ui_pointer_over(void* ui, nuint* count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial byte fx_ui_cursor(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_cursor(void* ui, byte shape);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_caret(void* ui, Box* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_focus(void* ui, Str name);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_clear_focus(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial uint fx_ui_focus_id(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_navigate(void* ui, byte way);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_navigable(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_hold_navigation(void* ui, byte way);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial byte fx_ui_stepped(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_repeat(void* ui, float delay, float interval);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_activate(void* ui, [MarshalAs(UnmanagedType.U1)] bool down);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Str fx_ui_text_action(void* ui, EditAction action);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_type_text(void* ui, Str text);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_text_value_of(void* ui, Str name, Str* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_text_value(void* ui, Str name, Str value);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_text_changed(void* ui, Str name);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_text_submitted(void* ui, Str name);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_edit_of(void* ui, Str name, EditView* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_focused_edit(void* ui, EditView* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_replace_focused_text(void* ui, Str text, nuint selection_start, nuint selection_end);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_submit_focused(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial nuint fx_ui_spills(void* ui, Spill* into, nuint capacity);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_parse_color(Str text);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial PickerStyle fx_ui_picker_style_default();
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial PickerOptions fx_ui_picker_options_default();
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial PickerState fx_ui_picker_state_of(Color color);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_picker_set(PickerState* state, Color color);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_picker_color(PickerState* state);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_picker(void* ui, PickerState* state, PickerOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_wheel_pixels(uint side, byte* into);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial nuint fx_ui_hex_of(byte* @out, Color color);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_parse_hex(Str text, Color* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Palette fx_ui_palette_derive(Base* @base);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Palette fx_ui_palette_preset(byte which);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial byte fx_ui_ink_named(Str name);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial byte* fx_ui_ink_name(byte ink);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Metrics fx_ui_metrics_preset(byte which);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial byte fx_ui_state_of([MarshalAs(UnmanagedType.U1)] bool enabled, [MarshalAs(UnmanagedType.U1)] bool hover, [MarshalAs(UnmanagedType.U1)] bool active, [MarshalAs(UnmanagedType.U1)] bool selected, [MarshalAs(UnmanagedType.U1)] bool target);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_set_palette(void* ui, Palette* palette);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_blend_palette(void* ui, Palette* palette, float seconds);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Palette* fx_ui_kit_palette(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_set_ink(void* ui, byte ink, Color color);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_kit_ink(void* ui, byte ink);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_set_metrics(void* ui, Metrics metrics);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Metrics fx_ui_kit_metrics(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Sizes* fx_ui_kit_sizes(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_set_fonts(void* ui, ushort strong, ushort icons);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_set_recipe(void* ui, byte look, Recipe* recipe);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Recipe fx_ui_kit_recipe(void* ui, byte look);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_reset_recipes(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Dressing fx_ui_kit_surface(void* ui, byte look, byte state);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_set_dress_hook(void* ui, delegate* unmanaged[Cdecl]<void*, byte, byte, Declaration*, void> hook, void* context);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial int fx_ui_kit_apply_theme(void* ui, Str text, byte* problem, nuint capacity);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial nuint fx_ui_kit_write_theme(void* ui, byte* @out, nuint capacity);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Declaration fx_ui_dress(void* ui, Declaration declaration, byte look, byte state);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_look_text(void* ui, byte look, byte state);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_set_motion(void* ui, byte kind, Motion motion);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_set_pace(void* ui, float pace);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial float fx_ui_ease(byte curve, float t);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial float fx_ui_toward(void* ui, Str name, byte kind, float target);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial float fx_ui_reveal(void* ui, Str name, byte kind);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_replay(void* ui, Str name, byte kind, float wait);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Box fx_ui_follow(void* ui, Str name, byte kind, Box target);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_animating(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_set_control(void* ui, [MarshalAs(UnmanagedType.U1)] bool held);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_press_escape(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_escape_pressed(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_kit_set_icon(void* ui, ushort icon, Str glyph);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_icon(void* ui, ushort icon, float size, Color tint);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Color fx_ui_tone_color(void* ui, byte tone);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_note(void* ui, Str words);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_message(void* ui, Str words, byte tone);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_heading(void* ui, Str words);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_chip(void* ui, Str words, Color background, Color color);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_badge(void* ui, Str words, [MarshalAs(UnmanagedType.U1)] bool accent);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_keys(void* ui, Str keys);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_dot(void* ui, float side, Color color, Floating* floating);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_fold(void* ui, Str name, [MarshalAs(UnmanagedType.U1)] bool open, float size, Color tint);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_progress(void* ui, Str id, float fraction);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_spinner(void* ui, float side, Color color);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_separator(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_bar_divider(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_groove(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_callout(void* ui, Str words, byte tone);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_facts(void* ui, Str id, Str* rows, nuint count, float label_width);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_path_text(void* ui, Str path, TextStyle* style);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_empty_state(void* ui, ushort icon, Str title, Str hint);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_tooltip(void* ui, Str words);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_indent_guides(void* ui, uint depth, float from, float step, float line_at);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial nuint fx_ui_ago(byte* @out, long then, long now);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial nuint fx_ui_number_text(byte* @out, double value, [MarshalAs(UnmanagedType.U1)] bool whole, byte places);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_button(void* ui, Str id, Str label, ButtonOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_icon_button(void* ui, Str id, ushort icon, [MarshalAs(UnmanagedType.U1)] bool on, ButtonOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_strip_button(void* ui, Str id, Str label, [MarshalAs(UnmanagedType.U1)] bool on, ushort icon, Str keys);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_link(void* ui, Str id, Str words, Str url);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_checkbox(void* ui, Str id, bool* on, Str word);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_tick_box(void* ui, [MarshalAs(UnmanagedType.U1)] bool on);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_radio(void* ui, Str id, uint* chosen, uint value, Str word, [MarshalAs(UnmanagedType.U1)] bool disabled);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_toggle(void* ui, Str id, bool* on, Str word);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_text_field(void* ui, Str id, TextFieldOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_search_field(void* ui, Str id, Str placeholder, float least_width);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_rename_field(void* ui, Str id, bool* first, Str name, Str* typed, bool* submitted);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_number(void* ui, Str id, double* value, NumberOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_vector(void* ui, Str id, float* values, uint count, NumberOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_slider(void* ui, Str id, double* value, double min, double max, SliderOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_color_field(void* ui, Str id, Color* color, [MarshalAs(UnmanagedType.U1)] bool alpha);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_dropdown(void* ui, Str id, Str shown, [MarshalAs(UnmanagedType.U1)] bool dim, [MarshalAs(UnmanagedType.U1)] bool open, Sizing width);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_combo(void* ui, Str id, uint* chosen, Str* items, uint count, ComboOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_popup(void* ui, Str id, PopupOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_context_menu(void* ui, Str id, float x, float y, float width);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Vector2 fx_ui_menu_place(void* ui, float x, float y, float width, float height);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_entry(void* ui, Str id, Str label, EntryOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_submenu(void* ui, Str id, Str list_id, Str label, short z_index);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_submenu_end(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_dialog(void* ui, Str id, Str title, DialogOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_dialog_foot(void* ui, Str id);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_dialog_end(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_card(void* ui, Str id, Str title);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_card_end(void* ui, Str note);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_section_head(void* ui, Str id, Str words);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_nav_heading(void* ui, Str words);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_list_head(void* ui, Str words, Str count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_nav_row(void* ui, Str id, Str label, ushort icon, [MarshalAs(UnmanagedType.U1)] bool on, Str badge, [MarshalAs(UnmanagedType.U1)] bool accent_badge);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_icon_tile(void* ui, ushort icon, float side, byte tone);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_icon_plate(void* ui, ushort icon, float side, Color tint);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_washed_plate(void* ui, float side, Color tint);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_toolbar(void* ui, ToolbarOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_panel_bar(void* ui, Str id);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_footer(void* ui, Str id);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_segmented(void* ui, Str id);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_tool_strip(void* ui, Str id, float room, Floating* floating);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_tool_column(void* ui, Str id, Floating* floating);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_status_item(void* ui, Str id, Str words, ushort icon, Color* color, Str tip);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_scroll_area(void* ui, Str id, ScrollAreaOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial byte fx_ui_stripe(nuint index);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_fold_body(void* ui, Str id, [MarshalAs(UnmanagedType.U1)] bool open);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_fold_body_end(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_collapsing(void* ui, Str id, Str title, bool* open);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_drop_preview(void* ui, Str id, Box box, byte how);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial nuint fx_ui_breadcrumbs(void* ui, Str prefix, Str path, Str scheme);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_tab_bar(void* ui, Str id);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial byte fx_ui_tab(void* ui, Str id, Str label, [MarshalAs(UnmanagedType.U1)] bool selected, [MarshalAs(UnmanagedType.U1)] bool closable);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_tab_bar_end(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_tabs(void* ui, Str id, uint* selected, Str* labels, uint count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial byte fx_ui_tree_node(void* ui, Str id, Str label, bool* open, TreeOptions* options);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_table(void* ui, Str id, Column* columns, uint count, Sort* sort);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_table_row(void* ui, uint index, [MarshalAs(UnmanagedType.U1)] bool selected);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_table_cell(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_table_cell_end(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_table_row_end(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_table_end(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_table_text(void* ui, Str words);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_virtual_list(void* ui, Str id, uint count, float row_height, uint* first, uint* end);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_virtual_list_end(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_splitter(void* ui, Str id, float* size, float min, float max, [MarshalAs(UnmanagedType.U1)] bool vertical);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_property(void* ui, Str label, [MarshalAs(UnmanagedType.U1)] bool changed, Str tip);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_property_end(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_toast(void* ui, Str words, byte tone, float seconds);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_toasts(void* ui);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Target fx_ui_target_of(uint* pixels, uint width, uint height);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial uint fx_ui_pack(Color color);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial uint fx_ui_premultiply(byte r, byte g, byte b, byte a);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_from_rgba(byte* rgba, nuint count, uint* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_to_rgba(uint* pixels, nuint count, byte* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void* fx_ui_raster_create(void* face);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_raster_destroy(void* raster);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial int fx_ui_raster_set_faces(void* raster, void** faces, nuint count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial int fx_ui_raster_set_fallbacks(void* raster, ushort* slots, nuint count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_raster_set_foreground(void* raster, byte* rgba);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_raster_forget_face(void* raster, ushort slot);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_raster_set_images(void* raster, Picture* images, nuint count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_raster_set_time(void* raster, double seconds);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial int fx_ui_raster_draw(void* raster, Target* target, Command* commands, nuint count, Color* clear, delegate* unmanaged[Cdecl]<void*, Command*, PixelClip, Target*, int> custom, void* context);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void* fx_ui_atlas_create(uint width, uint height);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_atlas_destroy(void* atlas);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial int fx_ui_atlas_glyph(void* atlas, void* face, ushort slot, ushort glyph, ushort size, AtlasEntry* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial int fx_ui_atlas_edge(void* atlas, void* face, ushort slot, ushort glyph, ushort size, ushort width, AtlasEntry* @out);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_atlas_set_foreground(void* atlas, byte* rgba);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_atlas_forget(void* atlas, ushort slot);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_atlas_clear(void* atlas);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial uint fx_ui_atlas_count(void* atlas);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial byte* fx_ui_atlas_pixels(void* atlas, uint* width, uint* height);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_atlas_dirty(void* atlas);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] [return: MarshalAs(UnmanagedType.U1)] internal static partial bool fx_ui_atlas_dirty_rows(void* atlas, uint* first, uint* end);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_atlas_mark_clean(void* atlas);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void* fx_ui_batcher_create(void* face, uint atlas_size);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_batcher_destroy(void* batcher);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial int fx_ui_batcher_set_faces(void* batcher, void** faces, nuint count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial int fx_ui_batcher_set_fallbacks(void* batcher, ushort* slots, nuint count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_batcher_forget_face(void* batcher, ushort slot);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_batcher_set_time(void* batcher, double seconds);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_batcher_set_textures(void* batcher, ulong* textures, nuint count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial int fx_ui_batcher_build(void* batcher, Command* commands, nuint count, float width, float height);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Instance* fx_ui_batcher_instances(void* batcher, nuint* count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Batch* fx_ui_batcher_batches(void* batcher, nuint* count);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void* fx_ui_batcher_atlas(void* batcher);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void* fx_ui_clocks_create();
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial void fx_ui_clocks_destroy(void* clocks);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Moved fx_ui_move(void* clocks, double time, Effect* effects, nuint count, float index, float em);
    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] internal static partial Transform fx_ui_glyph_transform(float* box, Moved* moved);
}
