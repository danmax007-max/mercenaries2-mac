#!/usr/bin/env python3
"""Phase 6 audit — part 4: PPC xref scan (lis/ori address materialization) for key VAs."""
import struct

d = open('/tmp/m2_x360_prep/phase6_audit/default_xex_pe.bin', 'rb').read()
BASE = 0x82000000
# .text raw
T_OFF, T_SIZE = 0x0149000, 0x8ede00
text = d[T_OFF:T_OFF+T_SIZE]
words = struct.unpack(f'>{T_SIZE//4}I', text)

# pass 1: collect all 'lis rA, IMM' instructions: (word_index, reg, imm)
lis_map = {}  # imm -> list of (idx, reg)
for i, w in enumerate(words):
    if (w & 0xFC000000) == 0x3C000000:  # lis
        reg = (w >> 21) & 0x1F
        imm = w & 0xFFFF
        lis_map.setdefault(imm, []).append((i, reg))

def find_xrefs(va, label, window=12):
    hi = (va >> 16) & 0xFFFF
    lo = va & 0xFFFF
    results = []
    for idx, reg in lis_map.get(hi, []):
        # scan forward for ori/addi rR, rReg, lo  (same reg)
        for j in range(idx+1, min(idx+window, len(words))):
            w = words[j]
            if (w & 0xFC000000) == 0x60000000 or (w & 0xFC000000) == 0x38000000:  # ori / addi
                r_dst = (w >> 21) & 0x1F
                r_src = (w >> 16) & 0x1F
                imm = w & 0xFFFF
                # sign-extend lo for addi
                simm = imm - 0x10000 if imm & 0x8000 else imm
                if r_dst == reg and r_src == reg and (imm == lo or (w & 0xFC000000) == 0x38000000 and simm == (lo - 0x10000 if lo & 0x8000 else lo)):
                    code_off = T_OFF + idx*4
                    results.append((BASE + code_off, T_OFF + j*4))
                    break
    print(f'{label}  VA {va:#010x}: {len(results)} xref(s)')
    for va_code, off_or in results[:12]:
        print(f'    code VA {va_code:#010x} (file {off_or:#x})')
    if len(results) > 12:
        print(f'    ... +{len(results)-12} more')
    return results

targets = [
    (0x820d2570, '"Adaptive Framerate" str'),
    (0x820d2584, '"Variable Framerate" str'),
    (0x820d2598, '"Hybrid Framerate" str'),
    (0x820cfc4f, '" F8 Toggle FPS" str'),
    (0x820cdd47, '" [framerate] " str'),
    (0x820d8668, '"PlayIntroMovies" str'),
    (0x820ce23e, '" PlayIntroMovies 1 " cvar str'),
    (0x820effec, '"%s\\%s.bik" str'),
    (0x8201e6bc, '"timestep" str'),
    (0x8203d280, '"motionTimestep" str'),
    (0x820c796c, '"MtTimestep taken (ms)" str'),
    (0x8203121c, '"synchronizeFrameAndPhysicsTime" str'),
    (0x82061488, '"shadowQuality" str'),
    (0x8207d444, '"LODBias" str'),
    (0x8207a4ec, '"oFog" str'),
    (0x82051984, '1/60.0f Havok-block float'),
    (0x82015160, '1/30.0f rdata record #1'),
    (0x82b7d880, '.data 30/60/120 table'),
    (0x82b7d8c0, '.data 1/60 const table'),
    (0x820519ac, '9.81 gravity float'),
]
for va, label in targets:
    find_xrefs(va, label)

# Also: find code referencing the .data 30/60/120 area generally — scan for lis of 0x82b7 / 0x82b8 hi values
print('\n-- lis imm distribution for .data high halves (0x82b5..0x82b9) --')
from collections import Counter
c = Counter()
for imm, lst in lis_map.items():
    if 0xb500 <= imm <= 0xb900:
        c[imm] += len(lst)
for imm in sorted(c):
    print(f'   lis 0x{imm:04x}: {c[imm]} uses (VA hi {0x82000000 | (imm<<16):#x})')