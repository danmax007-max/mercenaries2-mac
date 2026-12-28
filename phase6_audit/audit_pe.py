#!/usr/bin/env python3
"""Phase 6 audit — PE scans: 30/60 FPS candidates (big-endian floats), Bink refs, config strings."""
import re, struct, sys

IMG = '/tmp/m2_x360_prep/phase6_audit/default_xex_pe.bin'
BASE = 0x82000000

# section table from extraction (name, va, vsz, rawsz, rawoff)
SECS = [
    ('.rdata',  0x82000600, 0x10049c, 0x100600, 0x000600),
    ('.pdata',  0x82100c00, 0x0458d0, 0x045a00, 0x0100c00),
    ('BINKBSS', 0x82146600, 0x0028e0, 0x002a00, 0x0146600),
    ('.text',   0x82150000, 0x8eddb4, 0x8ede00, 0x0149000),
    ('BINK',    0x82a3de00, 0x010848, 0x010a00, 0x0a36e00),
    ('.data',   0x82a50000, 0xe5e0dc, 0x398e00, 0x0a47800),
    ('.XBMOVIE',0x838ae200, 0x00000c, 0x000200, 0x0de0600),
    ('.tls',    0x838ae400, 0x00001d, 0x000200, 0x0de0800),
    ('BINKDATA',0x838ae600, 0x003d88, 0x003e00, 0x0de0a00),
    ('.edata',  0x838c0000, 0x000a25, 0x000c00, 0x0de4800),
    ('.idata',  0x838d0000, 0x0004b2, 0x000600, 0x0de5400),
    ('.XBLD',   0x838e0000, 0x0000b0, 0x000200, 0x0de5a00),
    ('.reloc',  0x838e0200, 0x0f87f0, 0x0f8800, 0x0de5c00),
]

def locate(off):
    for name, va, vsz, rsz, rp in SECS:
        if rp <= off < rp + rsz:
            rva = off - rp
            return f'{name}+0x{rva:x} (VA {BASE + rp + rva:#010x})'
    return f'GAP/unk (VA {BASE + off:#010x})'

d = open(IMG, 'rb').read()
print(f'== PE image {len(d):#x} bytes ==\n')

# ---------- Target 2: big-endian float scan ----------
FLOATS = {
    '1/30.0f  (0.03333)': 0x3D088889,
    '33.333f  (ms per 1/30)': 0x42055555,
    '1/60.0f  (0.016667)': 0x3C888889,
    '16.667f  (ms per 1/60)': 0x41855555,
    '30.0f': 0x41F00000,
    '60.0f': 0x42700000,
    '1/15.0f (0.06667)': 0x3D888889,
    '0.05f   (20ms PAL50)': 0x3D4CCCCD,
    '1/25.0f (0.04)': 0x3D23D70A,
    '1/50.0f (0.02)': 0x3CA3D70A,
    '2.0f': 0x40000000,
    '0.5f': 0x3F000000,
}
print('--- big-endian float hits (PPC data is BE) ---')
for label, val in FLOATS.items():
    pat = struct.pack('>I', val)
    hits = [m.start() for m in re.finditer(re.escape(pat), d)]
    # filter: for common values keep all but summarize; for rare ones list all
    print(f'\n{label} [{pat.hex().upper()}]: {len(hits)} hits')
    if len(hits) <= 40:
        for h in hits:
            print(f'   off={h:#09x}  {locate(h)}')
    else:
        # bucket by section
        from collections import Counter
        c = Counter(locate(h).split(' ')[0] for h in hits)
        print('   by section:', dict(c))
        # show .rdata/.data hits only (code-section hits for these constants are less patchable)
        shown = 0
        for h in hits:
            loc = locate(h)
            if loc.startswith('.rdata') or loc.startswith('.data'):
                print(f'   off={h:#09x}  {loc}')
                shown += 1
                if shown >= 25:
                    print('   ... (truncated)')
                    break

# ---------- strings: frame-limit / present / timestep ----------
print('\n--- string hits: frame/present/fps/timestep ---')
strs = [(m.start(), m.group()) for m in re.finditer(rb'[ -~]{4,}', d)]
KEYS = [b'resentinterval', b'resent_interval', b'd3dpresent', b'framelimit', b'frame_limit',
        b'maxframe', b'max_frame', b'targetframe', b'fps', b'FPS', b' timestep', b'Timestep',
        b'TIMESTEP', b'physics time', b'PhysicTime', b'fixedtimestep', b'FixedStep',
        b'sleep', b'Sleep', b'yield', b'VerticalSync', b'versync', b'vsync', b'VSync',
        b'30 fps', b'30fps', b'60fps', b'60 fps', b'frame rate', b'Framerate', b'FrameRate',
        b'framerate', b'tick', b'Tick']
seen = set()
for off, s in strs:
    sl = s.lower()
    if any(k.lower().encode('latin1') in s or k in s for k in KEYS):
        if s in seen: continue
        seen.add(s)
        print(f'   off={off:#09x} {locate(off)}  {s[:90]!r}')

# ---------- Target 3: Bink video refs ----------
print('\n--- string hits: .bik / video / logo / intro ---')
for off, s in strs:
    if b'.bik' in s or b'.BIK' in s or b'bink' in s.lower() or b'XBMOVIE' in s \
       or b'pandemic' in s.lower() or b'ealaunch' in s.lower() or b'intro' in s.lower() \
       or b'logo' in s.lower() or b'movie' in s.lower():
        print(f'   off={off:#09x} {locate(off)}  {s[:90]!r}')

# ---------- Target 3b: render/LOD/fog/draw-distance config ----------
print('\n--- string hits: render config / LOD / fog / draw distance ---')
RKEYS = [b'drawdistance', b'draw_distance', b'distancedraw', b'lodbias', b'lodbias', b'lod',
         b'fog', b'Fog', b'FOG', b'shadowquality', b'shadow_quality', b'renderquality',
         b'render_quality', b'videooption', b'graphics', b'Graphic', b'effectquality',
         b'particle', b'waterr', b'postprocess', b'post_process', b'antialias', b'aniso',
         b'texturequality', b'texture_quality', b'skinning', b'detail', b'quality']
seen2 = set()
for off, s in strs:
    if any(k.encode('latin1') in s for k in RKEYS):
        if s in seen2: continue
        seen2.add(s)
        print(f'   off={off:#09x} {locate(off)}  {s[:90]!r}')