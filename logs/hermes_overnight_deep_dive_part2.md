# Mercenaries 2 — Overnight Deep-Dive Audit, Part 2

**Target:** `/Volumes/tb2/mercenaries2-mac` · XEX `45410828` · ReXGlue static recomp · macOS ARM64 / MoltenVK
**Builds on:** `logs/hermes_60fps_overnight_report.md` (Part 1) · `phase6_audit/AUDIT.md`
**Mode:** strictly read-only. No source, SDK, cache, or `Mercenaries 2.app` file was edited, built, repackaged, or modified. The only file written is this report. Scratch analysis lived in `~/.hermes/cache/scratch/m2_part2/`.
**Evidence base:** `phase6_audit/default_xex_pe.bin` (26.6 MB, 13 sections, `VA = 0x82000000 + file_off`), `recomp_build/generated/default/*.cpp` (decompiled), `thirdparty/rexglue-sdk/src/**`, `logs/dumped_shaders/`, `logs/mercenaries2_0*.log`.
**Convention:** every claim carries a `file:line` or `VA` citation. Anything not statically confirmable is marked **VERIFY-RUNTIME**. No guessed addresses.

---

## 1. Executive Summary & Tomorrow's Priority Order

The 30 FPS lock is **guest-side**, exactly as Part 1 concluded, and Part 2 now pins its *source*: the Pandemic **Zero Engine** frame controller reads a pacing target from the embedded config preset `[framerate] Preset "Loose Hybrid 30"` (`0x820CE355`). The lock is **not** a hardcoded C++ literal in any decompiled function — init writes `0`, and the only runtime writer is the virtual `SetFramePacing` (`sub_82571890`), which is fed by the config/preset system. **There is no 60 FPS preset**; reaching 60 FPS requires either raising the emulated vblank rate (zero-patch) or forcing the pacing target to `1` (binary patch).

Physics is **protected**: the engine exposes a `synchronizeFrameAndPhysicsTime` CVAR (6 registration records), Havok steps at a fixed **1/60 s** (`0x82051984`), and the ~14 serialized `1/30 s` records are subsystem *update-rate* config, not per-frame integrators. A measured-clock A/B is still required before shipping (gate below).

The Run-31 loading crash is a **NULL deref inside a string-hash table lookup** (`sub_828C7E50`), immediately preceded by a failed `UPDATE:\` device probe — a clean guard is warranted and is **not** a 60 FPS physics dependency.

The two visual quirks trace to a **real SPIR-V-vs-DXBC discrepancy** in fetch-constant word usage (gradient-exponent bias: DXBC reads word 3, SPIR-V claims word 4 and defers applying it) — a sibling-class bug worth fixing — but the horizon/windshield glare is *probably* intentional Xbox-360 HDR bloom and needs shader ucode inspection to confirm.

### Priority order for Antigravity (single-shot, tomorrow)

| # | Item | Workstream | Risk | Why first |
|---|------|-----------|------|-----------|
| 1 | **60 FPS A/B: set SDK CVAR `video_mode_refresh_rate = 120`** (zero guest patch), then run the §2.4 physics-safety gate | WS1 | Low | Headline feature; no binary change; reversible |
| 2 | If A/B shows tearing/adaptive weirdness: **binary patch — force pacing target `1`** at `SetFramePacing` (§2.3) | WS1 | Med | Clean fallback, single site |
| 3 | **Crash guard** for `sub_828C7E50` NULL table/key + graceful `UPDATE:\` skip (§4.3) | WS4 | Low | Prevents loading crashes independent of FPS |
| 4 | **Encoder: enable Vulkan dynamic rendering** (`vulkan_dynamic_rendering`) + de-dupe EDRAM resolve (§3.1) | WS2 | Low–Med | Needed so 60 FPS stays < 8 ms CPU |
| 5 | **SPIR-V gradient-exponent-bias fix** (read word 3, match DXBC) (§3.4) | WS3 | Med | Real correctness bug; affects textured LOD/blur |
| 6 | QoL config tuning (intro skip, draw distance, debug keys) (§5) | WS5 | Low | Config-level, no code |

---

## 2. Workstream 1 — Exact 60 FPS + 1× Speed Patch Spec

### 2.1 The frame controller object & pacing fields (CONFIRMED)

`sub_8256F800` (`recomp_build/generated/default/mercenaries2_recomp.30.cpp:16758`) is the frame-controller constructor. It builds the static object and initializes the pacing fields:

- `lis r30,-31898` → `r30 = 0x83660000`; `addi r31,r30,-1664` → **`r31 = 0x8365F980`** = the frame-controller object (`.30.cpp:16770-16773`).
- `stw r11,-1664(r30)` writes the **vtable `[obj+0] = 0x820F8A80`** (`.rdata`, inside method TABLE B `0x820F8A40–0x820F8C20`) (`.30.cpp:16793-16794`).
- `bl sub_8256D1B0` with `r3 = r31` initializes pacing (`.30.cpp:16776-16778`).
- `stw r10,11560(r31)` (r10=0) clears the **scene pointer** `[obj+11560]` (`.30.cpp:16795-16796`) — the same field the frame function gates work on.

**Pacing field map (object `0x8365F980`):**

| Offset | Hex | Field | Writer | Reader |
|--------|-----|-------|--------|--------|
| `+11528` | `0x2D08` | **pacing target** (vblank waits/frame) | `SetFramePacing` `sub_82571890`; init `sub_8256D1B0` (=0) | frame fn `sub_82566EF8` |
| `+11532` | `0x2D0C` | pacing flag byte | `SetFramePacing` | frame fn `sub_82566EF8` |
| `+11544` | `0x2D18` | dirty bits (bit0 = "pacing changed") | `SetFramePacing` (OR 1) | `sub_825748C0`-style consumer |
| `+11560` | `0x2D28` | scene pointer (work gate) | `sub_8256F800` (=0), scene load | frame fn `sub_82566EF8` |

> This closes Part 1's open item: **`0x8365F980` is confirmed as the pacing object** the frame function reads `[obj+11528]` from — it is the frame controller built by `sub_8256F800` with vtable `0x820F8A80`.

### 2.2 Where the literal `2` / `1` / `0` comes from (CONFIRMED statically)

- **`0`** — `sub_8256D1B0` (`mercenaries2_recomp.139.cpp:17142`) initializes `[obj+11528]=0`, `[obj+11532]=0`. Called once from `sub_8256F800`. This is the pre-config default, *not* the 30 FPS lock.
- **The runtime value (`2` = 30 FPS)** — the **only** runtime writer of `[obj+11528]` is the virtual method **`SetFramePacing` = `sub_82571890`** (`mercenaries2_recomp.82.cpp:17133`):
  ```
  lwz r11,11544(r3);  stw r4,11528(r3);  ori r10,r11,1;
  stb r5,11532(r3);   stw r10,11544(r3); blr
  ```
  → `target ← r4`, `flag ← r5`, set dirty bit0. `sub_82571890` is referenced **only** from the two `.rdata` Pangea-script-class method tables (frame-controller vtable `0x820F589C` / TABLE B), i.e. it is invoked through **script dispatch**, not a direct C++ call. The argument `r4` (the `2`) is supplied by the engine's **framerate config-apply** path.
- **Source of the preset:** the embedded Zero Engine config template (`.rdata`, `0x820CE200–0x820D05FA`) contains:
  ```
  [framerate]
  Preset "Loose Hybrid 30"
  # "Variable", "Basic VSYNC", "Fixed 20", "Fixed 30", "Strict Adaptive", "Loose Adaptive", "Loose Hybrid 30"
  ```
  (`0x820CE347` section header, `0x820CE355` the `Preset` key, `0x820CE370` the 7-preset comment.)
- **Preset registry:** `sub_82258780` (`mercenaries2_recomp.52.cpp:3897`, preset blocks at `:3939–4107`) registers the 7 presets (values `1..7`) into enum object **`0x835E7AC0`** (`lis -31906` → `0x835E0000`, `addi +31424`). Preset-name strings (offsets from `lis r,0x820D` = `0x820D0000`):

  | VA | String | Preset # |
  |----|--------|----------|
  | `0x820D2510` | Variable | 1 |
  | `0x820D2518` | Basic VSYNC | 2 |
  | `0x820D2528` | Fixed 20 | 3 |
  | `0x820D2534` | Fixed 30 | 4 |
  | `0x820D2540` | Strict Adaptive | 5 |
  | `0x820D2550` | Loose Adaptive | 6 |
  | `0x820D2560` | **Loose Hybrid 30** | 7 (default) |

  Mode strings: `Adaptive Framerate` `0x820D2570`, `Variable Framerate` `0x820D2584`, `Hybrid Framerate` `0x820D2598`.

**Conclusion:** the 30 FPS lock is **config-driven** (`Preset "Loose Hybrid 30"` → hybrid pacing capped at 30 FPS → target `2` at the 60 Hz emulated vblank). There is **no 60 FPS preset** in the enum. `sub_8256D1B0` does *not* set `2` (Part 1's suspicion resolved: it sets `0`).

### 2.3 The frame function & the float passed to `sub_825ACB98` (CONFIRMED)

- **Frame function `sub_82566EF8`** (`mercenaries2_recomp.91.cpp:16942`): dual-phase spin-wait on the **vblank counter `0x83134648`** against target `[obj+11528]`; the flag byte `[obj+11532]` gates a pre-work spin; the counter is reset to 0 each frame; the work block is gated on the scene pointer `[obj+11560]`. Frame rate = `vblank_rate / target`. At 60 Hz vblank, `target=2` ⇒ **30 FPS**. (Part 1 §1; counter `0x83134648` confirmed two ways.)
- **Vblank source:** counter `0x83134648` is incremented by `sub_82565F68` (`mercenaries2_recomp.66.cpp:17201`) from the guest vblank interrupt handler `sub_82599518` (`mercenaries2_recomp.9.cpp:17482`), registered via `VdSetGraphicsInterruptCallback(0x82599518, obj)` inside `sub_8259BCA8` (`mercenaries2_recomp.138.cpp:17558`). The emulated vblank rate is the SDK CVAR **`video_mode_refresh_rate`** (default `60.0`, `src/ui/window.cpp:64`).
- **The float:** the frame function loads `lfs f1,-20760(r11)` with `r11 = 0x820C0000` → **EA `0x820BAEE8`**, byte-read = **`1.0f`** (`0x3F800000`). It is passed to **`sub_825ACB98`** (`mercenaries2_recomp.108.cpp:18208`), which does `fmr f31,f1` (frame time-scale / weight = 1.0) and dispatches on `r4` bits.
  - **The brief's `0x820BBDA8` is stale** — byte-read returns `0xFFFFFFFF` filler, not a float. **Use `0x820BAEE8`.**

### 2.4 `synchronizeFrameAndPhysicsTime` & the physics timestep (CONFIRMED)

- **`0x8203121C` is a `.rdata` STRING, not code:** `"synchronizeFrameAndPhysicsTime\0\0"`. It is a **CVAR name**. Six CVAR registration records in `.data` reference it, each `{0x1000000, 0, 0, str_ptr, 0, 0, 0x1000000}`: `0x82AD4888`, `0x82ADA000`, `0x82ADF730`, `0x82AE4F20`, `0x82AEA710`, `0x82AF14A0`. ⇒ the engine has an explicit **frame↔physics-time synchronization CVAR** (this is the mechanism Part 1 hypothesized).
- **Havok world step = 1/60 s:** record `0x82051984` = `3C 88 88 89 ...` → `+0x00 = 0x3C888889 = 0.016667 (1/60)`. (Not 1/30.)
- **The `1/30` records:** there are **21** occurrences of `0x3D088889` (1/30) in `.rdata` — AUDIT.md's "11" undercounts. **~14 carry the `{1/30 @ +0x00, 1/50 @ +0x2C}` pattern** (subsystem update-rate config): `0x82015160, 0x8201A510, 0x8201C720, 0x82020C5C, 0x82025ECC, 0x82028C3C, 0x8202C2F0, 0x8202F638, 0x82047738, 0x82049384, 0x8204B138, 0x8204CF20, 0x8204ED70, 0x820AA258`. Record #1 (`0x82015160`) decodes to `[1/30, 0.6, 0.0, 0.0, 0.524, 0.698, 0.01, 0.0, 0.2, 10.0, 0.0, 1/50, 0.2, 0.0, 0.0, 0.0]` — i.e. an update-rate + tuning block, **not** a raw per-frame integrator constant.
- **`hkpWorld::stepDeltaTime` / `stepMultithreaded` strings are ABSENT** from this PE; only `hkpWorld` (`0x820234B0`) exists. The Havok step must be located structurally (the 1/60 record above is the anchor).

**Physics-safety verdict (static):** the simulation is **measured-clock / CVAR-synchronized**, not "fixed 1/30 per rendered frame". Havok steps at 1/60; the `1/30` records are config rates. This strongly suggests a clean 60 FPS unlock stays **1× speed**. **VERIFY-RUNTIME gate (mandatory before shipping):**

> After unlock, load Mission 1 and measure against wall clock using the built-in debug keys (`[keyboard] F8 Toggle FPS`, `F9 Physics Raycast`, config `0x820CFBA3+`): run a fixed-time mission timer / boat-velocity test for 60 s.
> - **1× (correct):** ship the unlock as-is.
> - **2× (double-speed):** the offending subsystem consumes a `1/30` record per frame; scale its timestep by 0.5 (or set `synchronizeFrameAndPhysicsTime` appropriately). The ~14 records in §2.4 are the candidate set.
> - **Stutter:** pacing/adaptive mismatch — fall back to the `video_mode_refresh_rate=120` + `target=2` combination rather than `target=1`.

### 2.5 Antigravity Patch Spec

**(a) Unlock 60 FPS**

- **Primary — zero guest patch (do this first):** set SDK CVAR **`video_mode_refresh_rate = 120`** (host-side, `src/ui/window.cpp:64`). With config `target=2`, the guest then waits for 2 vblanks at 120 Hz = **60 FPS**. No XEX/recomp change; fully reversible. Run the §2.4 gate.
- **Fallback — guest binary patch (force target `1`):** if the A/B shows adaptive/tearing artifacts, force the pacing target to `1` so a 60 Hz vblank yields 60 FPS. Single cleanest site = **`SetFramePacing` `sub_82571890` @ `0x82571890`** (`mercenaries2_recomp.82.cpp:17133`): make the target store write `1` instead of `r4` (inject `li r4,1` before `stw r4,11528(r3)`, or repoint the store to a register holding 1). Backup site: the frame function `sub_82566EF8` (`mercenaries2_recomp.91.cpp:16942`) — replace its target load `lwz rX,11528(rY)` with `li rX,1` (same 4-byte width). Keep `video_mode_refresh_rate=60` for this path.
  - **Do not** patch `sub_8256D1B0` (init) — its `0` is overwritten by `SetFramePacing` at config-apply time.

**(b) Fix any 2× / stutter subsystem** — none identified statically; the §2.4 gate decides. If 2× appears, halve the timestep of the consuming subsystem among the ~14 `1/30` records listed above; the `synchronizeFrameAndPhysicsTime` CVAR is the engine's own switch and should be left at its default unless the gate fails.

---

## 3. Workstream 2 — Ranked Encoder / CPU Frame-Time Optimizations

Part 1 measured Mission 1 @1920×1080 (3×): **~101–105 render encoders (~10.0 ms CPU), ~135 compute (~4.3 ms), ~71 blit (~0.25 ms), ~12–13 ms GPU**; guest-side CPU command encoding ~14–18 ms/frame, target **< 8 ms**. Part 2 confirms the SDK emission paths and ranks the fixes.

### 3.1 SDK emission paths (CONFIRMED)

`thirdparty/rexglue-sdk/src/graphics/vulkan/command_processor.cpp`:
- **Render-pass end:** `CmdVkEndRenderPass` `:3319-3325`, `CmdVkEndRendering` `:3327-3333`. Called from `SubmitBarriers` `:3093/:3102/:3128` and `SubmitBarriersAndEnterRenderTargetCacheRenderPass` `:3130/:3211`. ⇒ **render passes split on every barrier and render-target/framebuffer change** — the source of the ~100 passes.
- **Dynamic rendering path:** gated by CVAR **`vulkan_dynamic_rendering`** (`:3135/:3218`); when enabled + device-supported it uses `CmdVkBeginRendering` (Vulkan dynamic rendering) instead of legacy render-pass begin/end + framebuffer rebinds.
- **Compute dispatch:** `deferred_command_buffer.cpp:1424` `vkCmdDispatch` (EDRAM resolve / clear / load / texture-load / index-convert compute).
- **Copy / blit:** `deferred_command_buffer.cpp:1407` `vkCmdCopyImage` (staging transfers).
- **Resolve SPIR-V:** 24 `resolve_*_cs.h` kernels in `src/graphics/shaders/vulkan_spirv/` (mirrored in `d3d12_5_1/`) — the EDRAM resolve set.

> **Note:** `thirdparty/rexglue-sdk` is **not a git repository** — there is no commit history to mine; existing local optimizations live only in the working tree. No sibling SDK tree under `/Volumes/tb2/` was found to diff against.

### 3.2 Ranked optimization blueprint

| Rank | Optimization | File:Line | Diff sketch | Est. gain | Risk |
|------|--------------|-----------|-------------|-----------|------|
| 1 | **Enable Vulkan dynamic rendering** | `command_processor.cpp:3135/3218` (`vulkan_dynamic_rendering`) | Flip CVAR default true where device supports `dynamicRendering`; ensures `SubmitBarriers*` takes the `CmdVkBeginRendering` branch | −3…−5 ms CPU, fewer passes | **Low** (mature on MoltenVK) |
| 2 | **De-dupe EDRAM resolve/restore cycles** | `deferred_command_buffer.cpp:1424` dispatch; resolve kernels `vulkan_spirv/resolve_*_cs.h` | Track a dirty flag per render-target tile; skip resolve dispatch when the target is unchanged since last resolve | −2…−4 ms CPU | **Medium** (stale-resolve risk; validate against ocean resolve) |
| 3 | **Coalesce render-pass splits on state transitions** | `command_processor.cpp:3093/3102` (`SubmitBarriers`) | Merge adjacent barrier submissions that don't change the framebuffer; defer `EndRenderPass` until a real RT change | −1…−3 ms | **Medium** |
| 4 | **Cut small dynamic-texture reloads (Scaleform UI)** | texture cache / `texture_cache.cpp` | Cache-and-reuse small UI textures instead of re-uploading per frame; batch uploads | −1…−2 ms | **Medium** |
| 5 | **Descriptor-set / push-constant churn** | pipeline / descriptor allocation | Pool + reuse descriptor sets per pipeline; avoid per-draw rebuilds | −0.5…−1 ms | **Low–Med** |

### 3.3 Conflict guarantee

The existing local fixes — the **ocean/EDRAM resolve SPIR-V set** (`vulkan_spirv/resolve_*_cs.h`) and the **`fetch_constant_word_3`** fix in `spirv_translator_fetch.cpp` (verified present, §4) — are **shader-side** and **orthogonal** to ranks 1/3/5 (command-buffer structure) and rank 4 (texture upload). Rank 2 touches resolve *scheduling*, not resolve *shaders*; implement it behind the dirty-flag so the resolve SPIR-V bytes are untouched. **No rank conflicts with the 5-file ocean resolve + `fetch_constant_word_3` work.**

### 3.4 SPIR-V vs DXBC audit (Workstream 3 lives here — see §4)

*(The translator/shader audit is reported in §4 because it is the correctness sibling of the encoder work.)*

---

## 4. Workstream 3 — SPIR-V vs DXBC Audit + Horizon/Windshield Glare Verdict

### 4.1 The two known bugs — confirmed & contextualized

1. **`FMax(-1.0)` in resolve SPIR-V.** The same clamp pattern exists in the fetch translator: `spirv_translator_fetch.cpp:415-426` — `kZeroClampMinusOne` (signed repeating fraction) emits `GLSLstd450FMax(result, const_minus_1)` with the comment *"uses regular FMax, not NMax, because this number is known not to be NaN."* **Action:** verify the resolve-shader `FMax(-1.0)` does not clamp legitimate negative values (e.g. signed normals / HDR pre-tonemap); if the resolve path can carry true negatives, it needs `NMax`/NaN-aware handling.
2. **`fetch_constant_word_4` vs `word_3`.** **Confirmed discrepancy:**
   - **DXBC** (`dxbc_translator_fetch.cpp`): extracts **gradient exponent bias from word 3** — `RequestTextureFetchConstantWord(tfetch_index, 3)` with comment *"Extract gradient exponent biases from the fetch constant."*
   - **SPIR-V** (`spirv_translator_fetch.cpp:750-756`): comment claims word 4 holds *"LOD and gradient exponent bias, result exponent bias"*, and **defers applying the gradient exponent bias** (TODO `:1461-1464`: *"Apply the gradient exponent biases from the word 4 ... in the future when it's handled in getCompTexLOD somehow"*); it reads `result_exponent_bias` from **word 4**.
   - **Verdict:** if hardware stores the gradient-exponent bias in **word 3** (as DXBC assumes), the SPIR-V textured fetch has a **wrong/missing gradient bias** → incorrect LOD/mip selection → blur/sharpen artifacts on textured surfaces. **Fix:** make SPIR-V read the gradient-exponent bias from **word 3** to match DXBC (the `fetch_constant_word_3` load is already present — wire it into `getCompTexLOD`).

### 4.2 Other fetch-constant / clamp review (no new bugs found)

- Fetch-constant word layout (SPIR-V): word 0 = base/addr, word 1 = endianness, word 2 = size, word 3 = exponent adjustment, word 4 = LOD (bits 12:21) / stacked-filter / result-exp-bias, word 5 = dimensionality. `spirv_translator_fetch.cpp` loads words 2/4/5 per fetch and word 3 once — consistent with DXBC except the gradient-bias item in §4.1.2.
- `GLSLstd450FMax/FMin/NMin` elsewhere are **intentional**: `spirv_translator_rb.cpp` (depth dxy-abs `:375`, component min/max `:1026-1158`, `NMin :1182`), `spirv_translator_alu.cpp` (`NMin :1196/:1326`, vertex `FMax :2422`). No wrong word index / signedness found in these.

### 4.3 Horizon glare / windshield starburst verdict

- The translator-level formats (`k_2_10_10_10`, `k_16_16_16_16`, negative-RGB) are **handled correctly** in `spirv_translator_fetch.cpp` (explicit per-format branches `:189-434`); no NaN/negative-RGB bug found that would explain the glare.
- The **violet-white horizon spot** and **windshield/rails starburst** are **most likely intentional Xbox-360 HDR bloom/starburst** (the engine ships bloom/downscale/tonemap shaders), *or* a resolve/tonemap exposure issue — **not** a fetch-constant bug.
- **Required follow-up (scoped):** disassemble the binary ucode for `PgWaterFP` (`9AD799B034BB706F`) and the bloom/tonemap set (`CBEF6EAFC20A3B4A`, `2256E1B5B5E7ADF4`, `C0C293F06B8ED02E`, `7B16D32AEAA4A8FA`, `99D5B5D6F1B904F6`, `E549A0ED339E2396`) from `logs/dumped_shaders/` to confirm whether the starburst is authored (ship it) or an `exp_bias`/tonemap overshoot (clamp it). **Not done this pass** — flagged as the single remaining visual-correctness task.

---

## 5. Workstream 4 — `sub_828C7E50` Crash Root Cause & Stability Checklist

### 5.1 What `sub_828C7E50` does (CONFIRMED)

`sub_828C7E50` (`mercenaries2_recomp.135.cpp:30536`) is a **string-keyed hash-table lookup**:
- Computes a **Java-style string hash** (`h = 31·h + c`, via `rotl(r10,5) − r10`) over the key string at `r28` (`:30559-30582`).
- `r29 = |hash|`; `r31 = r29 & [r30+8]` (bucket mask); `r10 = [r30+0]` (table base); `r9 = table[bucket]` (`:30590-30607`).
- Compares hashes and calls `sub_825DC8A0(key, entry)` to confirm a match (`:30615-30632`).

### 5.2 The crash (CONFIRMED from log)

`logs/mercenaries2_031.log:252`:
```
[error] [sys] [t84427] Unhandled guest access violation: read of guest 0x00000000 (host 0x0000007000000000) on thread 0xF8000030
```
- **NULL read** (guest `0x0`) on **worker thread `0xF8000030`**, ~42 s after boot (during loading).
- **Immediately preceding** (same log): `ResolvePath(UPDATE:\) failed - device not found` and `NtCreateFile FAILED: path='UPDATE:\' -> 0xc000000f` — the game probes the **title-update partition `UPDATE:\`**, which does not exist in the recomp. Then `PS_Scaleform` shader loads, then the crash.
- The brief's stack `__imp__sub_828C7E50 + 752` — the `+752` offset exceeds the ~200-byte function body, so **symbolization is approximate / thunk-relative**; the crash frame is nonetheless this lookup (NULL table base `[r30+0]` or NULL key string `r28` dereferenced).

### 5.3 Root cause & fix

- **Cause:** a string-keyed lookup runs with a **NULL key or NULL/uninitialized table base** — consistent with a **loading-order race / missing-`UPDATE:\` path**: the failed update probe (or a not-yet-initialized resource/script table) yields a NULL pointer that the lookup dereferences on a worker thread.
- **60 FPS interaction:** this is a **loading race**, not a physics dependency. Raising FPS shifts thread timing, which could **worsen or mask** it — it does not change the fix.
- **Recommended guard (clean, low-risk):**
  1. Null-check the **table base `[r30+0]`** and the **key string `r28`** before dereferencing in the lookup path (early-out → "not found").
  2. **Handle the `UPDATE:\` `NtCreateFile` failure gracefully** — skip the title-update check when the device is absent (return "no update") instead of propagating a NULL handle.
- **Stability checklist for long-play:** the rest of the Run-31 stack (`sub_8269A1B0 ← sub_824CBC08 ← sub_82697898 ← sub_82167970 ← sub_821C26F0 ← sub_821C14D0 ← sub_82845CA0 ← sub_82204CB0 ← sub_826B2848 ← sub_826B25F0 ← sub_8258D4B0`) is all present in the generated recomp (no missing indirect targets); the hazard is the NULL deref above, not an unimplemented import.

---

## 6. Workstream 5 — Zero Engine QoL / Visual Tuning Address Table

All addresses are in `phase6_audit/default_xex_pe.bin` (`.rdata`), `VA = 0x82000000 + file_off`. The embedded config template (`0x820CE200–0x820D05FA`) is the engine's default settings blob — the cleanest tuning surface (text key/value, no code patch).

### 6.1 Config-template keys (text, easiest to tune)

| Key / value | VA | Effect |
|-------------|----|--------|
| `[framerate] Preset "Loose Hybrid 30"` | `0x820CE355` | **30 FPS lock** (see §2) |
| `PlayIntroMovies 1` | `0x820CE23E` | Intro/logo skip (set `0` to skip; brief's `0x820CE252` is the adjacent `LevelName` region) |
| `LevelName vz` | `0x820CE255` | Start level |
| `hackAiDamageMultiplier 0.2` | `0x820CE264` | AI damage scale |
| `QualityThrottleThreshold 20` | `0x820CE281` | Quality throttle |
| `TreeImposterFarClipAdjust 500` | `0x820CF172`, `0x820CF566` | **Tree-billboard far-clip delta = draw distance** |
| `x_res 1280 / y_res 720` ([pcwin]) | `0x820CEDC3/D0` | Resolution |
| `x_res 640 / y_res 480` ([x360]) | `0x820CF4BF/CB` | Resolution |
| `EnableRumble 1` | `0x820CEE18`, `0x820CF161`, `0x820CF4AE` | Controller rumble |
| `EnableSoundStreams 0/1` | `0x820CEE29`, `0x820CF08D`, `0x820CF497` | Streamed audio |
| `AnimCpuCapEnabled` + `...Milliseconds` | `0x820CEFB5/CEFD0/CEFF8`, `0x820CF2FB/316/33E`, `0x820CF6AE/6C9/6F1` | **Animation CPU budget (relevant to 60 FPS)** |
| `[AI] timebudget 4.0` | `0x820CF9D1` | AI update budget (ms) |
| `TruncateMipSizeUnder 64` | `0x820CF54C` | Mip truncation |
| `[PDAMap] Min_Y 50 / Max_Y 700` | `0x820CF9A2` | Map bounds |
| `[keyboard] F1–F9` | `0x820CFBA3+` | **Debug keys: F3 God Mode, F4 Infinite Ammo, F8 Toggle FPS, F9 Physics Raycast** (use F8/F9 for the §2.4 gate) |
| `[debug] EnableAutosave / DisplayMemory / ...` | `0x820CF786+` | Debug toggles |
| `[x360_memory] DeviceHeap 275M / SoundHeap 16500K / ...` | `0x820CCD3E+` | Memory pools |

### 6.2 `.rdata` tuning strings (CVAR / option names)

| String | VA | Domain |
|--------|----|--------|
| `LODBias` | `0x8207D444` | LOD |
| `LOD` | `0x8207D46F`, `0x8207D47F`, `0x8207D956` | LOD |
| `ShadowBuffering` / `ShadowFailThreshold` / `ShadowUsageAlpha` / `ShadowUsageIntensity` | `0x8209BC9F` / `AD` / `BE` / `D1` | Shadows |
| `shadowOutline` / `shadowStrength` / `shadowQuality` / `shadowKnockOut` | `0x82061468` / `77` / `85` / `96` | Shadows |
| `Fog` / `FogEnd` / `FogALU` | `0x8207A4ED` / `0x8209BDA4` / `0x8209BF86` | Fog |
| `DOF` / `DOFsSize` / `DOFsIdx` | `0x8200F2F2` / `0x82013A22` / `2F` | Depth of field |
| `FOV` | `0x820D4593`, `0x820D459B`, `0x820E78BE` | Camera FOV |
| `AspectRatio` | `0x820678E9` | Aspect scaling |
| `Hud` | `0x820D2B08` (+ many) | HUD safe-zone |
| `Rumble` | `0x820C9634` | Controller |
| `PlayIntroMovies` | `0x820D8668` | Intro skip |

> **Camera deadzone:** no dedicated `deadzone` string was found in `.rdata`; controller input tuning is via `Rumble`/`EnableRumble` above and the gamepad CVARs (host-side). **VERIFY-RUNTIME** if a deadzone CVAR is wanted.

---

## 7. Open Items / VERIFY-RUNTIME

1. **§2.4 physics gate** — measure in-game clock after the 60 FPS A/B (F8/F9 debug keys). Decides ship-as-is vs. timestep scaling.
2. **§4.3 glare** — disassemble `PgWaterFP` + bloom/tonemap ucode to confirm authored-bloom vs. tonemap overshoot.
3. **Preset→target mapping** — the exact config-apply function that passes `r4=2` to `SetFramePacing` is script-dispatched; not traced to a single static call site. The patch sites in §2.5 do not depend on it.
4. **`0x83134648` counter reset base-register arithmetic** — counter address confirmed (Part 1); the frame-function reset instruction's base register should be re-checked at patch time.
5. **SDK git history** — `thirdparty/rexglue-sdk` is not a repo; no historical optimizations to cross-check.

*End of Part 2.*