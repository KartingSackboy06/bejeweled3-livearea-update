#!/usr/bin/env python3
"""bejeweled3-vita (renderer milestone 2): the game's shaders for GXM, as Cg that libshacccg compiles on the console.

    python3 vita_cg.py <shader_cache.cpp> <hlsl dump dir> <out.pack> [--cg-dir DIR] [--extra PACK] [--missing-from DIR]

--extra adds the shaders of another pack that this one lacks: the game builds 21 of its shaders itself while it runs, so
they are not in default.xex (port/vita/vita_shaders.pack has all 28). --missing-from writes only the shaders that have no
.bin file in DIR.

Inputs, both made on the PC from a copy of the game:
- shader_cache.cpp: Renut's XenosRecomp cache (the Windows-target one lists every shader); this reads its metadata
  (ShaderCacheEntry rows, vertex inputs, literals), not the DXIL/SPIR-V.
- the HLSL dump (XENOS_RECOMP_HLSL_DUMP): one vs_/ps_<hash>.hlsl per shader.

Output: one pack file for ux0:data/bejeweled3/ (port/vita/renut/shader_cache_vita.cpp loads it at start):

    header   'BJ3G' u32 version, u32 layout (kShaderCacheLayout), u32 entries, u32 inputs, u32 literals, u32 shaders
    entries  ShaderCacheEntry rows as the cache has them (little endian u64 + u32 fields, layout 7)
    inputs   ShaderVertexInput rows (8 bytes)
    literals ShaderLiteral rows (20 bytes)
    shaders  per translated shader: u64 hash, u32 stage (0 vertex, 1 pixel), u32 flags, u32 texture slot mask,
             u32 vertex input location mask, u32 cg bytes, then the Cg text (NUL-terminated, padded to 4)

What the Cg looks like (plume_gxm.cpp binds it):
- float constants: `uniform RenutConsts g_Consts : BUFFER[0]` (256 float4), the guest register file of the stage;
- the shared constants the epilogue / alpha test read: `uniform float4 g_Screen0, g_Screen1` (vertex: screen scale.xy,
  screen offset.xy / viewport size.xy, screen-space flag) and `uniform float4 g_Alpha` (pixel: test func, threshold);
- vertex inputs: `float4 a<location>` (no semantic, found by name), the location Renut's input layout gives;
- textures: `uniform sampler2D s<slot> : TEXUNIT<slot>`, slot = the guest fetch constant (shared-constants word / 4).

Shaders this cannot translate (memexport, vertex fetch from memory, 3D textures, ...) are left out with the reason;
Renut then treats them as missing (draws using them are skipped).
"""
import argparse
import os
import re
import struct
import sys


class Unsupported(Exception):
    pass


# ---- shader_cache.cpp ----------------------------------------------------------------------------------------------

def parse_cache(path):
    text = open(path, encoding='utf-8', errors='replace').read()

    def block(name):
        m = re.search(r'\b' + name + r'\[\]\s*=\s*\{', text)
        if not m:
            raise SystemExit(f'{path}: no {name}')
        i = m.end()
        depth = 1
        j = i
        while depth:
            c = text[j]
            if c == '{':
                depth += 1
            elif c == '}':
                depth -= 1
            j += 1
        return text[i:j - 1]

    def rows(body):
        out = []
        for m in re.finditer(r'\{((?:[^{}]|\{[^{}]*\})*)\}', body):
            nums = [int(x, 0) for x in re.findall(r'0x[0-9A-Fa-f]+|\d+', m.group(1))]
            out.append(nums)
        return out

    entries = rows(block('g_shaderCacheEntries'))
    inputs = rows(block('g_shaderVertexInputs'))
    literals = rows(block('g_shaderLiterals'))
    count = int(re.search(r'g_shaderCacheEntryCount\s*=\s*(\d+)', text).group(1))
    layout = int(re.search(r'g_shaderCacheLayout\s*=\s*(\d+)', text).group(1))
    entries = entries[:count]
    for e in entries:
        if len(e) != 29:
            raise SystemExit(f'{path}: an entry has {len(e)} fields, layout {layout} has 29')
    return entries, inputs, literals, layout


# ---- HLSL -> Cg ----------------------------------------------------------------------------------------------------

PRELUDE = r'''// bejeweled3-vita: translated by port/tools/vita_cg.py from Renut's XenosRecomp HLSL
struct RenutConsts { float4 c[256]; };
#define g_C(INDEX) g_Consts.c[INDEX]
#define rcp(x) (1.0 / (x))
#define FLT_MIN (-3.402823466e+38)  // XenosRecomp: asfloat(0xff7fffff), the lowest float (not C's FLT_MIN)
#define FLT_MAX 3.402823466e+38
'''

VS_OUTPUTS = {  # HLSL output -> Cg semantic (GXM varyings)
    'oPos': 'POSITION',
    'oColor0': 'COLOR0', 'oColor1': 'COLOR1',
    **{f'oTexCoord{i}': f'TEXCOORD{i}' for i in range(10)},
}
PS_INPUTS = {
    'iColor0': 'COLOR0', 'iColor1': 'COLOR1',
    **{f'iTexCoord{i}': f'TEXCOORD{i}' for i in range(10)},
}
ALLOWED_CALLS = {
    'float2', 'float3', 'float4', 'dot', 'saturate', 'abs', 'frac', 'floor', 'min', 'max', 'clamp', 'sqrt',
    'rsqrt', 'rcp', 'lerp', 'exp2', 'log2', 'pow', 'g_C', 'tex2D', 'step', 'sign', 'trunc', 'ceil', 'cos', 'sin',
    'normalize', 'length', 'cross', 'fmod', 'max', 'if', 'float',
}


def bits_to_float(u):
    f = struct.unpack('<f', struct.pack('<I', u & 0xFFFFFFFF))[0]
    if f != f or f in (float('inf'), float('-inf')):
        raise Unsupported(f'literal 0x{u:08X} is not finite')
    r = repr(f)
    if 'e' in r or 'E' in r:
        r = '%.9e' % f
    elif '.' not in r:
        r += '.0'
    return r


def fold_asfloat(body):
    def vec(m):
        vals = [bits_to_float(int(x, 16)) for x in re.findall(r'0x([0-9A-Fa-f]+)', m.group(1))]
        return f'float{len(vals)}(' + ', '.join(vals) + ')'
    body = re.sub(r'asfloat\(uint[234]\(([^)]*)\)\)', vec, body)
    body = re.sub(r'asfloat\(0x([0-9A-Fa-f]+)u?\)', lambda m: bits_to_float(int(m.group(1), 16)), body)
    if 'asfloat' in body:
        raise Unsupported('asfloat of a non-literal')
    return body


def sampler_slots(full_text):
    """NAME -> fetch slot, from `#define NAME_Texture2DDescriptorIndex RENUT_SHARED_UINT(o)` (slot o / 4)."""
    slots = {}
    for m in re.finditer(r'#define (\w+)_Texture2DDescriptorIndex RENUT_SHARED_UINT\((\d+)\)', full_text):
        slots[m.group(1)] = int(m.group(2)) // 4
    return slots


def main_function(full_text):
    starts = [m.start() for m in re.finditer(r'^void main\(', full_text, re.M)]
    if not starts:
        raise Unsupported('no main')
    i = starts[-1]
    params_end = full_text.index('\n{', i)
    params = full_text[i:params_end]
    body_start = params_end + 2
    depth = 1
    j = body_start
    while depth:
        c = full_text[j]
        if c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
        j += 1
    body = full_text[body_start:j - 1]
    # The #defines between the shared constants and main (named constants: `#define Params g_C(0)`).
    head = full_text[:i]
    tail_defines = []
    for line in head.splitlines():
        m = re.match(r'#define (\w+)(\([^)]*\))? (.*g_C\(.*)$', line)
        if m and m.group(1) != 'g_C':
            tail_defines.append(line)
    return params, body, tail_defines


def ternaries(text):
    """select(c, a, b) -> ((c) ? (a) : (b)), inside out (predicated instructions, EFFECT_GOLDIFY; 2026-12-20)."""
    while True:
        i = text.rfind('select(')
        if i < 0:
            return text
        depth, start, args = 0, i + 7, []
        for j in range(i + 6, len(text)):
            c = text[j]
            if c == '(':
                depth += 1
            elif c == ')':
                depth -= 1
            if (c == ',' and depth == 1) or (c == ')' and depth == 0):
                args.append(text[start:j].strip())
                start = j + 1
                if depth == 0:
                    break
        if len(args) != 3:
            raise Unsupported('select() with other than three arguments')
        text = text[:i] + '(({}) ? ({}) : ({}))'.format(*args) + text[j + 1:]


def translate(path):
    full = open(path, encoding='utf-8').read()
    name = os.path.basename(path)
    stage = 0 if name.startswith('vs_') else 1
    params, body, defines = main_function(full)
    if 'memExport(' in body or 'g_MemExportStream' in body:
        raise Unsupported('memexport')
    if 'vfetchMemory(' in body or 'vfetchBound' in body:
        raise Unsupported('vertex fetch from memory')
    slots_by_name = sampler_slots(full)

    # Input locations (vertex) from the parameter list.
    locations = {}
    for m in re.finditer(r'\[\[vk::location\((\d+)\)\]\] in float4 (\w+)', params):
        locations[m.group(2)] = int(m.group(1))

    lines = body.split('\n')
    out = []
    for line in lines:
        s = line.strip()
        if not s or s == 'return;':
            continue
        if re.match(r'^(o\w+) = 0\.0;$', s):
            continue  # zero-initialised outputs: only written ones are declared
        if re.match(r'^renutVertexRegisters\(', s):
            continue
        if re.match(r'^(int a0|int aL) = 0;$', s) or s == 'float lod = 0.0;':
            continue
        if s.startswith('CubeMapData '):
            continue
        if re.match(r'^float4 (oPts|eA|eM\d) = 0\.0;$', s):
            continue
        if s.startswith('oPointSize ='):
            continue
        if s.startswith('banjoBlendSkip(') or s.startswith('oC0 = banjoTrim('):
            continue
        m = re.match(r'^float4 (\w+) = 0\.0;$', s)
        if m:
            out.append(f'float4 {m.group(1)} = float4(0.0, 0.0, 0.0, 0.0);')
            continue
        m = re.match(r'^alphaTest\((\w+\.w), g_AlphaTestFunc, g_AlphaThreshold\);$', s)
        if m:
            out.append(f'renutAlphaTest({m.group(1)});')
            continue
        out.append(s)
    # `float4 rN = iX;` whose register is never read again: no input (a varying the vertex shader may not write).
    for idx, line in enumerate(out):
        m = re.match(r'^float4 (r\d+) = (i\w+);$', line)
        if m and not any(re.search(r'\b' + m.group(1) + r'\b', other) for other in out[idx + 1:]):
            out[idx] = f'float4 {m.group(1)} = float4(0.0, 0.0, 0.0, 0.0);'
    text = ternaries('\n'.join(out))
    if len(re.findall(r'\bp0\b', text)) == 1:
        text = text.replace('bool p0 = false;\n', '')
    if 'ps = 0.0' not in text and re.search(r'\bps\b', text):
        text = 'float ps = 0.0;\n' + text

    # Texture fetches.
    tex_mask = 0

    def tfetch(m):
        nonlocal tex_mask
        res, smp, coord, off = m.group(1), m.group(2), m.group(3), m.group(4)
        if not res.endswith('_Texture2DDescriptorIndex') or not smp.endswith('_SamplerDescriptorIndex'):
            raise Unsupported(f'texture fetch {res}')
        base = res[:-len('_Texture2DDescriptorIndex')]
        if base not in slots_by_name:
            raise Unsupported(f'texture {base} has no slot')
        if re.sub(r'\s', '', off) not in ('float2(0,0)', 'float2(0.0,0.0)'):
            raise Unsupported(f'texture fetch offset {off}')
        slot = slots_by_name[base]
        tex_mask |= 1 << slot
        return f'tex2D(s{slot}, {coord})'

    text = re.sub(r'tfetch2D\((\w+), (\w+), ([^,]+), (float2\([^)]*\))\)', tfetch, text)
    text = fold_asfloat(text)

    for call in set(re.findall(r'\b([A-Za-z_]\w*)\(', text)):
        if call not in ALLOWED_CALLS and call not in ('renutAlphaTest',) and not any(
                d.startswith(f'#define {call}(') for d in defines):
            raise Unsupported(f'call {call}()')
    if re.search(r'\buint\b|\bint\b(?!\w)', text):
        raise Unsupported('integer arithmetic')
    if 'g_Booleans' in text:
        raise Unsupported('booleans')

    used = set(re.findall(r'\b[io][A-Z]\w*', text))

    # Swizzle width fix: `x.xyz = y.abcd;` (HLSL truncates) -> `x.xyz = y.abc;`.
    def trunc(m):
        lhs, mask, rhs, swz = m.group(1), m.group(2), m.group(3), m.group(4)
        if len(swz) > len(mask):
            swz = swz[:len(mask)]
        return f'{lhs}.{mask} = {rhs}.{swz};'
    text = re.sub(r'^(\w+)\.([xyzw]{1,4}) = (\w+)\.([xyzw]{1,4});$', trunc, text, flags=re.M)

    # Parameters.
    sig = []
    input_mask = 0
    bgra_defines = []
    if stage == 0:
        for n in sorted(used):
            if n in locations:
                loc = locations[n]
                sig.append(f'float4 a{loc}')
                input_mask |= 1 << loc
                # An input BGRA in memory (D3DCOLOR) arrives as RGBA from GXM: plume_gxm sets g_Bgra[loc / 4][loc % 4]
                # to 1 for those (a uniform, so each shader has one GXP whatever its vertex formats).
                bgra_defines.append(f'#define IN_a{loc} (g_Bgra[{loc // 4}].{"xyzw"[loc % 4]} > 0.5 ? a{loc}.zyxw : a{loc})\n')
                text = re.sub(r'\b' + n + r'\b', f'IN_a{loc}', text)
            elif n.startswith('i'):
                raise Unsupported(f'vertex input {n}')
        for n in sorted(used):
            if n.startswith('o'):
                if n not in VS_OUTPUTS:
                    raise Unsupported(f'vertex output {n}')
                sig.append(f'out float4 {n} : {VS_OUTPUTS[n]}')
        if 'oPos' not in used:
            raise Unsupported('no position')
        sig.append('uniform RenutConsts g_Consts : BUFFER[0]')
        if input_mask:
            sig.append('uniform float4 g_Bgra[4]')
        if 'g_ScreenSpace' in text:
            sig.append('uniform float4 g_Screen0')
            sig.append('uniform float4 g_Screen1')
            text = (text.replace('g_ScreenSpace != 0', 'g_Screen1.z != 0.0')
                        .replace('g_ScreenScale', 'g_Screen0.xy').replace('g_ScreenOffset', 'g_Screen0.zw')
                        .replace('g_ViewportSize', 'g_Screen1.xy'))
    else:
        for n in sorted(used):
            if n.startswith('i'):
                if n not in PS_INPUTS:
                    raise Unsupported(f'pixel input {n}')
                sig.append(f'float4 {n} : {PS_INPUTS[n]}')
        if tex_mask >> 16:
            raise Unsupported('texture slot above 15 (GXM has 16 units)')
        for slot in range(16):
            if tex_mask >> slot & 1:
                sig.append(f'uniform sampler2D s{slot} : TEXUNIT{slot}')
        sig.append('uniform RenutConsts g_Consts : BUFFER[0]')
        if 'renutAlphaTest(' in text:
            sig.append('uniform float4 g_Alpha')
        sig.append('out float4 oC0 : COLOR')
    for leftover in ('g_ScreenSpace', 'g_AlphaTestFunc', 'g_AlphaThreshold', 'g_Tessellation', 'iVertexId'):
        if leftover in text:
            raise Unsupported(f'{leftover} outside the known patterns')

    alpha = ''
    if stage == 1 and 'renutAlphaTest(' in text:
        # Renut's alphaTest (shader_common.h): func 0 never, 1 <, 2 ==, 3 <=, 4 >, 5 !=, 6 >=, 7 always.
        alpha = ('#define renutAlphaTest(a) { float f_ = g_Alpha.x, r_ = g_Alpha.y; '
                 'if (f_ < 6.5 && !((f_ > 0.5 && f_ < 1.5 && (a) < r_) || (f_ > 1.5 && f_ < 2.5 && (a) == r_) || '
                 '(f_ > 2.5 && f_ < 3.5 && (a) <= r_) || (f_ > 3.5 && f_ < 4.5 && (a) > r_) || '
                 '(f_ > 4.5 && f_ < 5.5 && (a) != r_) || (f_ > 5.5 && (a) >= r_))) discard; }\n')

    # The body's `ps` scalar and each output start at zero (as the HLSL's).
    inits = []
    for n in sorted(used):
        if n.startswith('o'):
            inits.append(f'{n} = float4(0.0, 0.0, 0.0, 0.0);')
    src = (PRELUDE + alpha + ''.join(bgra_defines) + '\n'.join(defines) + '\n'
           + 'void main(\n    ' + ',\n    '.join(sig) + ')\n{\n    '
           + '\n    '.join(inits + text.split('\n')) + '\n}\n')
    if stage == 1:
        src = scalar_constants(src)
    return stage, tex_mask, input_mask, src


def scalar_constants(src):
    """Pixel shaders: each constant used becomes a uniform of its own (`uniform float4 cu12`) in place of the 256-entry
    BUFFER[0]. A buffer is read from memory by every fragment on the SGX; default uniforms are loaded into registers
    once a draw (the back end fills them from the constant buffer). Measured on the console: the buffer made a
    full-screen pass ~30 ms at 111 MHz. A computed index keeps the buffer."""
    body = src.replace('#define g_C(INDEX) g_Consts.c[INDEX]', '')
    if re.search(r'\bg_C\((?!\d+\))', body):
        return src
    used = sorted({int(n) for n in re.findall(r'\bg_C\((\d+)\)', body)})
    body = re.sub(r'\bg_C\((\d+)\)', r'cu\1', body)
    body = body.replace('struct RenutConsts { float4 c[256]; };\n', '')
    decl = ',\n    '.join(f'uniform float4 cu{n}' for n in used)
    return body.replace('uniform RenutConsts g_Consts : BUFFER[0]', decl) if used else \
        body.replace('uniform RenutConsts g_Consts : BUFFER[0],\n    ', '')


# ---- pack ----------------------------------------------------------------------------------------------------------

def pack(entries, inputs, literals, layout, shaders):
    out = bytearray()
    out += struct.pack('<4sIIIIII', b'BJ3G', 1, layout, len(entries), len(inputs), len(literals), len(shaders))
    for e in sorted(entries, key=lambda e: e[0]):
        out += struct.pack('<Q', e[0]) + struct.pack('<27I', *e[1:28]) + struct.pack('<I', e[28])
    for r in inputs:
        out += struct.pack('<BBBBBBH', *r)
    for r in literals:
        out += struct.pack('<5I', r[0], *r[1:5])
    for h, stage, tex_mask, input_mask, src in shaders:
        data = src.encode() + b'\0'
        data += b'\0' * (-len(data) % 4)
        out += struct.pack('<QIIIII', h, stage, 0, tex_mask, input_mask, len(data)) + data
    return bytes(out)


def unpack(path):
    data = open(path, 'rb').read()
    magic, version, layout, ne, ni, nl, ns = struct.unpack_from('<4sIIIIII', data, 0)
    if magic != b'BJ3G' or version != 1:
        raise SystemExit(f'{path}: not a shader pack')
    off = 28
    entries = [list(struct.unpack_from('<Q28I', data, off + 120 * i)) for i in range(ne)]
    off += 120 * ne
    inputs = [list(struct.unpack_from('<BBBBBBH', data, off + 8 * i)) for i in range(ni)]
    off += 8 * ni
    literals = [list(struct.unpack_from('<5I', data, off + 20 * i)) for i in range(nl)]
    off += 20 * nl
    shaders = []
    for _ in range(ns):
        h, stage, _flags, tex_mask, input_mask, size = struct.unpack_from('<QIIIII', data, off)
        shaders.append((h, stage, tex_mask, input_mask, data[off + 28:off + 28 + size].rstrip(b'\0').decode()))
        off += 28 + size
    if off != len(data):
        raise SystemExit(f'{path}: {len(data) - off} bytes too many')
    return entries, inputs, literals, layout, shaders


INPUTS, LITERALS = 24, 26  # an entry's fields: first row, then the number of rows


def merge(base, extra, wanted):
    """base plus those of extra's shaders whose hash is wanted; their inputs and literals go to the end."""
    entries, inputs, literals, layout, shaders = base
    if extra[3] != layout:
        raise SystemExit(f'the extra pack has layout {extra[3]}, this one {layout}')
    added = set()
    for e in extra[0]:
        if not wanted(e[0]):
            continue
        e = list(e)
        e[1:5] = [0, 0, 0, 0]  # DXIL / SPIR-V places: not used on the Vita
        for field, rows, source in ((INPUTS, inputs, extra[1]), (LITERALS, literals, extra[2])):
            first, count = e[field], e[field + 1]
            e[field] = len(rows)
            rows += source[first:first + count]
        entries.append(e)
        added.add(e[0])
    shaders += [s for s in extra[4] if s[0] in added]
    return len(added)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('cache')
    ap.add_argument('hlsl_dir')
    ap.add_argument('out')
    ap.add_argument('--cg-dir', help='also write each Cg file here (to read)')
    ap.add_argument('--extra', help='a pack whose shaders are added when this one lacks them')
    ap.add_argument('--missing-from', help='keep only the shaders without a container in this folder')
    args = ap.parse_args()
    entries, inputs, literals, layout = parse_cache(args.cache)
    known = {e[0] for e in entries}
    shaders = []
    skipped = {}
    for name in sorted(os.listdir(args.hlsl_dir)):
        m = re.match(r'(vs|ps)_([0-9a-f]{16})\.hlsl$', name)
        if not m:
            continue
        h = int(m.group(2), 16)
        if h not in known:
            skipped[name] = 'not in the cache'
            continue
        try:
            stage, tex_mask, input_mask, src = translate(os.path.join(args.hlsl_dir, name))
        except Unsupported as e:
            skipped[name] = str(e)
            continue
        shaders.append((h, stage, tex_mask, input_mask, src))
        if args.cg_dir:
            os.makedirs(args.cg_dir, exist_ok=True)
            with open(os.path.join(args.cg_dir, name[:-5] + '.cg'), 'w') as f:
                f.write(src)
    extra = 0
    if args.extra:
        have = {e[0] for e in entries}
        base = (entries, inputs, literals, layout, shaders)
        extra = merge(base, unpack(args.extra), lambda h: h not in have)
        shaders.sort(key=lambda s: (s[1], s[0]))
    if args.missing_from:
        stored = {int(n[3:19], 16) for n in os.listdir(args.missing_from) if re.fullmatch(r'[vp]s_[0-9a-f]{16}\.bin', n)}
        some = ([], [], [], layout, [])
        merge(some, (entries, inputs, literals, layout, shaders), lambda h: h not in stored)
        entries, inputs, literals, layout, shaders = some
    data = pack(entries, inputs, literals, layout, shaders)
    with open(args.out, 'wb') as f:
        f.write(data)
    reasons = {}
    for r in skipped.values():
        reasons[r] = reasons.get(r, 0) + 1
    print(f'{args.out}: {len(entries)} entries, {len(shaders)} shaders translated ({extra} from the extra pack), {len(skipped)} left out '
          f'({", ".join(f"{n} {r}" for r, n in sorted(reasons.items(), key=lambda x: -x[1]))}); {len(data)} bytes')


if __name__ == '__main__':
    main()
