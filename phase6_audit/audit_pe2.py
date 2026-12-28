#!/usr/bin/env python3
"""Phase 6 audit — part 2: string scans + targeted region dumps."""
import re, struct

IMG = '/tmp/m2_x360_prep/phase6_audit/default_xex_pe.bin'
BASE = 0x82000000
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
            return f'{name}+0x{off-rp:x} (VA {BASE+rp+(off-rp):#010x})'
    return f'GAP (VA {BASE+off:#010x})'

d = open(IMG, 'rb').read()
strs = [(m.start(), m.group()) for m in re.finditer(rb'[ -~]{4,}', d)]

def scan(label, keys, limit=80):
    print(f'\n--- {label} ---')
    n = 0
    seen = set()
    for off, s in strs:
        if any(k in s for k in keys) and s not in seen:
            seen.add(s)
            print(f'   off={off:#09x} {locate(off)}  {s[:95]!r}')
            n += 1
            if n >= limit:
                print('   ...(truncated)')
                break

scan('frame/present/fps/timestep strings',
     [b'resentinterval', b'ResentInterval', b'D3DPresent', b'd3dpresent', b'FrameLimit',
      b'frame_limit', b'FrameLimit', b'MaxFrame', b'maxframe', b'TargetFrame', b'targetframe',
      b'Framerate', b'FrameRate', b'framerate', b'FRAMERATE', b'Timestep', b'timestep',
      b'TIMESTEP', b'FixedStep', b'fixedstep', b'PhysicsTime', b'physicstime', b'VerticalSync',
      b'verticalsync', b'versync', b'VSync', b'vsync', b'30 fps', b'30fps', b'60fps', b'60 fps',
      b'frame rate', b'XSleep', b'xsleep', b'timeBeginPeriod', b'TimeBeginPeriod',
      b'synchronizeFrameAndPhysics', b'FrameLimiter', b'framelifminder', b'FPS'])

scan('Bink / video / logo / intro strings',
     [b'.bik', b'.BIK', b'Bink', b'BINK', b'bink', b'XBMOVIE', b'xmovie', b'Pandemic',
      b'pandemic', b'PANDEMIC', b'Intro', b'intro', b'INTRO', b'Logo', b'logo', b'LOGO',
      b'Movie', b'movie', b'MOVIE', b'EA.bik', b'ea.bik', b'EALAUNCH', b'ealaunch',
      b'Xbox360', b'xbox360', b'Splash', b'splash', b'Trailer', b'trailer'])

scan('render config / LOD / fog / quality strings',
     [b'drawdistance', b'DrawDistance', b'DRAW_DISTANCE', b'draw_distance', b'LodBias',
      b'lodbias', b'LOD', b'lod', b'Fog', b'fog', b'FOG', b'ShadowQuality', b'shadowquality',
      b'RenderQuality', b'renderquality', b'VideoOption', b'videooption', b'Graphics',
      b'graphics', b'Graphic', b'EffectQuality', b'effectquality', b'Particle', b'particle',
      b'Particle', b'PostProcess', b'postprocess', b'AntiAliasing', b'antialiasing',
      b'Aniso', b'aniso', b'TextureQuality', b'texturequality', b'Skinning', b'skinning',
      b'Quality', b'quality', b'QUALITY', b'Detail', b'detail', b'Detail'])

# ---- targeted region dumps as BE floats ----
def dump_floats(start, end, label):
    print(f'\n--- {label} [{start:#x}..{end:#x}] as BE u32/f32 ---')
    for o in range(start, end, 16):
        row = d[o:o+16]
        words = struct.unpack('>4I', row)
        floats = struct.unpack('>4f', row)
        fs = ' '.join(f'{f:12.6g}' if (f == f and abs(f) < 1e9) else '     -     ' for f in floats)
        ws = ' '.join(f'{w:08x}' for w in words)
        print(f'{o:09x}: {ws}  |{fs}|')

# the .data cluster with 30.0/60.0/1-60
dump_floats(0x0b7d840, 0x0b7d8e0, '.data cluster (30/60/1-60 hits)')
dump_floats(0x0b7c5f0, 0x0b7c620, '.data 0xb7c5fc cluster')
dump_floats(0x0b7b0f0, 0x0b7b120, '.data 0xb7b104 cluster')
# .rdata 1/30+1/50 pair records
dump_floats(0x0015140, 0x00151c0, '.rdata 1/30+1/50 pair #1')
dump_floats(0x001a4f0, 0x001a570, '.rdata 1/30+1/50 pair #2')
# strings near the .data cluster? search strings within 0xb70000..0xb80000
print('\n--- strings near .data cluster 0xb70000..0xb7e000 ---')
for off, s in strs:
    if 0x0b70000 <= off < 0x0b7e000:
        print(f'   off={off:#09x} {s[:90]!r}')