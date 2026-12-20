#!/usr/bin/env python3
"""See-through kept pictures (layers_block.cpp; 2026-12-20, NATIVE_REWRITE_PLAN.md) for Diamond Mine's frame and Ice Storm's decorations.
After apply_vita_quest.py. Idempotent."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_layers.py'
p = root / 'src/renut_engine/gpu/d3d/d3d_native_state.cpp'
s = p.read_text()
if MARK not in s:
    a = 'void StoreBlendControl(Device d, u32 value, bool separate_order) {\n'
    z = '}  // namespace renut::gpu::native'
    if s.count(a) != 1 or s.count(z) != 1:
        sys.exit('layers: d3d_native_state hook points')
    s = s.replace(a, f'''// {MARK}: what a blend becomes while a see-through picture is made (1), put on the screen (2) or wiped (3)
int g_layer_blend = 0;
Device g_layer_device;
u32 LayerBlend(u32 v) {{
  if (g_layer_blend == 2) return 0x07010701u;                 // ONE, INV_SRC_ALPHA
  if (g_layer_blend == 3) return 0;                           // ZERO, ZERO
  if (g_layer_blend == 4) return 0x07000700u;                 // ZERO, INV_SRC_ALPHA: fade what is there
  if (g_layer_blend == 5) return 0x01010101u;                 // ONE, ONE: add
  if (v == 0x10001u) return v;                                // no blending: the picture's own alpha
  const bool covers = ((v >> 8) & 31) == 7;                   // onto INV_SRC_ALPHA: cover; anything else (additive): light only
  return (v & 0xFFFFu) | (covers ? 0x07010000u : 0x01000000u);
}}
''' + a + '''  g_layer_device = d;
  if (g_layer_blend) value = LayerBlend(value);
''')
    s = s.replace(z, f'''void SetLayerBlend(int mode) {{  // {MARK}
  g_layer_blend = mode;
  Device d = g_layer_device;
  if (d) StoreBlendControl(d, d.W(kBlendFlags) & 0x80000000u ? BlendControl(d.W(kBlendState), (d.W(kBlendFlags) & 0x40000000u) != 0) : 0x10001u, false);
}}
''' + z)
    p.write_text(s)
    print('layers:', p.name)
if 'g_layer_blend == 5' not in s:  # 2026-12-20: fading one picture into another (the relic's loop)
    old = '  if (g_layer_blend == 3) return 0;                           // ZERO, ZERO\n'
    if s.count(old) != 1:
        sys.exit('layers: blend hook')
    s = s.replace(old, old + '  if (g_layer_blend == 4) return 0x07000700u;                 // ZERO, INV_SRC_ALPHA: fade what is there\n'
                  '  if (g_layer_blend == 5) return 0x01010101u;                 // ONE, ONE: add\n')
    p.write_text(s)
    print('layers: fading', p.name)
g = root / 'src/bejeweled3_frame_hooks.cpp'
t = g.read_text()
a, z = '// layers begin\n', '// layers end\n'
if a in t:
    t = t[:t.index(a)] + t[t.index(z) + len(z):]
new = t.rstrip('\n') + '\n\n' + a + (pathlib.Path(__file__).parent / 'layers_block.cpp').read_text() + z
if new != g.read_text():
    g.write_text(new)
    print('layers:', g.name)
head = 'DEFINE_REX_FUNC(sub_8240A6B8) {\n\tREX_FUNC_PROLOGUE();\n'
f = next((f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if head in f.read_text()), None)
if f is None:
    sys.exit('layers: 8240A6B8 not found')
s = f.read_text()
if 'Bj3MaskMode' not in s:
    s = s.replace(head, f'void Bj3MaskMode(uint32_t mode);  // {MARK}\n' + head + f'\tBj3MaskMode(ctx.r4.u32);  // {MARK}\n')
    f.write_text(s)
    print('layers: mask mode', f.name)
for func, slot in (('829F4858', '0'), ('8296D098', '1'), ('829AEA90', '2'), ('829ACAD0', 'ctx.r5.u32 == 0 ? 3 : 9'), ('829AE858', '4'), ('82A14078', '5')):
    head = f'DEFINE_REX_FUNC(sub_{func}) {{\n\tREX_FUNC_PROLOGUE();\n'
    f = next((f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if head in f.read_text()), None)
    if f is None:
        sys.exit(f'layers: {func} not found')
    s = f.read_text()
    if f'0x{func}u)) return;  // {MARK}' in s:
        continue
    s = s.replace(head, head + f'\tif (Bj3Layer(ctx, base, {slot}, 0x{func}u)) return;  // {MARK}\n')
    decl = f'bool Bj3Layer(PPCContext& ctx, uint8_t* base, uint32_t slot, uint32_t call);  // {MARK}\n'
    if decl not in s:
        s = s.replace('\n', '\n' + decl, 1)
    f.write_text(s)
    print('layers:', func, f.name)
call = '\tctx.lr = 0x8295A654;\n\tsub_829573C8(ctx, base);\n'  # Lightning's panel, called from 8295A638 only
f = next((f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_8295A638)' in f.read_text()), None)
s = f.read_text() if f else ''
if '0x829573C8u' not in s:
    if s.count(call) != 1:
        sys.exit('layers: the panel')
    s = s.replace(call, f'\tctx.lr = 0x8295A654;\n\tif (!Bj3Layer(ctx, base, 6, 0x829573C8u)) sub_829573C8(ctx, base);  // {MARK}\n')
    decl = f'bool Bj3Layer(PPCContext& ctx, uint8_t* base, uint32_t slot, uint32_t call);  // {MARK}\n'
    if decl not in s:
        s = s.replace('\n', '\n' + decl, 1)
    f.write_text(s)
    print('layers: panel', f.name)
