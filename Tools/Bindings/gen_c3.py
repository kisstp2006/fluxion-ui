# SPDX-License-Identifier: MIT OR Apache-2.0
"""The C3 module's constants, types and extern functions, from the C headers, to
standard output: C3/fluxion_ui.c3 holds them finished by hand.

    python Tools/Bindings/gen_c3.py Code/RendererCore/UI > declarations.c3
"""
import re, sys

root = sys.argv[1]
heads = ["fluxion_ui.h", "fluxion_ui_kit.h", "fluxion_ui_draw.h"]
opaque = {"fx_ui": "Ui", "fx_ui_raster": "Raster", "fx_ui_atlas": "Atlas", "fx_ui_batcher": "Batcher", "fx_ui_clocks": "Clocks"}
manual = {"fx_ui_effect", "fx_ui_command"}
skip_types = {"fx_ui_str", "fx_ui_pixel"}
consts = {}


def pascal(c):
    return "".join(p.capitalize() for p in c.removeprefix("fx_ui_").split("_"))


def ctype(t):
    t = t.replace("const ", "").strip()
    stars = t.count("*")
    base = t.replace("*", "").strip()
    m = {"uint32_t": "uint", "uint16_t": "ushort", "uint8_t": "char", "int16_t": "short", "int32_t": "int", "int64_t": "long",
         "uint64_t": "ulong", "size_t": "usz", "int": "CInt", "float": "float", "double": "double", "bool": "bool", "void": "void",
         "char": "char", "fx_ui_str": "String", "fx_math_vec2": "math::Vec2", "fx_font": "font::Font", "fx_ui_pixel": "uint"}
    if base in m:
        b = m[base]
        if base == "fx_font":
            stars -= 1
    elif base in opaque:
        b = opaque[base]
        stars -= 1
    else:
        b = pascal(base)
    return b + "*" * stars


def strip_comments(s):
    return re.sub(r"/\*.*?\*/", "", s, flags=re.S)


out_consts, out_types, out_fns = [], [], []


def value(expr):
    expr = expr.strip().rstrip("u")
    for k, v in sorted(consts.items(), key=lambda kv: -len(kv[0])):
        expr = re.sub(r"\b%s\b" % k, str(v), expr)
    return eval(expr)


def cname(c):
    return c.removeprefix("FX_UI_")


for h in heads:
    text = open(f"{root}/{h}", encoding="utf-8").read()
    body = strip_comments(text)
    out_consts.append(f"// {h}")
    for m in re.finditer(r"#define (FX_UI_[A-Z_]+) (\d+)u?\s*$", body, re.M):
        consts[m.group(1)] = int(m.group(2))
        out_consts.append(f"const {cname(m.group(1))} = {m.group(2)};")
    for m in re.finditer(r"enum\s*\{(.*?)\};", body, re.S):
        n = -1
        items = []
        for item in m.group(1).split(","):
            item = item.strip()
            if not item:
                continue
            if "=" in item:
                k, e = item.split("=", 1)
                k = k.strip()
                n = value(e)
            else:
                k = item
                n += 1
            consts[k] = n
            items.append(f"const {cname(k)} = {n};")
        line = ""
        for i in items:
            if line and len(line) + len(i) > 118:
                out_consts.append(line)
                line = ""
            line = (line + " " + i).strip()
        out_consts.append(line)
    for m in re.finditer(r"typedef struct (fx_ui_\w+) \{(.*?)\} \1;", body, re.S):
        name, fields = m.group(1), m.group(2)
        if name in manual or name in skip_types:
            continue
        lines = []
        for decl in fields.split(";"):
            decl = " ".join(decl.split())
            if not decl:
                continue
            fm = re.match(r"((?:const )?[\w]+(?: ?\*+)?(?:\s*const)?)\s+(.*)", decl)
            t, names = fm.group(1), fm.group(2)
            groups = {}
            for nm in names.split(","):
                nm = nm.strip()
                extra = nm.count("*")
                nm = nm.replace("*", "").strip()
                arr = re.match(r"(\w+)\[(\w+)\]", nm)
                ty = ctype(t + "*" * extra)
                if arr:
                    nm = arr.group(1)
                    size = arr.group(2)
                    ty = f"{ty}[{cname(size) if not size.isdigit() else size}]"
                groups.setdefault(ty, []).append(nm)
            for ty, nms in groups.items():
                lines.append(f"\t{ty} {', '.join(nms)};")
        flat = f"struct {pascal(name)} {{ " + " ".join(l.strip() for l in lines) + " }"
        out_types.append(flat if len(flat) <= 120 else f"struct {pascal(name)}\n{{\n" + "\n".join(lines) + "\n}")
    for m in re.finditer(r"typedef (\w[\w ]*?\**)\s*\(\*(fx_ui_\w+)\)\((.*?)\);", body, re.S):
        params = [p.strip() for p in m.group(3).split(",")]
        ps = []
        for p in params:
            pm = re.match(r"(.*?)(\w+)$", p)
            ps.append(f"{ctype(pm.group(1))} {pm.group(2)}")
        out_types.append(f"alias {pascal(m.group(2)).removesuffix('Fn')}Fn = fn {ctype(m.group(1))}({', '.join(ps)});")
    for m in re.finditer(r"^FX_UI_API\s+(.*?)\b(fx_ui_\w+)\((.*?)\);", body, re.S | re.M):
        ret, fname, params = m.group(1), m.group(2), " ".join(m.group(3).split())
        ps = []
        if params != "void":
            for p in re.split(r",(?![^(]*\))", params):
                p = p.strip()
                pm = re.match(r"(.*?)\(\*(\w+)\)\[(\d+)\]$", p)
                if pm:
                    ps.append((ctype(pm.group(1)) + "*", pm.group(2)))
                    continue
                pm = re.match(r"(.*?)(\w+)\s*(\[\w*\])?$", p)
                ty = ctype(pm.group(1))
                if pm.group(3):
                    ty += "*"
                ps.append((ty, pm.group(2)))
        short = fname.removeprefix("fx_ui_")
        rt = ctype(ret)
        if rt == "char*" and "const char" in ret:
            rt = "ZString"
        first = params.split(",")[0].replace("const ", "").split("*")[0].strip() if ps else ""
        if first in opaque and params.split(",")[0].count("*") == 1:
            owner = opaque[first]
            method = short
            if owner == "Ui":
                method = method.removeprefix("kit_")
            else:
                method = method.removeprefix(first.removeprefix("fx_ui_") + "_")
            rest = ", ".join(f"{t} {n}" for t, n in ps[1:])
            out_fns.append(f"extern fn {rt} {owner}.{method}(self{', ' + rest if rest else ''}) @cname(\"{fname}\");")
        else:
            out_fns.append(f"extern fn {rt} {short}({', '.join(f'{t} {n}' for t, n in ps)}) @cname(\"{fname}\");")

print("\n".join(out_consts))
print()
print("\n\n".join(out_types))
print()
print("\n".join(out_fns))
