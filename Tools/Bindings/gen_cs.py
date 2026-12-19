# SPDX-License-Identifier: MIT OR Apache-2.0
"""The C# layer's Native.cs and Methods.cs, from the C headers; Ui.cs holds what
it leaves to be written by hand.

    python Tools/Bindings/gen_cs.py Code/RendererCore/UI Code/RendererCore/UI/Managed
"""
import re, sys

root, out_dir = sys.argv[1], sys.argv[2]
heads = ["fluxion_ui.h", "fluxion_ui_kit.h", "fluxion_ui_draw.h"]
opaque = {"fx_ui": "Ui", "fx_ui_raster": "Raster", "fx_ui_atlas": "Atlas", "fx_ui_batcher": "Batcher", "fx_ui_clocks": "Clocks"}
manual_structs = {"fx_ui_effect", "fx_ui_command", "fx_ui_str"}
renamed = {"fx_ui_action": "EditAction"}
# Functions written by hand in Ui.cs.
manual_fns = {
    "fx_ui_create", "fx_ui_destroy", "fx_ui_end", "fx_ui_pointer_over", "fx_ui_kit_palette", "fx_ui_kit_sizes",
    "fx_ui_status_name", "fx_ui_ink_name", "fx_ui_facts", "fx_ui_kit_apply_theme", "fx_ui_kit_write_theme",
    "fx_ui_hex_of", "fx_ui_ago", "fx_ui_number_text", "fx_ui_to_hsv", "fx_ui_raster_create", "fx_ui_raster_destroy",
    "fx_ui_atlas_create", "fx_ui_atlas_destroy", "fx_ui_batcher_create", "fx_ui_batcher_destroy", "fx_ui_clocks_create",
    "fx_ui_clocks_destroy", "fx_ui_raster_set_images", "fx_ui_batcher_set_textures", "fx_ui_atlas_pixels",
    "fx_ui_batcher_instances", "fx_ui_batcher_batches", "fx_ui_batcher_atlas", "fx_ui_wheel_pixels", "fx_ui_from_rgba",
    "fx_ui_to_rgba", "fx_ui_glyph_transform", "fx_ui_raster_set_foreground", "fx_ui_atlas_set_foreground",
    "fx_ui_raster_set_faces", "fx_ui_batcher_set_faces", "fx_ui_raster_create", "fx_ui_set_measurer", "fx_ui_target_of",
}
# Pointers where null means something a zeroed value does not.
nullable = {"fx_ui_floating", "fx_ui_color"}
# Constant groups without a common prefix, by their first member; and names a type has already.
group_of_first = {"FX_UI_LEFT": "AlignX", "FX_UI_TOP": "AlignY", "FX_UI_FIT": "SizingKind", "FX_UI_LEFT_TO_RIGHT": "Direction",
                  "FX_UI_IDLE": "PointerState", "FX_UI_NEXT": "Way", "FX_UI_WAVE": "EffectKind"}
group_rename = {"Ink": "Inks", "Palette": "Palettes", "Metrics": "MetricsPreset", "Tone": "Tones", "Corners": "CornerStyle",
                "Motion": "Motions", "Command": "CommandKind", "Instance": "InstanceKind", "Border": "BorderPosition",
                "Atlas": "AtlasStatus", "Keys": "KeysTaken", "Cut": "FloatClip", "To": "MoveTo", "Edit": "EditKind",
                "Pick": "PickMode", "Toward": "Toward", "Drop": "DropHow", "Tab": "TabResult", "Node": "NodeFlags",
                "State": "State", "Wrap": "WrapMode", "Reveal": "RevealKind"}


def pascal(c):
    c = c.removeprefix("fx_ui_")
    return renamed.get("fx_ui_" + c) or "".join(p.capitalize() for p in c.split("_"))


def field_name(n):
    return "".join(p.capitalize() for p in n.split("_"))


def strip_comments(s):
    return re.sub(r"/\*.*?\*/", "", s, flags=re.S)


scalars = {"uint32_t": "uint", "uint16_t": "ushort", "uint8_t": "byte", "int16_t": "short", "int32_t": "int", "int64_t": "long",
           "uint64_t": "ulong", "size_t": "nuint", "int": "int", "float": "float", "double": "double", "bool": "bool",
           "void": "void", "char": "byte", "fx_ui_str": "Str", "fx_math_vec2": "Vector2", "fx_ui_pixel": "uint"}
fnptrs = {}


def cs_type(t):
    """The C type as the native declarations take it."""
    t = " ".join(t.replace("const", " ").split())
    stars = t.count("*")
    base = t.replace("*", "").strip()
    if base in fnptrs:
        return fnptrs[base] + "*" * stars
    if base in scalars:
        b = scalars[base]
    elif base in opaque or base == "fx_font":
        b = "void"
    else:
        b = pascal(base)
    return b + "*" * stars


consts_out, structs_out, arrays, imports, wrappers = [], [], {}, [], {}
consts = {}
struct_names = set()


def value(expr):
    expr = expr.strip().rstrip("u")
    for k, v in sorted(consts.items(), key=lambda kv: -len(kv[0])):
        expr = re.sub(r"\b%s\b" % k, str(v), expr)
    return eval(expr)


texts = [strip_comments(open(f"{root}/{h}", encoding="utf-8").read()) for h in heads]
for body in texts:
    for m in re.finditer(r"typedef struct (fx_ui_\w+) \{", body):
        struct_names.add(pascal(m.group(1)))
struct_names |= {"Effect", "Command", "Str", "Ui", "Raster", "Atlas", "Batcher", "Clocks"}

for body in texts:
    for m in re.finditer(r"typedef (\w[\w ]*?\**)\s*\(\*(fx_ui_\w+)\)\((.*?)\);", body, re.S):
        ps = []
        for p in m.group(3).split(","):
            pm = re.match(r"(.*?)(\w+)$", p.strip())
            ps.append(pm.group(1))
        fnptrs[m.group(2)] = "delegate* unmanaged[Cdecl]<" + ", ".join([cs_type(p) for p in ps] + [cs_type(m.group(1))]) + ">"

for body in texts:
    for m in re.finditer(r"#define (FX_UI_[A-Z_]+) (\d+)u?\s*$", body, re.M):
        consts[m.group(1)] = int(m.group(2))
        consts_out.append(("Limits", [(m.group(1).removeprefix("FX_UI_"), int(m.group(2)))]))
    for m in re.finditer(r"enum\s*\{(.*?)\};", body, re.S):
        n, items = -1, []
        for item in m.group(1).split(","):
            item = item.strip()
            if not item:
                continue
            if "=" in item:
                k, e = item.split("=", 1)
                k = k.strip()
                n = value(e)
            else:
                k, n = item, n + 1
            consts[k] = n
            items.append((k, n))
        names = [k.removeprefix("FX_UI_") for k, _ in items]
        if items[0][0] in group_of_first:
            group, cut = group_of_first[items[0][0]], 0
        else:
            first = names[0].split("_")[0]
            group = first.capitalize()
            cut = len(first) + 1
        group = group_rename.get(group, group)
        consts_out.append((group, [((nm[cut:] if nm[cut - 1:cut] == "_" else "COUNT") if cut else nm, v) for nm, (_, v) in zip(names, items)]))

    for m in re.finditer(r"typedef struct (fx_ui_\w+) \{(.*?)\} \1;", body, re.S):
        name, fields = m.group(1), m.group(2)
        if name in manual_structs:
            continue
        lines = []
        for decl in fields.split(";"):
            decl = " ".join(decl.split())
            if not decl:
                continue
            fm = re.match(r"((?:const )?[\w]+(?: ?\*+)?(?:\s*const)?)\s+(.*)", decl)
            t, names = fm.group(1), fm.group(2)
            for nm in names.split(","):
                nm = nm.strip()
                extra = nm.count("*")
                nm = nm.replace("*", "").strip()
                ty = cs_type(t + "*" * extra)
                arr = re.match(r"(\w+)\[(\w+)\]", nm)
                if arr:
                    nm, size = arr.group(1), arr.group(2)
                    count = int(size) if size.isdigit() else consts[size]
                    ty = arrays.setdefault((ty, count), f"{ty[0].upper() + ty[1:]}{count}")
                fname = field_name(nm)
                if fname == pascal(name):
                    fname += "Value"
                lines.append(f"    public {ty} {fname};")
        structs_out.append(f"[StructLayout(LayoutKind.Sequential)]\npublic unsafe partial struct {pascal(name)}\n{{\n" + "\n".join(lines) + "\n}")

    for m in re.finditer(r"^FX_UI_API\s+(.*?)\b(fx_ui_\w+)\((.*?)\);", body, re.S | re.M):
        ret, fname, params = m.group(1), m.group(2), " ".join(m.group(3).split())
        ps = []
        if params != "void":
            for p in re.split(r",(?![^(]*\))", params):
                p = p.strip()
                pm = re.match(r"(.*?)\(\*(\w+)\)\[(\d+)\]$", p)
                if pm:
                    ps.append((pm.group(1) + "*", pm.group(2), False))
                    continue
                pm = re.match(r"(.*?)(\w+)\s*(\[\w*\])?$", p)
                ps.append((pm.group(1).strip() + ("*" if pm.group(3) else ""), pm.group(2), bool(pm.group(3))))
        rt = cs_type(ret)
        u1 = lambda ty: "[MarshalAs(UnmanagedType.U1)] " if ty == "bool" else ""
        native_ps = ", ".join(f"{u1(cs_type(t))}{cs_type(t)} {n if n not in ('out', 'in', 'ref', 'string', 'base', 'checked', 'fixed') else '@' + n}" for t, n, _ in ps)
        ret_u1 = "[return: MarshalAs(UnmanagedType.U1)] " if rt == "bool" else ""
        imports.append(f"    [LibraryImport(Lib)][UnmanagedCallConv(CallConvs = [typeof(CallConvCdecl)])] {ret_u1}internal static partial {rt} {fname}({native_ps});")
        if fname in manual_fns:
            continue

        # The wrapper.
        short = fname.removeprefix("fx_ui_")
        owner, args, sig, pre, post_fixed, locals_ = None, [], [], [], [], []
        rest = ps
        if ps:
            first = ps[0][0].replace("const", "").replace("*", "").strip()
            if first in opaque and ps[0][0].count("*") == 1:
                owner = opaque[first]
                if owner == "Ui":
                    short = short.removeprefix("kit_")
                else:
                    short = short.removeprefix(first.removeprefix("fx_ui_") + "_")
                args.append("Handle")
                rest = ps[1:]
        method = field_name(short)
        i = 0
        n_rest = len(rest)
        while i < n_rest:
            t, n, isarr = rest[i]
            cn = n if n not in ("out", "in", "ref", "string", "base", "checked", "fixed", "object", "params") else "@" + n
            raw = cs_type(t)
            base = t.replace("const", "").replace("*", "").strip()
            stars = t.count("*")
            is_const = "const" in t
            nxt = rest[i + 1] if i + 1 < n_rest else None
            if base == "fx_ui_str" and stars == 0:
                sig.append(f"ReadOnlySpan<byte> {cn}")
                post_fixed.append(f"fixed (byte* {n}_ = {cn})")
                args.append(f"new Str({n}_, (nuint){cn}.Length)")
            elif stars == 1 and nxt and nxt[1] in ("count", "capacity") and base not in ("char",):
                elem = cs_type(base)
                span = "ReadOnlySpan" if is_const else "Span"
                sig.append(f"{span}<{elem}> {cn}")
                post_fixed.append(f"fixed ({elem}* {n}_ = {cn})")
                args.append(f"{n}_")
                args.append(f"({cs_type(nxt[0])}){cn}.Length")
                i += 2
                continue
            elif stars == 1 and base in nullable and is_const:
                ty = pascal(base)
                sig.append(f"{ty}? {cn}")
                locals_.append(f"{ty} {n}_ = {cn}.GetValueOrDefault();")
                args.append(f"{cn}.HasValue ? &{n}_ : null")
            elif stars == 1 and is_const and base.startswith("fx_ui_") and base not in opaque and base != "fx_ui_str":
                ty = pascal(base)
                sig.append(f"in {ty} {cn}")
                post_fixed.append(f"fixed ({ty}* {n}_ = &{cn})")
                args.append(f"{n}_")
            elif stars == 1 and not is_const and base not in opaque and base not in fnptrs and base != "void":
                ty = cs_type(base)
                mode = "out" if n in ("out", "typed", "submitted", "end") or (n == "first" and fname != "fx_ui_rename_field") else "ref"
                sig.append(f"{mode} {ty} {cn}")
                if mode == "out":
                    pre.append(f"{cn} = default;")
                post_fixed.append(f"fixed ({ty}* {n}_ = &{cn})")
                args.append(f"{n}_")
            elif stars == 1 and base in opaque:
                sig.append(f"{opaque[base]} {cn}")
                args.append(f"{cn}.Handle")
            else:
                sig.append(f"{raw} {cn}")
                args.append(cn)
            i += 1
        # Trailing `in` options default to zero: every default.
        for k in range(len(sig) - 1, -1, -1):
            if sig[k].startswith("in ") and ("Options" in sig[k] or "TextStyle" in sig[k]):
                sig[k] += " = default"
            elif re.match(r"\w+\? ", sig[k]) or sig[k].startswith("delegate*") or sig[k].startswith("void* "):
                sig[k] += " = null"
            else:
                break
        call = f"Native.{fname}({', '.join(args)})"
        wrt = rt
        if rt == "void*":
            wrt = "nint"
            call = f"(nint){call}"
        body_lines = pre + locals_
        stmt = ("" if wrt == "void" else "return ") + call + ";"
        static = "" if owner else "static "
        head = f"    public {static}{wrt} {method}({', '.join(sig)})"
        if not body_lines and not post_fixed:
            text = f"{head} => {call};"
        else:
            inner = "        " + "\n        ".join(body_lines + post_fixed) + ("\n            " if post_fixed else "\n        ") + stmt
            text = f"{head}\n    {{\n{inner}\n    }}"
        wrappers.setdefault(owner or "Ui", []).append(text)

with open(f"{out_dir}/Native.cs", "w", encoding="utf-8", newline="\n") as f:
    f.write("""// SPDX-License-Identifier: MIT OR Apache-2.0
// The C API's constants, structs and functions, as fluxion_ui.h,
// fluxion_ui_kit.h and fluxion_ui_draw.h declare them. Every struct is laid
// out as the C one is: pass it, or a pointer to it, as it is.
using System.Numerics;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Runtime.InteropServices.Marshalling;

[assembly: DisableRuntimeMarshalling]

namespace Fluxion.RendererCore.UI;

""")
    merged = {}
    order = []
    for g, items in consts_out:
        if g not in merged:
            merged[g] = []
            order.append(g)
        merged[g] += items
    for g in order:
        items = [f"{field_name(nm.lower())} = {v}" for nm, v in merged[g]]
        lines, line = [], ""
        for it in items:
            if line and len(line) + len(it) > 96:
                lines.append(line + ",")
                line = ""
            line = f"{line}, {it}" if line else it
        lines.append(line + ";")
        f.write(f"public static class {g}\n{{\n    public const int\n" + "\n".join("        " + l for l in lines) + "\n}\n\n")
    for (ty, count), name in arrays.items():
        f.write(f"[InlineArray({count})]\npublic struct {name} {{ private {ty} first; }}\n")
    f.write("\n")
    f.write("\n\n".join(structs_out) + "\n\n")
    f.write("internal static unsafe partial class Native\n{\n    private const string Lib = \"fluxion_ui\";\n\n")
    f.write("\n".join(imports) + "\n}\n")

with open(f"{out_dir}/Methods.cs", "w", encoding="utf-8", newline="\n") as f:
    f.write("""// SPDX-License-Identifier: MIT OR Apache-2.0
// Every function of the C API that needs no more than its arguments turned
// into pointers: a name a span of UTF-8 ("save"u8), options an `in` struct
// left at zero for every default, a value it changes a `ref`.
using System.Numerics;

namespace Fluxion.RendererCore.UI;
""")
    for owner, items in wrappers.items():
        f.write(f"\npublic unsafe partial class {owner}\n{{\n" + "\n".join(items) + "\n}\n")
