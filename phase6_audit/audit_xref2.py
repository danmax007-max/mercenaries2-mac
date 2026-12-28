#!/usr/bin/env python3
"""Phase 6 audit — part 5: whole-image BE pointer scan for key VAs (data-table xrefs)."""
import re, struct

d = open('/tmp/m2_x360_prep/phase6_audit/default_xex_pe.bin','rb').read()
BASE = 0x82000000
SECS = [
    ('.rdata',  0x100600, 0x10049c),
    ('.pdata',  0x0100c00, 0x045a00),
    ('BINKBSS', 0x0146600, 0x002a00),
    ('.text',   0x0149000, 0x8ede00),
    ('BINK',    0x0a36e00, 0x010a00),
    ('.data',   0x0a47800, 0x398e00),
    ('.XBMOVIE',0x0de0600, 0x000200),
    ('.tls',    0x0de0800, 0x000200),
    ('BINKDATA',0x0de0a00, 0x003e00),
    ('.edata',  0x0de4800, 0x000c00),
    ('.idata',  0x0de5400, 0x000600),
    ('.XBLD',   0x0de5a00, 0x000200),
    ('.reloc',  0x0de5c00, 0x0f8800),
]
def sec_of(off):
    for name, rp, rsz in SECS:
        if rp <= off < rp + rsz:
            return f'{name}+0x{off-rp:x}'
    return f'GAP@{off:#x}'

targets = [
    (0x820d2570, '"Adaptive Framerate"'),
    (0x820d2584, '"Variable Framerate"'),
    (0x820d2598, '"Hybrid Framerate"'),
    (0x820cfc4f, '" F8 Toggle FPS"'),
    (0x820cdd47, '" [framerate] "'),
    (0x820d8668, '"PlayIntroMovies"'),
    (0x820ce23e, '" PlayIntroMovies 1 "'),
    (0x820effec, '"%s\\%s.bik"'),
    (0x8201e6bc, '"timestep"'),
    (0x8203d280, '"motionTimestep"'),
    (0x820c796c, '"MtTimestep taken (ms)"'),
    (0x8203121c, '"synchronizeFrameAndPhysicsTime"'),
    (0x82061488, '"shadowQuality"'),
    (0x8207d444, '"LODBias"'),
    (0x8207a4ec, '"oFog"'),
    (0x82051984, '1/60.0f Havok float'),
    (0x82015160, '1/30.0f record #1'),
    (0x82b7d880, '.data 30/60/120 table'),
    (0x82b7d8c0, '.data 1/60 table'),
    (0x820519ac, '9.81 gravity'),
]
for va, label in targets:
    pat = struct.pack('>I', va)
    hits = [m.start() for m in re.finditer(re.escape(pat), d)]
    # also LE (pointers are BE on PPC, but check anyway)
    hits_le = [m.start() for m in re.finditer(re.escape(struct.pack('<I', va)), d)]
    print(f'{label}  VA {va:#010x}: BE ptrs={len(hits)} LE ptrs={len(hits_le)}')
    for h in hits[:10]:
        print(f'    ptr @ {h:#09x} ({sec_of(h)})  -> table entry VA {BASE+h:#010x}')
    # context: strings/pointers near the first hit
    if hits:
        h = hits[0]
        ctx = d[max(0,h-32):h+48]
        ws = ' '.join(f'{w:08x}' for w in struct.unpack(f'>{len(ctx)//4}I', ctx[:len(ctx)//4*4]))
        print(f'    ctx @ {max(0,h-32):#09x}: {ws}')