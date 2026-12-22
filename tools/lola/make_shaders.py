#!/usr/bin/env python3
"""Builds src/platform/lola_shaders.c from third_party/lola-retro: the passes
of Lola Retro's lite NES preset as SPIR-V (Vulkan), MSL (Metal) and DXIL
(Direct3D 12) for SDL's GPU API, and the preset's parameters.

Needs glslangValidator, spirv-cross and dxc on PATH (or DXC=path).

RetroArch's slang conventions are rewritten to SDL GPU's: the push
constants become a second uniform block, the uniform blocks move to set 1
(vertex) / 3 (fragment), the textures to set 2 counting from binding 0, and
the vertex shader makes its own full-screen triangle (no vertex buffer).
"""
import os, re, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SRC = os.path.join(ROOT, "third_party", "lola-retro")
OUT = os.path.join(ROOT, "src", "platform", "lola_shaders.c")
HDR = os.path.join(ROOT, "src", "platform", "lola_shaders.h")
DXC = os.environ.get("DXC", "dxc")

PASSES = ["native", "encode", "decode", "glow-h", "glow-v", "beam", "crt-lite",
          "signal-out"]  # the port's own (tools/lola), after decode when there is no CRT


def pass_path(p):
    own = os.path.join(os.path.dirname(os.path.abspath(__file__)), p + ".slang")
    return own if os.path.exists(own) else os.path.join(SRC, "shaders", p + ".slang")


def inline(path, seen=None):
    text = open(path).read()
    out = []
    for line in text.splitlines():
        m = re.match(r'\s*#include\s+"([^"]+)"', line)
        if m:
            out.append(inline(os.path.join(os.path.dirname(path), m.group(1))))
        else:
            out.append(line)
    return "\n".join(out)


def params_of(text):
    names, defaults = [], {}
    for m in re.finditer(r'#pragma parameter (\w+) "[^"]*" ([-0-9.]+)', text):
        names.append(m.group(1))
        defaults[m.group(1)] = float(m.group(2))
    return names, defaults


def stages(text):
    text = re.sub(r"#pragma parameter.*", "", text)
    text = text.replace("#version 450", "")
    head, rest = text.split("#pragma stage vertex", 1)
    vert, frag = rest.split("#pragma stage fragment", 1)
    return head, vert, frag


def fix_common(text, uset):
    text, n1 = re.subn(r"layout\s*\(\s*push_constant\s*\)\s*uniform\s+Push",
                       "layout(std140, set = %d, binding = 1) uniform Push" % uset, text)
    text, n2 = re.subn(r"layout\s*\(\s*std140\s*,\s*set\s*=\s*0\s*,\s*binding\s*=\s*0\s*\)\s*uniform\s+UBO",
                       "layout(std140, set = %d, binding = 0) uniform UBO" % uset, text)
    assert n1 == 1 and n2 == 1, (n1, n2)
    return text


def vertex_src(head, vert):
    vert = re.sub(r"layout\(location = 0\) in vec4 Position;", "vec4 Position;", vert)
    vert = re.sub(r"layout\(location = 1\) in vec2 TexCoord;", "vec2 TexCoord;", vert)
    vert = re.sub(r"\bvoid main\(\)", "void lr_main()", vert)
    vert += """
void main()
{
    vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));
    Position = vec4(p.x * 2.0 - 1.0, 1.0 - p.y * 2.0, 0.0, 1.0); /* SDL GPU: y up, texel row 0 at the top */
    TexCoord = p;
    lr_main();
}
"""
    return "#version 450\n" + fix_common(head, 1) + vert


def preprocess(src, stage):
    with tempfile.NamedTemporaryFile("w", suffix="." + stage, delete=False) as f:
        f.write(src)
    try:
        return run("glslangValidator", "-E", "-S", stage, f.name)
    finally:
        os.unlink(f.name)


def fragment_src(head, frag):
    frag = fix_common(preprocess("#version 450\n" + head + frag, "frag").replace("#version 450", ""), 3)
    pat = r"layout\s*\(\s*set\s*=\s*0\s*,\s*binding\s*=\s*(\d+)\s*\)\s*uniform\s+sampler2D\s+(\w+)\s*;"
    samplers = sorted((int(b), n) for b, n in re.findall(pat, frag))
    order = {n: i for i, (_, n) in enumerate(samplers)}
    frag = re.sub(pat, lambda m: "layout(set = 2, binding = %d) uniform sampler2D %s;" % (
        order[m.group(2)], m.group(2)), frag)
    return "#version 450\n" + frag, [n for _, n in samplers]


def run(*cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode:
        sys.exit("%s\n%s%s" % (" ".join(cmd), r.stdout, r.stderr))
    return r.stdout


def compile_stage(src, stage, tmp, name):
    g = os.path.join(tmp, name + "." + stage)
    spv = g + ".spv"
    open(g, "w").write(src)
    run("glslangValidator", "-V", "--target-env", "vulkan1.0", "-S", stage, "-o", spv, g)
    msl = run("spirv-cross", spv, "--msl", "--msl-version", "20100", "--msl-decoration-binding")
    hlsl = run("spirv-cross", spv, "--hlsl", "--shader-model", "60")
    hp = g + ".hlsl"
    open(hp, "w").write(hlsl)
    dxil = g + ".dxil"
    run(DXC, "-T", ("vs_6_0" if stage == "vert" else "ps_6_0"), "-E", "main", "-Fo", dxil, hp)
    return open(spv, "rb").read(), msl, open(dxil, "rb").read()


def c_bytes(name, data):
    rows = [", ".join("0x%02x" % b for b in data[i:i + 16]) for i in range(0, len(data), 16)]
    return "static const unsigned char %s[%d] = {\n%s\n};\n" % (name, len(data), ",\n".join(rows))


def c_string(name, s):
    data = s.encode() + b"\0"
    return c_bytes(name, data)


def preset(path):
    vals = {}
    for line in open(path):
        m = re.match(r"(LR_\w+) = ([-0-9.]+)", line)
        if m:
            vals[m.group(1)] = float(m.group(2))
    return vals


HEADER = """/* Generated by tools/lola/make_shaders.py. Do not edit. */
#ifndef LOLA_SHADERS_H
#define LOLA_SHADERS_H
#include <stddef.h>

#define LOLA_PASSES %d
#define LOLA_PARAMS %d
#define LOLA_MAX_SAMPLERS 4

typedef struct LolaCode { const void *vert; size_t vert_n; const void *frag; size_t frag_n; } LolaCode;
typedef struct LolaPassCode {
    const char *name;
    int samplers;                              /* fragment textures, binding order */
    const char *sampler[LOLA_MAX_SAMPLERS];
    LolaCode spirv, msl, dxil;
} LolaPassCode;

extern const LolaPassCode g_lola_passes[LOLA_PASSES];
/* The uniform block's floats after its MVP, in order, and the NES
 * preset's values for them (curved and flat glass). */
extern const char *const g_lola_param_names[LOLA_PARAMS];
extern const float g_lola_curved[LOLA_PARAMS];
extern const float g_lola_flat[LOLA_PARAMS];

#endif
"""


def main():
    names, defaults = params_of(open(os.path.join(SRC, "shaders", "common.inc")).read())
    out = ["/* Generated by tools/lola/make_shaders.py from third_party/lola-retro",
           " * (Lola Retro by Zoki, MIT licence). Do not edit. */",
           '#include "platform/lola_shaders.h"', ""]
    table = []
    with tempfile.TemporaryDirectory() as tmp:
        for i, p in enumerate(PASSES):
            head, vert, frag = stages(inline(pass_path(p)))
            vs = vertex_src(head, vert)
            fs, samplers = fragment_src(head, frag)
            cid = p.replace("-", "_")
            for stage, src in (("vert", vs), ("frag", fs)):
                spv, msl, dxil = compile_stage(src, stage, tmp, cid)
                out.append(c_bytes("%s_%s_spv" % (cid, stage), spv))
                out.append(c_string("%s_%s_msl" % (cid, stage), msl))
                out.append(c_bytes("%s_%s_dxil" % (cid, stage), dxil))
            table.append((cid, samplers))
            print(p, samplers, file=sys.stderr)
    out.append("const LolaPassCode g_lola_passes[LOLA_PASSES] = {")
    for cid, samplers in table:
        out.append("    { \"%s\", %d, { %s },\n      { %s_vert_spv, sizeof(%s_vert_spv), %s_frag_spv, sizeof(%s_frag_spv) },\n"
                   "      { %s_vert_msl, sizeof(%s_vert_msl) - 1, %s_frag_msl, sizeof(%s_frag_msl) - 1 },\n"
                   "      { %s_vert_dxil, sizeof(%s_vert_dxil), %s_frag_dxil, sizeof(%s_frag_dxil) } }," % (
                       cid, len(samplers), ", ".join('"%s"' % s for s in samplers),
                       *([cid] * 12)))
    out.append("};\n")
    out.append("const char *const g_lola_param_names[LOLA_PARAMS] = {\n    %s\n};\n" %
               ",\n    ".join('"%s"' % n for n in names))
    for kind in ("curved", "flat"):
        vals = dict(defaults)
        vals.update(preset(os.path.join(SRC, "nes-%s.slangp" % kind)))
        out.append("const float g_lola_%s[LOLA_PARAMS] = {\n    %s\n};\n" % (
            kind, ",\n    ".join("%sf" % repr(vals[n]) for n in names)))
    open(OUT, "w").write("\n".join(out))
    open(HDR, "w").write(HEADER % (len(PASSES), len(names)))
    print("%d parameters" % len(names), file=sys.stderr)


main()
