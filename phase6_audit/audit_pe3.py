#!/usr/bin/env python3
"""Phase 6 audit — part 3: shader record metadata (samplers per stage), 1/60 contexts, GAP region."""
import re, struct, math, collections

# ---------- A. shaders.bin record metadata ----------
sd = open('/Volumes/tb2/mercenaries2-mac/extracted/shaders.bin', 'rb').read()

# rebuild record list (same parse as before)
ents = []
o = 0
while o + 8 <= 0xe00:
    a, b = struct.unpack('>II', sd[o:o+8])
    ents.append((o, a, b))
    o += 8
recs = []
for io, a, b in ents:
    if a >= 0xae0 and a + 0x30 <= len(sd):
        ln = struct.unpack('>I', sd[a+0x28:a+0x2c])[0]
        if 3 < ln < 300 and a + 0x2c + ln <= len(sd):
            s = sd[a+0x2c:a+0x2c+ln]
            if all(32 <= c < 127 for c in s):
                recs.append((a, s.decode()))
recs.sort()
# record end = next record start
recmap = {}
for i, (a, name) in enumerate(recs):
    end = recs[i+1][0] if i+1 < len(recs) else len(sd)
    recmap[name.split('\\')[-1]] = (a, end)

def record_strings(a, end):
    """pull all nul-terminated ascii strings inside record"""
    out = []
    blob = sd[a:end]
    for m in re.finditer(rb'[ -~]{3,}\x00', blob):
        out.append((a + m.start(), m.group()[:-1].decode()))
    return out

TARGETS = ['PgWaterFP.updb', 'PgWaterVP.updb', 'PgWaterVPOcc.updb', 'PgWaterHeightMapFP.updb',
           'PgWaterHeightMapVP.updb', 'PgWaterWakeFP.updb', 'PgWaterWakeVP.updb',
           'PgUnderwaterFP.updb', 'PgMeshRefractVP.updb', 'PgSkinRefractVP.updb',
           'PgFXFP.updb', 'PgFXVP.updb', 'PgFXFPR.updb', 'PgFXVPR.updb',
           'PgRainVP.updb', 'PgRibbonVP.updb', 'PgBillboardTreeVP.updb',
           'PgMeshShadowVPTex.updb', 'PgMeshVPTex.updb' if 'PgMeshVPTex.updb' in recmap else 'PgMeshVP.updb',
           'PgScrubVPShear.updb', 'PgTerrainMeshVP.updb', 'PgSkyVP.updb', 'PgMoonVP.updb']
print('===== shader record metadata (stage tag + string tables) =====')
for t in TARGETS:
    if t not in recmap:
        print(f'\n-- {t}: NOT FOUND'); continue
    a, end = recmap[t]
    ss = record_strings(a, end)
    print(f'\n-- {t}  rec@{a:#x} size={end-a:#x}')
    for off, s in ss:
        print(f'     {off-a:#06x}: {s[:70]!r}')

# ---------- C. 1/60 contexts in PE ----------
print('\n===== PE: context around 1/60.0f and 1/30.0f .rdata hits =====')
d = open('/tmp/m2_x360_prep/phase6_audit/default_xex_pe.bin', 'rb').read()
def dump_floats(start, end, label):
    print(f'-- {label} [{start:#x}..{end:#x}]')
    for o in range(start, end, 16):
        row = d[o:o+16]
        if len(row) < 16: break
        floats = struct.unpack('>4f', row)
        ws = ' '.join(f'{w:08x}' for w in struct.unpack('>4I', row))
        fs = ' '.join(f'{f:11.6g}' if (f == f and abs(f) < 1e8) else '    -    ' for f in floats)
        print(f'  {o:09x}: {ws} |{fs}|')
dump_floats(0x51960, 0x519c0, 'around 1/60 @0x51984 (+1/50 @0x51998)')
dump_floats(0xeb640, 0xeb6a0, 'around 1/60 @0xeb668')
dump_floats(0x51970, 0x519b0, 'tight around 0x51984')
# strings near 0x51984 and 0xeb668
for lo, hi, lbl in [(0x51800, 0x51b00, 'strings near 0x51984'), (0xeb500, 0xeb800, 'strings near 0xeb668')]:
    print(f'-- {lbl}:')
    for m in re.finditer(rb'[ -~]{4,}', d[lo:hi]):
        print(f'   {lo+m.start():#09x}: {m.group()[:80]!r}')

# verify the 21x 1/30 records: compare 0x80-byte windows at each hit
print('\n-- 1/30.0f record identity check (0x60 bytes before each hit) --')
hits30 = [m.start() for m in re.finditer(re.escape(struct.pack('>I', 0x3D088889)), d)]
base = d[hits30[0]-0x20:hits30[0]+0x40]
same = sum(1 for h in hits30 if d[h-0x20:h+0x40] == base)
print(f'   {same}/{len(hits30)} hits share identical 0x60-byte window')
# record spacing
diffs = [hits30[i+1]-hits30[i] for i in range(len(hits30)-1)]
print('   spacings:', [hex(x) for x in diffs])

# ---------- E. GAP region after .reloc ----------
print('\n===== GAP region 0xede400..0x1960000 =====')
gap = d[0xede400:]
print('size', hex(len(gap)))
nz = sum(1 for i in range(0, len(gap), 4096) if any(gap[i:i+4096]))
print('nonzero 4K blocks (sampled):', nz, 'of', len(gap)//4096)
# entropy of first/last chunks
def ent(b):
    c = collections.Counter(b); n = len(b)
    return -sum(v/n*math.log2(v/n) for v in c.values()) if n else 0
for off in [0xede400, 0xf00000, 0x1000000, 0x1500000, 0x1800000, 0x18c0000, 0x1900000, 0x1950000]:
    chunk = d[off:off+4096]
    print(f'   {off:#09x}: entropy={ent(chunk):.2f} first16={chunk[:16].hex()}')
# strings in the 0x18b0000-0x18d0000 zone (where PANDEMIC STUDIOS was)
print('-- strings 0x18b0000..0x18e0000 --')
for m in re.finditer(rb'[ -~]{5,}', d[0x18b0000:0x18e0000]):
    print(f'   {0x18b0000+m.start():#09x}: {m.group()[:80]!r}')