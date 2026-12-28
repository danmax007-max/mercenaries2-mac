# Phase 6 Audit — Mercenaries 2 (Xbox 360) Shader / FPS / Boot Hooks

**Date:** 2026-12-27 · **Workspace:** `/tmp/m2_x360_prep/phase6_audit` (all artifacts here; source trees read-only)
**Inputs:** `/Volumes/tb2/mercenaries2-mac/extracted/shaders.bin` (864,832 B), `/Volumes/tb2/mercenaries2-mac/extracted/default.xex` (4,665,344 B), ReXGlue SDK v0.10.1 (`/Volumes/tb2/SWITCH 2/Magna Carta II/tools/rexglue-sdk`, read-only)

> **Note — PE regeneration:** the previously extracted `icon_work/default_xex_pe.bin` was lost with the `/tmp` wipe. It was regenerated here as `default_xex_pe.bin` (26.6 MB, 13 sections, 78 LZX blocks) from `default.xex` by replicating the SDK load path: XEX2 header parse → AES-128-CBC decrypt (zero IV, retail key) → per-block de-framing → LZX inflate (`extract_xex.cpp`, links SDK `libmspack.a` + `thirdparty/aes_128`). Verified: valid PE section table + expected Havok/Bink/Pangea(`Pg*`) strings. Raw XEX contains no plaintext — everything below runs against the regenerated image.

---

## Target 1 — Water & Smoke/Explosion Shader Pre-Audit

### 1.1 `shaders.bin` container format (fully decoded)

- **Index** at `0x0..0xAE0`: 344 entries × 8 B — `(u32 BE record_offset, u32 BE hash)` + trailing sentinel (`0x0D3010, 0`). Entry 0 is a sentinel (`0x15A`); records start at `0xAE0`.
- **Record layout** (344 records, span `0xAE0..0xD3240`):
  | Offset | Field |
  |---|---|
  | `+0x00..0x27` | 40 B header (sizes/offsets/hash) |
  | `+0x28` | `u32 BE` source-path length |
  | `+0x2C` | source path, e.g. `d:\projects\ReleaseLine\Mercs2\Pangea\Shaders\Xbox 360\PgWaterVP.updb` |
  | ~`+0x70..` | parameter/sampler name table (nul-terminated: `Waves`, `depthMap`, `viewport`, …) |
  | after names | stage tag `vs_3_0` / `ps_3_0`, compiler version `2.0.6995.0` |
  | then | program descriptor + constant region |
  | then | **compiled code blob** (XTL/SSM-compiled Xenos shader code) |
  | end | trailer: `4E 4A 00 00` sentinel + 8 B hash |
- Source paths are Pangea `.updb` shader-DB entries; the `2.0.6995.0` tag is the Xenon XAPI shader-compiler version. The game's own `.rdata` embeds the XTL ucode-compiler tables (`e:\xenon\mar08\core\private\xtl\graphics\ucode\ssm\...`, opcode names `EXEC/ADD_V/FETCHTEXTUREMAP/FETCHVERTEX/...` at file `0xB70210+`), confirming the blobs are XTL-compiled Xenos microcode.

### 1.2 Shader inventory — water / effects families (344 shaders total)

**Water family (17):** `PgWaterFP`, `PgWaterVP`, `PgWaterVPOcc`, `PgWaterHeightMapFP/VP`, `PgWaterWakeFP/VP`, `PgUnderwaterFP`, `PgMeshRefractVP{,NoTangent,Morph,MorphNoTangent}`, `PgSkinRefractVP{,NoTangent,Morph,MorphNoTangent}`, `PgDiffRefract{FP,NormFP}{,_pl,_sl,_pl_sl}` (8), `PgShimmerFP`, plus `PgRainFP/VP` (weather).

**Smoke/explosion/particle/fire:** **no shaders carry these names.** The effect family is the generic `PgFX*` set — smoke/explosion/fire particles render through these plus `PgRibbonVP` (trails), `PgBillboardTree*` (quad billboards), `PgHDRFlareFP`, `PgCloudGenFP1/PgCloudRenderFP1/2`, `PgBlobShadow*`.

Code-blob locations (record @ file offset; blob = version-tag end → `4E4A0000` trailer):

| Shader | Record @ | Size | Stage | Code blob (rel. → size) | Textures/params in metadata |
|---|---|---|---|---|---|
| `PgWaterVP` | `0xD09E0` | `0x1510` | vs | `0x499 → ~4195 B` | **`Waves`, `WakeMap`**, SubDivParams, HeightScalingParams, worldShadowProj |
| `PgWaterVPOcc` | `0xD1EF0` | `0xC40` | vs | `0x2DF → ~2395 B` | **`Waves`**, WakeMap, shadow params |
| `PgWaterFP` | `0xCF6A0` | `0xF70` | ps | `0x48A → ~2766 B` | `Waves`, `DepthMap`, `DepthColorMap`, ReflectionMap, RefractionMap, FoamMap, WakeFoamMaskMap, WakeNormalMap, globalDirLightShadowMap, shadowSlices |
| `PgWaterHeightMapFP` | `0xD0610` | `0x230` | ps | `0x125 → 255 B` | `HeightMap`, `ClipMap` (note: debug leftover string `WHooWooH` at +0x85) |
| `PgWaterWakeFP/VP` | `0xD2B30`/`0xD2E60` | `0x330`/`0x1B0` | ps/vs | 531/199 B | WakeProfileMap / WakeWorldUV |
| `PgUnderwaterFP` | `0xCEE90` | `0x6E0` | ps | `0x2E9 → 999 B` | RefractionMap, WakeNormalMap, shadowSlices, globalDirLightShadowMap |
| `PgFXFP` | `0x97190` | `0x2A0` | ps | `0x142 → 334 B` | **`depthMap`** (soft-particle depth sample), diffuseMap, projectParams |
| `PgFXFPR` | `0x97430` | `0x220` | ps | 235 B | diffuseMap, maskMap |
| `PgFXVP`/`VPR` | `0x97650`/`0x97E10` | `0x7C0`/`0x3D0` | vs | 1151/583 B | atmosphere/lighting only, no textures |
| `PgBillboardTreeVP` | `0x3370` | `0x9E0` | vs | 1567 B | vCornerPosOffset, vCornerTexCoords, vTexturePageInfo (quad billboards) |
| `PgTerrainMeshVP` | `0xCB950` | `0x860` | vs | 1151 B | **FadeDistances** (LOD/draw-distance), PositionOffset |
| `PgSkyFP` | `0xBE4B0` | `0x270` | ps | 290 B | `depthMap` |
| `PgMeshRefractVP*`/`PgSkinRefractVP*` | see §1.1 | — | vs | 279–1415 B | no VS textures (UVMatrix/BoneMatrixArray) |

### 1.3 Xenos-feature risk checklist (metadata-level; instruction-level disassembly = follow-up)

| Feature | Found? | Evidence / risk |
|---|---|---|
| **VS texture fetch (`tfetch`)** | **YES — top risk** | `PgWaterVP`/`PgWaterVPOcc` list `Waves` + `WakeMap` in the *vertex* stage → wave-displacement sampling requires `tex2Dlod`-style VS fetches. The game's embedded XTL strings confirm the pattern: *"cannot use tex2D intrinsic in a vertex shader. Use tex2Dlod instead."* This is the classic MoltenVK/Xenia-translator breakage point. |
| **Depth-buffer sampling** | YES (FP) | `PgFXFP`+`PgSkyFP` sample `depthMap` (soft particles); `PgWaterFP` samples `DepthMap`/`DepthColorMap`. FP-side, well-supported, but depth-format translation must match. |
| **Shadow-map sampling** | YES | `PgWaterFP`/`PgUnderwaterFP`: `globalDirLightShadowMap`, `shadowSlices`, `worldShadowProj` (shadow array/slices) — also `worldShadowProj` in water VS. |
| **memexport** | not visible in metadata | No memexport-specific names; would only show at instruction level. |
| **Point sprites / GS emulation** | NO | Billboards are quad-based (`vCornerPosOffset`/`vCornerTexCoords`), not point sprites. No geometry-shader usage visible. |
| **Dynamic register indexing** | undetermined | Needs blob disassembly. Xenos `aL`-relative addressing exists in the ISA (`AddressingMode::kRelative`); usage unknown. |
| Other notable | — | `PgWaterVP` has `SubDivParams` (Corner0/DeltaU/DeltaV1/DeltaV2/DeltaUV) + `HeightScalingParams` → GPU-driven subdivision/displacement in VS; water VS also does atmospheric scattering + ambient cube. |

### 1.4 ReXGlue v0.10.1 handling of these features

- **Fetch translation (incl. VS):** `src/graphics/pipeline/shader/spirv_translator_fetch.cpp` — full texture-fetch translation incl. explicit-LOD/VS fetch paths (`:946` "LOD … applicable to … vertex shaders"); unknown fetch ops → `EmitTranslationError("Unknown texture fetch operation")` (`:531`). DXBC path: `dxbc_translator_fetch.cpp`.
- **memexport:** `dxbc_translator_memexport.cpp` (+ address sanity checks); `render_target/cache.cpp` skips memexport-only draws.
- **Point sprites:** expanded in `spirv_translator.cpp` (`:1783`, `:2638–2706`); `primitive_processor.cpp` tracks `point_sprites_supported_without_vs_expansion`.
- **Depth:** texture cache handles depth formats (`kTexture3DMaxDepthLog2`, stack depth); translator `DepthStencilMode` per-pixel.
- **Dynamic indexing:** `ucode.h` `AddressingMode::kRelative` (aL-based); interpreter + SPIR-V translator implement aL semantics (`spirv_translator.cpp:1354+`).
- **Working tree caveat:** the SDK checkout is v0.10.1 **plus an uncommitted 57-file patch set (+5303/−920)**: SPIR-V translator `kVersion` 12→14, Early-Z/`alpha_to_mask_enable` change, texture-cache content-hash watching, interpreter loop-stack off-by-one fix, `ShutdownShaderStorage`, MoltenVK submodule bump. Treat "v0.10.1 behavior" claims against this tree accordingly.

---

## Target 2 — 30 vs 60 FPS & Timestep Audit

Method: big-endian IEEE-754 scans over the regenerated PE (`struct.pack('>f', …)`), section-mapped addresses (`VA = 0x82000000 + file_off` for all sections), plus BE pointer-table xref scans and PPC `lis/ori` scans.

### 2.1 Float findings

| Constant | BE bytes | Hits | Where |
|---|---|---|---|
| `1/30.0f` | `3D 08 88 89` | **21** | 11 byte-identical `.rdata` records (see 2.2) + scattered |
| `1/60.0f` | `3C 88 88 89` | **3** | `0x82051984`, `0x820EB668`, `0x82B7D8C0` |
| `30.0f` | `41 F0 00 00` | 23 | incl. `.data` const table `0x82B7D854/880/8B4` |
| `60.0f` | `42 70 00 00` | 2 | `.data` const table `0x82B7D884`, `0x82051A28` |
| `1/50.0f` | `3C A3 D7 0A` | 21 | paired +0x2C after each `1/30` (PAL refresh pair) |
| `33.333f`/`16.667f` | `42 05 55 55`/`41 85 55 55` | **0** | game stores seconds, not ms/frame |

**Key sites:**
- **Havok world-config block @ `0x82051980..0x820519C0`** — `1/60.0f @ 0x82051984`, adjacent to strings `inactiveIslands`, `.\World\hkpWorld.cpp`, `Havok libs built with version`; contains `9.81` gravity `@ 0x820519AC`, `1/50`, damping `0.08/0.017/0.3/0.025`. This is serialized Havok world setup → **`0x82051984` is the Havok sim timestep (already 1/60)**.
- **`.rdata` physics-property records (11 identical copies)** — e.g. record @ file `0x15140` (VA `0x82015140`): `-9.8` gravity `+0x4`, **`1/30.0f @ 0x82015160`**, `1/50 @ 0x8201518C`, internal `.rdata` pointers. Copies at file `0x15160, 0x1A510, 0x1C720, 0x20C5C, 0x25ECC, 0x28C3C, 0x2C2F0, 0x2F638, …` (21 total `1/30` hits; 11 share an identical 0x60-byte window). These are per-entity/per-level serialized physics blocks carrying a **30 Hz timestep field** (and its PAL `1/50` pair).
- **`.data` constants table @ `0x82B7D880`** — `30, 60, 120, 1` then `2, 15, 25, 0.3`, `0.1, 30`, and `1/60 @ 0x82B7D8C0`, `2π`, `π/180`. General constants blob; no direct pointer xrefs (accessed via base+offset).

### 2.2 String / xref findings

| String | VA | Xrefs |
|---|---|---|
| `timestep` | `0x8201E6BC` | 5 serialization-member tables in `.data` (e.g. `0x82A808F8`) — serialized asset member |
| `motionTimestep` | `0x8203D280` | 7 member tables (`0x82AE8130` …) |
| `synchronizeFrameAndPhysicsTime` | `0x8203121C` | 6 tables (`0x82ACC088` …) — **Havok serialization member; engine syncs physics time ↔ frame time** |
| `MtTimestep taken (ms)` | `0x820C796C` | profiling string |
| `Adaptive Framerate` / `Variable Framerate` / `Hybrid Framerate` | `0x820D2570/84/98` | no direct ptr xref (likely string-pool offset table — follow-up) |
| ` [framerate] ` / ` F8 "Toggle FPS" ` | `0x820CDD47` / `0x820CFC4F` | debug-overlay strings |
| `PresentInterval` / `D3DPRESENT*` | — | **absent** (XDK uses `X_D3DPRESENT_INTERVAL_*` enums, no strings) |

Havok version strings `3.0.0 … 5.5.0` + `Havok libs built with version` → Havok 4.x/5.x era PC/360 runtime.

### 2.3 Verdict & patch candidates

**Mercenaries 2 targets 30 FPS on 360** — evidence: 30 Hz physics-timestep fields in 11 serialized physics records, the `30/60/120` constants table, and framerate-mode strings (`Adaptive/Variable/Hybrid`). The Havok *world* timestep is already `1/60 @ 0x82051984`; the `1/30` fields are per-record physics properties (likely vehicle/character/substep rates).

Clean-unlock candidates (safest → riskiest):
1. **Frame limiter / present path** — no string hook exists; the limiter is code-only. The `Adaptive/Variable/Hybrid Framerate` strings + `F8 Toggle FPS` imply a debug framerate controller; locating its cvar registration (same table pattern as `PlayIntroMovies`, §3.1) is the follow-up that yields a true 60 FPS unlock without touching physics.
2. **`.rdata` `1/30` fields** (`0x82015160` + 10 identical copies, `1/50` at +0x2C each): patching to `1/60` would double those physics rates — **only safe if the engine substeps or the field is a render-side rate; otherwise double-speed physics**.
3. **Havok `1/60 @ 0x82051984`**: leave as-is (already 60 Hz). `synchronizeFrameAndPhysicsTime` (`0x8203121C`) suggests the engine compensates frame↔physics time, so a render-side 60 FPS patch (option 1) should NOT double physics — but verify with the sync member before shipping.

**Double-speed Havok risk: MODERATE** — the 11× `1/30` records are the danger zone; the world timestep is already 1/60 and a frame-sync member exists.

---

## Target 3 — Fast-Boot & Graphics Tuning Hooks

### 3.1 Intro Bink videos / logo skip

- **`PlayIntroMovies` cvar @ `0x820D8668`** — registered in a `(name_ptr, handler_ptr)` table at file `0xB8628` (VA `0x820B8628`, `.rdata`); **handler @ `0x82345AC8`** (`.text`). Default-value string ` PlayIntroMovies    1 ` @ `0x820CE23F` (default = 1/enabled; the `1` byte is at **VA `0x820CE252`** / file `0xCE252`). Neighboring table entries: `0x820D86AC→0x82345330`, `0x820D869C→0x82345378`, `0x820D868C→0x823453C0`, `0x820D8678→0x82345438`, … (sibling cvars).
  → **Fast-boot hook:** flip the default byte `1`→`0` at VA `0x820CE252`, or NOP/early-return the handler at `0x82345AC8`.
- **`%s\%s.bik` @ `0x820EFFEC`** — Bink path format string (no direct xref; paths built via tables). No literal `EA.bik`/`Pandemic.bik` in the XEX — video filenames live in game data (WADs/scripts, out of scope).
- Bink support confirmed linked: `BINK`/`BINKDATA`/`BINKBSS`/`.XBMOVIE` sections + `bkfilenotfounderror`, `bink_waitfordone`, `bink_close`, GFx `mxmovie*` strings. `PANDEMIC STUDIOS` @ `0x838C0F07` sits in the embedded-resource region (§3.3).

### 3.2 Render / LOD / fog / quality strings worth tuning

| Item | VA | Notes |
|---|---|---|
| `shadowQuality` | `0x82061488` | settings enum table @ `.data 0x82B4CFD0`: `(ptr, id)` pairs ids `0x52..0x58`; shadowQuality = **id 0x56** |
| `LODBias` | `0x8207D444` | settings table @ `.data 0x82B6029C`; LODBias = **id 0x010A** |
| `oFog` | `0x8207A4EC` | `.rdata` enum table @ `0x8207CA94` (value −5 context) |
| FOG state names | `.rdata 0xB71xxx` | `FOGEND/FOGCOLORA-B-G-R/FOGSCALE/FOGBIAS/FOGDENSITY/FOGSTART` (XTL state compiler) |
| `UseRegisterLOD` / `UseComputedLOD` / `setTexLOD` / `getCompTexLOD*` | `.rdata` | LOD control intrinsics |
| `AnisoFilter` | `.rdata 0xB70F98` | aniso state |
| `FadeDistances` | (PgTerrainMeshVP metadata) | terrain LOD/draw-distance params |
| `PgConfig` asset type | `0x82B7C9xx` region | Pangea config asset — likely the tuning-key store |
| `WaterHeightMap` asset type | same region | water heightmap asset binding |
| Pangea asset types | `0x82B7C8CC..0x82B7CB00` | `PgAnimationTable, PgConfig, PgHavokData, PgModel, PgTexture, PgScrub, PgScaleform, PgFoliage, PgBlock, VFX Texture Dictionary, String Database, SoundBank, WaveBank, …` |

### 3.3 Embedded resource region (bonus)

File `0xEDE400..0x1960000` (~10.7 MB) lies **past the last PE section** (`.reloc` end): achievement/localization text in EN/FR/DE/IT/ES (`0x18C0000+`), gamerpic strings, embedded **PNG images** (`cHRM`/`IDAT` chunks, `0x18CA000+`), and high-entropy (≈7.9) compressed blobs (`0x1900000+`). Relevant if boot-time UI/achievements are ever touched; not needed for the three targets.

---

## Follow-ups

1. **Instruction-level ucode disassembly** of `PgWaterVP/VPOcc` code blobs (record `0xD09E0`/`0xD1EF0`, blob ≈4.2 KB/2.4 KB) to confirm `tfetch`-in-VS opcodes and scan all water/FX blobs for memexport + dynamic (aL-relative) indexing. Needs the Pangea/XTL loader semantics or a ucode decoder hooked to the SDK's `translator_disasm`.
2. **Frame-limiter function location**: walk the cvar-registration table pattern from §3.1 (table @ `0x820B8628`) to find the framerate cvars behind `Adaptive/Variable/Hybrid Framerate` — the true 60 FPS unlock patch site.
3. **String-pool offset tables**: `Adaptive Framerate` et al. have no BE-pointer xrefs — likely referenced via `(base, u16 offset)`; decode the pool table to close the loop.
4. Decide whether the 11× `1/30` `.rdata` records are render-side or physics-side (read the consuming serialization member tables at `0x82A808F8` etc.) before any timestep patch.

## Artifacts in workspace

`extract_xex.cpp` (+`aes128.o`, `extract_xex`) — XEX2→PE extractor · `default_xex_pe.bin` — regenerated PE · `audit_pe.py`/`audit_pe2.py`/`audit_pe3.py` — float/string/region scans · `audit_xref.py`/`audit_xref2.py` — PPC lis-ori + BE pointer xrefs · results: `pe_scan_results.txt`, `pe_scan2_results.txt`, `pe_scan3_results.txt`, `xref_results.txt`, `xref2_results.txt` · this report.

> ⚠️ `/tmp` is wiped on reboot — copy `AUDIT.md` (and `default_xex_pe.bin` if still needed) to persistent storage before restarting the Mac.