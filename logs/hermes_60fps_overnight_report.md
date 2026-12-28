# Mercenaries 2: World in Flames (USA) — 60 FPS Overnight Audit & Turnkey Engineering Plan

**Audit target:** `/Volumes/tb2/mercenaries2-mac` (XEX `45410828`, ReXGlue static recomp, macOS ARM64 / MoltenVK)
**Mode:** strictly read-only. No source, SDK, cache, or `Mercenaries 2.app` file was edited, built, repackaged, or modified. The only file written is this report.
**Method:** every claim below is backed by a file:line citation in the generated C++, the ReXGlue SDK tree, the decrypted PE (`phase6_audit/default_xex_pe.bin`), or a run log. Anything that could not be confirmed statically is explicitly marked **VERIFY-RUNTIME** — no addresses or CVAR behaviour are guessed.
**SDK provenance caveat:** `thirdparty/rexglue-sdk` is **not a git repository** (`git log/status/describe` all fail). Provenance is anchored by file mtimes only: `src/graphics/vulkan/*.cpp` and `librexgpu-xenos.dylib` are all `Dec 28 21:52`, newer than the Nov 13–15 cmake export. Treat "current SDK behaviour" as the on-disk tree, not a tagged commit.

---

## 1. Executive Summary

**Root cause of the 30 FPS lock — it is guest-side, not CPU/GPU, not host vsync.**

*Mercenaries 2* paces its frame loop by **spin-waiting on a guest-global vblank counter against a per-frame target**:

- The guest frame function `sub_82566EF8` renders, presents (`VdSwap`), then busy-spins until a global counter reaches a target value, then resets the counter to 0. (`recomp_build/generated/default/mercenaries2_recomp.91.cpp:16942`, spins at `loc_82566F1C` / `loc_82566FAC`, reset `loc_82566FB8`.)
- That counter (`0x83134648`, a `.data` BSS global) is incremented **once per guest vblank** by `sub_82565F68` (`recomp.66.cpp:17201`), dispatched from the guest graphics-interrupt handler `sub_82599518` (`recomp.9.cpp:17482`), which ReXGlue registers via `VdSetGraphicsInterruptCallback(0x82599518, obj)` in graphics init `sub_8259BCA8` (`recomp.138.cpp:17558`).
- ReXGlue's vsync worker fires those vblanks at the **guest video-mode refresh rate = `video_mode_refresh_rate` CVAR, default 60.0 Hz** (`thirdparty/rexglue-sdk/src/ui/window.cpp:64`; worker `src/graphics/graphics_system.cpp:150-176`).
- **In-game the wait target is 2 vblanks ⇒ 60 Hz / 2 = 30 FPS.** (Frame period = max(render_time, target × vblank_period) = max(~12 ms, 33.3 ms) = 33.3 ms — matching the observed "Frame interval: 33.3 ms".) Title/FMV run at 44–60 FPS because those modes clear the pacing flag / use target 1 (`PROGRESS.md` observation, consistent with the flag-gated spin).

**This is confirmed *not* to be a host throttle:** the newest run log shows the swapchain created in **presentation mode 0 = `VK_PRESENT_MODE_IMMEDIATE_KHR`** (`logs/mercenaries2_040.log:148`), i.e. no GPU/display vsync wait. The SDK's own 60 FPS `kFrameInterval` swap pacer (`src/graphics/command_processor.cpp:968-988`, gated by the `vsync` CVAR) is **not** the binding constraint either — the guest only submits ~30 swaps/s, far under the 60/s cap.

**Headroom for 60 FPS:**
- **GPU: yes, comfortable.** ~12–13 ms/frame at 1920×1080 (user Metal HUD) < 16.6 ms budget. GPU is *not* the limiter.
- **CPU command encoding: this is the real 60 FPS bottleneck.** ~14–18 ms/frame of render+compute+blit encoder CPU (~100 render + ~135 compute + ~70 blit encoders) is at/over the 16.6 ms budget once game logic and present are added. To lock 60 cleanly, CPU encoding must come down toward **< 8 ms** (Workstream 6 below).
- **Physics/timestep: must be verified, not assumed.** The engine has a `synchronizeFrameAndPhysicsTime` routine and a 1/60 world step, but 11 per-record 1/30 rates are a double-speed risk if the sim is frame-count-driven (Section 4). **Do not ship a 60 FPS patch without the 1×-speed check.**

**Recommended turnkey path (detail in Sections 3 & 8):**
1. **A/B test first (zero patch):** set `video_mode_refresh_rate = 120` → 120 Hz vblank / target 2 = **60 FPS** with no binary change. Measure FPS *and* in-game speed.
2. **Clean unlock (recommended):** force the guest pacing target to 1 (or neutralise the spin) in `sub_82566EF8` / `sub_82571890`, **keep `vsync=true`** so the SDK's 60 Hz swap pacer provides a clean 60 FPS ceiling.
3. **Then** cut CPU encoding (resolution scale + resolve batching) for a stable lock.

---

## 2. Guest 30 FPS Cap — Complete Reverse-Engineering (Workstream 1)

### 2.1 Swap / present path (`VdSwap`, `VdSetDisplayMode`, D3D9 Present)

- **`VdSwap` has exactly one call site in the entire guest image.** It is inside the present function `sub_825A07B0` (`recomp.118.cpp:17671`), at `recomp.118.cpp:17993` (`bl 0x82a3d5a4` → import thunk `0x82A3D5A4` → `__imp__VdSwap`). The function builds a swap command packet (bit-field `rlwimi` inserts), increments a front-buffer counter `[r31+16560]`, calls `VdGetSystemCommandBuffer` / `sub_8259A7E0` / `VdSwap`. **It contains no timing, wait, or sleep primitive** — it is *not* a pacer.
- **`VdSwap` carries no swap-interval argument.** The SDK shim signature (`xboxkrnl_video.cpp:418-470`) is front-buffer/fetch VA, format, colour space, width, height only; it translates the front buffer VA→PA and emits a Xenos `PM4_XE_SWAP` (`0x64`) token. There is **no `D3DPRESENT_INTERVAL` / `PresentationInterval` concept on the guest side** — *Mercenaries 2* is not a D3D9 game; pacing is entirely the guest frame-loop spin (2.2) plus the SDK swap pacer (Section 5).
- `sub_825A07B0` is reached two ways, both through method tables (big-endian code pointers in the PE): from `sub_825A99E8` (`recomp.65.cpp:17892`) and directly from the frame function `sub_82566EF8` (`recomp.91.cpp:17034`). Table slots: `sub_825A07B0` @ `0x8211B2E0`, `sub_825A99E8` @ `0x8211B510`, `sub_82566EF8` @ `0x820F57C0` + `0x82119FF0`.
- **`VdSetDisplayMode` has exactly one call site:** inside `sub_8259BBA0` (`recomp.65.cpp:17586`, call at `:17653`, thunk `0x82A3D524`). `sub_8259BBA0` is also called from within the present path. The guest therefore sets its display mode once through a single wrapper.

### 2.2 The frame limiter — exact mechanism (this *is* the 30 FPS cap)

Frame function **`sub_82566EF8`** (`recomp.91.cpp:16942`), object passed in `r3`:

```
r30 = 0x83130000            (lis r30,-31981)   ; vblank-counter base
r29 = 0                     (li r29,0)         ; reset value (confirmed)
; --- early spin (only when pacing flag == 0) ---
r11 = [r3+11532]            ; pacing flag
if (r11 != 0) goto WORK;    ; bne loc_82566F28  -> flag!=0 SKIPS the early spin
r11 = [r3+11528]            ; wait target
loc_82566F1C:
  r10 = [r30+17960]         ; = [0x83134648]  vblank counter
  if (r10 < r11) goto loc_82566F1C             ; spin until counter >= target
; --- work ---
WORK:
  sub_82595778(update) ; sub_825A07A8(pre-present) ; sub_825A07B0(present→VdSwap @17034) ; sub_8259A848(post)
; --- late spin (only when pacing flag != 0) ---
r11 = [r3+11532]
if (r11 == 0) goto RESET;   ; beq loc_82566FB8  -> flag==0 SKIPS the late spin
r11 = [r3+11528]
loc_82566FAC:
  r10 = [0x83134648]
  if (r10 < r11) goto loc_82566FAC             ; spin until counter >= target
RESET:
  [0x83134648] = r29(=0)    ; stw r29,17960(r30)  (loc_82566FB8)
```

Key facts, all verified:
- **Counter:** `0x83134648` — offset `17960` (`0x4648`) from base `0x83130000`. It lies in the **`.data` BSS tail** (`.data` VA `0x82A50000`, VSz `0xE5E0DC`, raw only to `0x82DE8E00`; PE section table in `phase6_audit/default_xex_pe.bin`). It is a zero-initialised runtime global.
- **Target:** `[obj+11528]`. **Flag:** `[obj+11532]`. The flag selects the *phase* of the wait (flag==0 → wait *before* work; flag!=0 → wait *after* work); exactly **one** spin runs per frame, then the counter is reset to 0.
- **Frame rate = vblank_rate / target.** In-game the observed 33.3 ms at 60 Hz vblank ⇒ **target = 2 ⇒ 30 FPS**. (VERIFY-RUNTIME: the literal `2` is stored into `[obj+11528]`, see 2.4; the exact instruction producing it should be confirmed in a debugger, but the *mechanism* and the 2-vblank period are certain.)

**Counter incrementer — `sub_82565F68`** (`recomp.66.cpp:17201`):
```
lis r10,-31981        ; r10 = 0x83130000
lwz r11,17960(r10)    ; r11 = [0x83134648]
addi r9,r11,1         ; r9  = r11 + 1
stw r9,17960(r10)     ; [0x83134648]++
blr
```
It has **no static callers and no big-endian pointer in the PE** — it is invoked *indirectly*, consistent with being a sub-handler of the graphics-interrupt dispatcher (below).

**Guest vblank dispatcher — `sub_82599518`** (`recomp.9.cpp:17482`), registered as the SDK graphics-interrupt callback:
- `mr r31,r4` (user_data); branches on the interrupt source `r3`; for the registered sub-handler path it does `lwz r3,20(r11); mtctr r30; bctrl` — an **indirect call** into a handler list at `[user_data+10900]`. `sub_82565F68` (the counter++) is the natural member of that list. **VERIFY-RUNTIME:** confirm at the `bctrl` that the dispatched handler is `sub_82565F68` (or inlines the same `++`).

**Registration site — graphics init `sub_8259BCA8`** (`recomp.138.cpp:17494`), call at `:17558`:
```
lis r10,-32166        ; r10 = 0x825A0000
addi r3,r10,-27368    ; r3 = 0x82599518   (callback)
mr  r4,r31            ; r4 = user_data (obj)
bl  __imp__VdSetGraphicsInterruptCallback   (thunk 0x82a3d534)
```
A second `VdSetGraphicsInterruptCallback(0,0)` call exists at `recomp.146.cpp:17204` (teardown/default path).

### 2.3 Vblank source — SDK side (closes the loop)

`thirdparty/rexglue-sdk/src/graphics/graphics_system.cpp:150-176` (vsync worker thread):
```
VdQueryVideoMode(&video_mode);
refresh_rate_hz = max(1, video_mode.refresh_rate);          // = video_mode_refresh_rate CVAR (default 60)
vsync_interval_ticks     = guest_tick_frequency / refresh_rate_hz;   // 60 Hz
no_vsync_interval_ticks  = guest_tick_frequency / 1000;              // 1000 Hz
loop:
  interval = REXCVAR_GET(vsync) ? vsync_interval_ticks : no_vsync_interval_ticks;
  while (now - last >= interval) { MarkVblank(); last += interval; }
```
- `MarkVblank()` (`graphics_system.cpp:319-332`) → `command_processor_->increment_counter()` + `DispatchInterruptCallback(0, 2)`.
- `DispatchInterruptCallback` (`graphics_system.cpp:297-317`) → calls the guest `interrupt_callback_` (registered via `VdSetGraphicsInterruptCallback_entry`, `xboxkrnl_video.cpp:293-304`) with `{source=0, data=2}`.
- **Net:** guest counter `0x83134648` is incremented at **60 Hz** (default), and the frame function divides that by its target → **30 FPS**.

### 2.4 Where the pacing target/flag are set (patch points)

- **`sub_82571890`** (`recomp.82.cpp:17133`) — *SetFramePacing*: `stw r4,11528(r3)` (target), `stb r5,11532(r3)` (flag), `ori r10,r11,1; stw r10,11544(r3)` (dirty bit). **No static callers** (indirect/vtable) — **VERIFY-RUNTIME** who calls it with what target.
- **`sub_8256D1B0`** (`recomp.139.cpp:17142`) — frame/present controller config: stores `[r31+11528]=r23` (target) and `[r31+11532]=r22` (flag) at `recomp.139.cpp:17478`. Called from **`sub_8256F800`** (`recomp.30.cpp:16758`) with the controller object at **`0x8365F980`** (`lis r30,-31898`→`0x83660000`; `addi r31,r30,-1664`). `0x8365F980` is also in the `.data` BSS tail (single main frame/present controller; the counter is global so there is effectively one pacer).
- **The literal `2`:** `sub_8256D1B0` derives target/flag from internal registers (`mr r23,r29` / `mr r22,r29` in its tail). The exact instruction that produces `2` (vs a computed `60/framerate`) is **VERIFY-RUNTIME**. Candidate static constant: a `30.0f` (`0x41F00000`) sits in `.rdata` at guest `0x820B7C600` next to `50.0/6.0` words (`phase6_audit/pe_scan2_results.txt:168-170`, file `0xB7C5F0`) — plausibly a frame-rate/timing table, **consumer untraced**.

### 2.5 Constant & string search results (Workstream 1 #2)

- **`KeQueryPerformanceCounter` is NOT imported** by the guest — the limiter is not a QPC-delta loop. `KeQueryPerformanceFrequency` has 3 sites (`recomp.12:29835`, `recomp.140:30008`, `recomp.86:18379` inside `sub_825A7588`, a display/timing setup that caches the timebase frequency — not the per-frame limiter).
- **`KeDelayExecutionThread`** has exactly one site: the generic ms-sleep wrapper `sub_8258D710` (`recomp.140.cpp`; ms→100ns, retry on status 257). **Not** the frame limiter.
- **`mftb`** sites are an EMA timing smoother (`recomp.144.cpp:6900-6990`, profiling) and audio/UI clusters in `0x826xxxxx` — none in the main loop.
- **`NtWaitForSingleObjectEx`** ×12, **`KeWaitForSingleObject`** ×11 — general wait plumbing, not the frame gate (the frame gate is the pure spin above).
- **30/60 float constants:** the prior audit (`phase6_audit/AUDIT.md`) found the Havok **world timestep already `1/60` @ `0x82051984`**, eleven identical **`1/30`** records (first `0x82015160`, each with a `1/50` field at `+0x2C`), and `synchronizeFrameAndPhysicsTime` @ `0x8203121C`. These are **carried forward, not re-verified this session** (see Section 9). The `30.0f` at `0x820B7C600` (2.4) is the most likely *render-side* 30 constant.
- **No string hook for the frame limiter.** `Adaptive/Variable/Hybrid Framerate` and `F8 Toggle FPS` strings have **no big-endian pointer xrefs** (prior audit) — they are likely `(base, u16 offset)` pool-table entries or debug-only. There is **no `vsync`/`fps`/`timestep` CVAR string in the guest** that maps to the cap; the cap is code-only (the spin + target).
- **Game data/scripts:** no `.ini`/config under `data/` sets a frame rate; the cap is not data-driven.

---

## 3. Exact Guest 60 FPS Unlock Patch

All four options keep the simulation's *structure* intact; they differ in surgical precision and risk. **Keep the SDK `vsync` CVAR = true** in options B–D so ReXGlue's 60 Hz `kFrameInterval` swap pacer (`command_processor.cpp:968-988`) provides a clean 60 FPS ceiling (the guest back-pressures against the ring buffer / swap pacing instead of running free).

| # | Option | Exact location | What changes | Risk | Notes |
|---|--------|----------------|--------------|------|-------|
| **A** | **Config-only 120 Hz vblank** | `video_mode_refresh_rate` CVAR = `120.0` (`window.cpp:64`, range 24–240, `kRequiresRestart`) | vblank fires at 120 Hz; guest target 2 ⇒ 120/2 = **60 FPS** | **Low–Med** | **Zero binary patch — run this as the first A/B test.** Guest will *see* a 120 Hz mode via `VdQueryVideoMode`; confirm nothing else keys off refresh rate. Revert = set back to 60. |
| **B** | **Force pacing target 2→1** | target store `[obj+11528]` via `sub_82571890` (`recomp.82.cpp:17133`) / config `sub_8256D1B0` (`recomp.139.cpp:17478`) | wait 1 vblank instead of 2 ⇒ **60 FPS**, pacing structure preserved | **Med** | Most "correct" patch. **VERIFY-RUNTIME** the literal `2` source first (2.4). Cleanest as a tiny generated-code edit or manifest patch once the store instruction is pinned. |
| **C** | **Neutralise the spin (robust)** | `sub_82566EF8` spins `loc_82566F1C` & `loc_82566FAC` (`recomp.91.cpp`); or force flag `[obj+11532]`=0 | guest stops waiting on vblank; **SDK 60 Hz pacer caps at 60** | **Med** | Doesn't require finding the literal `2`. Force flag=0 *or* NOP both spin loops. With `vsync=true` this yields a clean 60 (not unlimited). |
| **D** | **Runtime hook** | hook `sub_82571890` (SetFramePacing) in `mercs2_app.h` / manifest to force `r4`(target)=1 | same effect as B, no binary recompile | **Med** | Requires a ReXGlue runtime-hook thunk for a guest function; `sub_82571890` has no static callers, so hook the entry, not a call site. |

**Recommended:** run **A** tomorrow morning to prove the 60 FPS ceiling and check game speed; implement **B** (or **C** if the literal can't be pinned quickly) for the shippable unlock; keep `vsync=true`.

**Why not just `REX_VSYNC=false`?** It is **not** a clean unlock. With `vsync=false`: (a) the SDK 60 Hz swap pacer turns off, and (b) the vsync worker switches to **1000 Hz** vblanks (`graphics_system.cpp` `no_vsync_interval_ticks`), so the guest target-2 gate becomes 1000/2 = 500 FPS *target*, i.e. the game runs at **render speed** (~75+ FPS, unstable, likely 2× speed if the sim is frame-count-driven). Use it only as a diagnostic (Section 8), never as the unlock.

---

## 4. Physics / Timestep Safety Matrix (Workstream 1 #3)

**Carried from `phase6_audit/AUDIT.md` (NOT re-verified this session — re-confirm before shipping):**

| Item | Address / value | Role | 60 FPS risk |
|------|-----------------|------|-------------|
| Havok **world timestep** | `1/60` @ `0x82051984` | global physics step | **Low if dt-based.** If the engine steps the world once per *rendered* frame at `1/60`, then 60 FPS = 1.0× real time (correct) while 30 FPS would have been 0.5× — so the engine must already compensate (see next row). |
| `synchronizeFrameAndPhysicsTime` | `0x8203121C` | frame↔physics time sync | **Key function.** Its existence implies the engine measures frame time and reconciles it with physics — i.e. likely **variable-dt with compensation**. **Disassemble this first** to confirm dt-based vs frame-count-based. |
| 11× `1/30` records | first `0x82015160`, `1/50` at `+0x2C` | per-record physics/substep rates (vehicle/character) | **MODERATE — the danger zone.** If these drive a fixed-substep loop whose *count* depends on frame rate, 60 FPS could double substeps → 2× speed or instability. |

**Verified this session:** the *frame pacing* is vblank-count-based (Section 2), **not** a hardcoded `1/30` render tick — so unlocking to 60 FPS does **not** by itself change the physics tick. The physics question is entirely about how `synchronizeFrameAndPhysicsTime` and the `1/30` records consume frame time.

**1×-speed verification protocol (do this before declaring success):**
1. Unlock 60 FPS (Option A or B).
2. Measure **in-game clock rate** (a visible clock / vehicle speed / cutscene duration) against a real stopwatch over 60 s.
3. **If 1×:** the sim is dt-based — ship it. **If ~2×:** the sim is frame-count-driven — you must also scale the timestep (halve the per-frame `dt`, or halve substep counts) in `synchronizeFrameAndPhysicsTime` / the `1/30` consumers. Do **not** ship a 2× game.
4. Watch for physics instability (vehicles jittering/sinking) and Bink/audio desync in cutscenes — both indicate the sim or media clock is now frame-rate-coupled.

---

## 5. ReXGlue SDK VSync / Presenter / Frame-Pacing Audit (Workstream 2)

### 5.1 Every VSync / presenter / pacer / swapchain CVAR

| CVAR | File:line | Default | Effect |
|------|-----------|---------|--------|
| `vsync` | `src/graphics/command_processor.cpp:40` | **true** | Gates the 60 FPS `kFrameInterval` swap pacer (`:968`) **and** the vsync-worker interval (60 Hz vs 1000 Hz, `graphics_system.cpp`). This is the master switch. |
| `video_mode_refresh_rate` | `src/ui/window.cpp:64` | **60.0** (range 24–240, `kRequiresRestart`) | Guest display refresh reported via `VdQueryVideoMode` (`xboxkrnl_video.cpp:208-225`); sets the vblank worker rate. **Option A changes this to 120.** |
| `vulkan_allow_present_mode_immediate` | `src/ui/vulkan/vulkan_presenter.cpp:53` | **true** | Allows `VK_PRESENT_MODE_IMMEDIATE` (no GPU wait). |
| `vulkan_allow_present_mode_mailbox` | `vulkan_presenter.cpp:56` | **true** | Allows `MAILBOX` (tri-buffering, no tear). |
| `vulkan_allow_present_mode_fifo_relaxed` | `vulkan_presenter.cpp:59` | **true** | Allows `FIFO_RELAXED`. |
| `readback_resolve` | `command_processor.cpp:50` | `"none"` | Selects the readback-resolve path (perf-relevant, Section 6). |
| `vulkan_readback_resolve` | `command_processor.cpp:52` | **false** | Toggles Vulkan readback resolve. |

There is **no `framerate`, `guest_present`, or separate "overlay pacer" CVAR** in this tree; the only frame pacing knobs are `vsync` + `video_mode_refresh_rate` + the present-mode allow-list.

### 5.2 How `VdSwap` / present mode behave on macOS

- **Guest swap interval:** there is none (2.1). `VdSwap_entry` (`xboxkrnl_video.cpp:418-470`) just emits the swap; pacing is the guest spin + the SDK pacer.
- **SDK 60 FPS swap pacer:** `ExecutePacketType3_XE_SWAP` (`command_processor.cpp:933`) calls `IssueSwap` (`:966`), then **if `vsync`** paces to `kFrameInterval = 16,666,667 ns` (60.0 FPS) with a sleep-until-deadline + `MaybeYield` tail (`:968-988`). This is a **software 60 Hz cap on the command-processor thread**, independent of the display.
- **Present-mode selection** (`vulkan_presenter.cpp:1388-1432`): tries **IMMEDIATE first** if allowed, then MAILBOX, then FIFO_RELAXED, then FIFO; logs `Created WxH swapchain ... presentation mode {n}`. On MoltenVK/`CAMetalLayer`, **IMMEDIATE (0)** means no display vsync wait — confirmed active in `logs/mercenaries2_040.log:148` ("presentation mode 0"). So **the host GPU is not throttling to 60 Hz**; the only 60 Hz ceiling is the guest spin (current) or the SDK pacer (if guest pacing is removed).
- **No 60 Hz-display stall:** with IMMEDIATE, nothing stalls on a 60 Hz display beyond the software pacer. (If you switch to FIFO/MAILBOX, the display's 60 Hz would then also cap — avoid for this test.)

### 5.3 Is `REX_VSYNC=false` / an interval override enough to test 60 vs 2×?

**No — see Section 3.** `REX_VSYNC=false` removes the 60 Hz SDK cap *and* pushes vblanks to 1000 Hz, so the game runs at **render speed** (unstable, likely >60 and likely 2× speed). It is a useful **diagnostic** (it proves the cap is software pacing and reveals the sim's frame-rate coupling), but the clean 60 FPS test is **Option A** (`video_mode_refresh_rate=120`) or **Option B/C** (target→1 / spin-neutralise with `vsync=true`).

---

## 6. Why ~100 Render + ~135 Compute + ~70 Blit Encoders / Frame (Workstream 3)

**Note:** the encoder counts and ms figures are from the user's **Metal Performance HUD** — the run logs contain **no** fps/encoder/frame-time lines (verified: `grep` of `mercenaries2_040.log` for `fps|encoder|frame` is empty). The breakdown below is derived from the SDK command-processor / cache code, which is what actually emits those encoders.

### 6.1 What generates the encoders

- **~135 compute encoders — EDRAM resolve & texture-load compute dispatches.** ReXGlue resolves Xbox-360 EDRAM tiles with **compute shaders**: `resolve_full_{16,32,64,128}bpp[_scaled]_cs`, `resolve_fast_*msaa*`, `resolve_clear_*`, `resolve_downscale` (`src/graphics/shaders/vulkan_spirv/`). Each texture load/resolve is a `vkCmdDispatch` (`command_processor.cpp:2698`, `:2769`). The **scaled-resolve** path (`texture_cache.cpp:1040` `load_pipelines_scaled_`, `:1294` `EnsureScaledResolveMemoryCommitted`, `:1336/1363/1374` `scaled_resolve_buffer_`) keys off **`draw_resolution_scale_x/y`** — at 3× scale these resolves are larger and more numerous. ~135 compute dispatches/frame is the dominant encoder count.
- **~100 render encoders — render-pass splits.** Every time the render-target set changes, a barrier is required, or a compute/blit intervenes between draws, the SDK ends and restarts a render pass (`command_processor.cpp` `CmdVkBeginRenderPass` `:2878`/`:3205`, `EndRenderPass` `:3098/3102/3155/3244`; cached passes in `render_target_cache.cpp` `render_passes_`/`fsi_render_pass`). On MoltenVK each render pass is a **render encoder**, so heavy interleaving of draw↔resolve↔barrier fragments the frame into ~100 render encoders.
- **~70 blit encoders — buffer copies/conversions.** EDRAM copies, buffer↔buffer conversions, dynamic buffer/index conversions (`blit_*` shaders + `vkCmdCopyBuffer`/blit paths) group into ~70 blit encoders.

**CPU cost model:** ~305 encoders/frame × MoltenVK per-encoder setup overhead is the ~14–18 ms CPU figure. The fix is **fewer, larger encoders** (batching) and **cheaper resolves** (lower scale), not faster individual encoders.

### 6.2 Ranked optimisations (target: CPU encoding 14–18 ms → < 8 ms)

| Rank | Change | Exact location | Type | Risk | Expected impact (M5 Max, directional) |
|------|--------|----------------|------|------|----------------------------------------|
| 1 | **Drop draw resolution scale 3 → 2 (or 1)** | `REX_DRAW_RESOLUTION_SCALE_X/Y`; consumed by `texture_cache.cpp` scaled-resolve (`draw_resolution_scale_x/y`) | config | Low (visual quality) | Largest single win: shrinks **every** scaled-resolve compute dispatch + GPU fill. GPU 12–13 ms drops proportionally; compute-encoder cost drops sharply. |
| 2 | **Tune readback resolve path** | `readback_resolve` (`command_processor.cpp:50`, default `"none"`), `vulkan_readback_resolve` (`:52`) | config | Low–Med | Avoids unnecessary readback resolves; can remove whole compute-dispatch groups. VERIFY-RUNTIME which mode is cheapest on MoltenVK. |
| 3 | **Batch/defer compute resolves** | resolve dispatch sites `command_processor.cpp:2698/2769`; resolve shaders | code | High | Combine multiple resolve dispatches into fewer compute encoders; directly cuts the ~135 compute-encoder count. Needs careful barrier ordering. |
| 4 | **Reduce render-pass splits** | `CmdVkBeginRenderPass`/`EndRenderPass` `command_processor.cpp:2878/3098-3244`; `render_target_cache.cpp` | code | High | Defer barriers / keep render targets bound across resolves to cut the ~100 render-encoder count. Highest regression risk (correctness). |
| 5 | **Keep `vsync=true`** after unlocking | `command_processor.cpp:40/968` | config | None | Provides the clean 60 FPS ceiling once guest pacing is removed (Section 3). |

**Resolution-scale GPU expectation:** at 3× the GPU is already 12–13 ms (< 16.6 ms), so 60 FPS is GPU-feasible at 3×; 2×/1× add headroom and cut CPU resolve cost further. The binding constraint for a *stable* 60 is **CPU encoding**, addressed by ranks 1–4.

---

## 7. Visual Polish Audit (Workstream 4 — bonus)

`logs/dumped_shaders/` contains **290 files: 176 frag + 114 vert**, all **binary Xbox-360 ucode** (`shader_<hash>.ucode.{vert,frag}` + extracted `.bin`). There is **no text disassembly** and **no `bloom`/`water`/`sun`/`lens`/`flare` keyword** anywhere in the dump (verified by grep). The shaders are hash-named, so `PgWaterFP` cannot be identified by name statically.

- **Violet-white ocean-horizon glare:** almost certainly the **intentional Xbox-360 HDR bloom / sun reflection** on the water (`PgWaterFP` + bloom pass) — a designed look, not a bug.
- **Boat windshield/rails starburst:** could be intentional lens-flare/bloom **or** a `k_2_10_10_10_FLOAT` / `exp_bias` / NaN artefact. **Cannot be resolved from static binary ucode alone.**

**Follow-up (out of read-only-static scope):** disassemble the two brightest frag shaders with a ucode disassembler and capture a runtime frame to compare against the `exp_bias`/format path. Recommend deferring unless the starburst is judged a defect.

---

## 8. Quick A/B Test Matrix (run first tomorrow morning)

All tests: launch `Mercenaries 2.app`, reach **Mission 1**, watch the Metal Performance HUD + an in-game clock. Record **FPS**, **game speed (1× vs 2×)**, **CPU/GPU ms**, **encoder counts**.

| Test | Change | Expected | Tells you |
|------|--------|----------|-----------|
| **T0 baseline** | none | 30 FPS, 33.3 ms, 1× speed | confirms current state |
| **T1 — config 120 Hz** | `video_mode_refresh_rate = 120` (Option A) | **60 FPS**, check speed | proves the cap is vblank/target; reveals if sim is frame-count-driven (2× speed ⇒ physics patch needed) |
| **T2 — vsync off (diagnostic)** | `REX_VSYNC=false` / `vsync=false` | render-speed FPS (>60, unstable) | proves pacing is software; **do not ship** |
| **T3 — guest target→1** | Option B or C, `vsync=true` | clean **60 FPS** ceiling | the shippable unlock; verify 1× speed |
| **T4 — scale 2 + T3** | `REX_DRAW_RESOLUTION_SCALE_X/Y=2` + T3 | 60 FPS, lower CPU/GPU | confirms CPU-encoding headroom |
| **T5 — scale 1 + T3** | scale 1 + T3 | 60 FPS, lowest CPU/GPU | worst-case-quality / best-perf bound |

**Decision rule:** if **T1 or T3 shows 2× speed**, stop and do the physics scaling (Section 4) before any further perf work. If 1× speed, proceed to Section 6 optimisations for a stable lock.

---

## 9. Verification Appendix

### 9.1 Verified this session (code / strings / logs, with citations)
- Frame limiter mechanism, counter `0x83134648`, target `[obj+11528]`, flag `[obj+11532]`, reset-to-0 (`recomp.91.cpp:16942`, `recomp.66.cpp:17201`, `li r29,0`).
- Vblank chain: SDK worker 60 Hz → `MarkVblank` → `DispatchInterruptCallback` → guest `sub_82599518` → `sub_82565F68` (`graphics_system.cpp:150-176/297-332`, `recomp.9.cpp:17482`, registration `recomp.138.cpp:17558`).
- `video_mode_refresh_rate` default 60.0 (`window.cpp:64`); `vsync` CVAR + 60 FPS `kFrameInterval` pacer (`command_processor.cpp:40/933-990`).
- Single `VdSwap` site (`recomp.118.cpp:17993`), no swap-interval arg (`xboxkrnl_video.cpp:418-470`); single `VdSetDisplayMode` site (`recomp.65.cpp:17653`).
- Present mode 0 / IMMEDIATE active (`logs/mercenaries2_040.log:105,148`); present-mode selection (`vulkan_presenter.cpp:1388-1432`).
- PE section map; counter + frame object (`0x8365F980`) in `.data` BSS (`phase6_audit/default_xex_pe.bin`).
- No fps/encoder lines in logs; SDK is not a git repo; `KeQueryPerformanceCounter` not imported; `KeDelayExecutionThread` single non-limiter site.

### 9.2 Carried from prior audit (`phase6_audit/AUDIT.md`) — NOT re-verified this session
- Havok world timestep `1/60` @ `0x82051984`; `synchronizeFrameAndPhysicsTime` @ `0x8203121C`; eleven `1/30` records (first `0x82015160`); cvar table `0x820B8628`; no string hook for the limiter. **Re-confirm before shipping the physics patch.**

### 9.3 VERIFY-RUNTIME (must confirm in a debugger / with a build)
- The literal pacing target value (**presumed 2**) and the exact instruction producing it (`sub_8256D1B0` / `sub_82571890` callers).
- That `sub_82599518`'s indirect `bctrl` dispatches `sub_82565F68` (counter++).
- `REX_VSYNC` → `vsync` CVAR env mapping (the CVAR is `vsync`; confirm the env-var name ReXGlue reads).
- Whether the guest back-pressures against the ring buffer when the SDK pacer is enabled (Option C ceiling).
- Physics: dt-based vs frame-count-driven (Section 4 protocol).
- `30.0f` @ `0x820B7C600` consumer (candidate render-side 30 constant).

---

## 10. File / Line Index (quick reference for Antigravity)

```
GUEST (recomp_build/generated/default/)
  sub_82566EF8  frame fn + spin/reset        mercenaries2_recomp.91.cpp:16942  (spins loc_82566F1C / loc_82566FAC; reset loc_82566FB8; present call :17034)
  sub_82565F68  vblank counter++             mercenaries2_recomp.66.cpp:17201   ([0x83134648]++)
  sub_82599518  guest vblank dispatcher      mercenaries2_recomp.9.cpp:17482    (indirect bctrl to handler list)
  sub_8259BCA8  graphics init / registers    mercenaries2_recomp.138.cpp:17494  (VdSetGraphicsInterruptCallback(0x82599518,obj) @ :17558)
  sub_82571890  SetFramePacing(target,flag)  mercenaries2_recomp.82.cpp:17133   (stw r4,11528 / stb r5,11532)
  sub_8256D1B0  frame controller config      mercenaries2_recomp.139.cpp:17142  (target/flag store @ :17478)
  sub_8256F800  config caller (obj 0x8365F980) mercenaries2_recomp.30.cpp:16758
  sub_825A07B0  present → VdSwap             mercenaries2_recomp.118.cpp:17671  (VdSwap call @ :17993, thunk 0x82A3D5A4)
  sub_825A99E8  present caller               mercenaries2_recomp.65.cpp:17892
  sub_8259BBA0  VdSetDisplayMode wrapper     mercenaries2_recomp.65.cpp:17586   (call @ :17653, thunk 0x82A3D524)
  sub_8258D710  ms-sleep (NOT limiter)       mercenaries2_recomp.140.cpp

SDK (thirdparty/rexglue-sdk/)
  vsync CVAR                                 src/graphics/command_processor.cpp:40
  XE_SWAP 60 FPS pacer                       src/graphics/command_processor.cpp:933-990  (gate :968, kFrameInterval :969)
  vsync worker (60/1000 Hz MarkVblank)       src/graphics/graphics_system.cpp:150-176
  MarkVblank / DispatchInterruptCallback     src/graphics/graphics_system.cpp:319-332 / :297-317
  VdSetGraphicsInterruptCallback_entry       src/kernel/xboxkrnl/xboxkrnl_video.cpp:293-304
  VdQueryVideoMode (refresh_rate)            src/kernel/xboxkrnl/xboxkrnl_video.cpp:208-225
  VdSwap_entry (no interval arg)             src/kernel/xboxkrnl/xboxkrnl_video.cpp:418-470
  video_mode_refresh_rate CVAR (60.0)        src/ui/window.cpp:64
  present-mode CVARs + selection             src/ui/vulkan/vulkan_presenter.cpp:53/56/59, :1388-1432
  readback_resolve / vulkan_readback_resolve src/graphics/command_processor.cpp:50/52
  scaled-resolve compute path                src/graphics/vulkan/texture_cache.cpp:1040/1294/1336-1374
  compute dispatch / renderpass sites        src/graphics/vulkan/command_processor.cpp:2698/2769, :2878/3098-3244
  resolve compute shaders                    src/graphics/shaders/vulkan_spirv/resolve_*.spv

LOGS / PE
  presentation mode 0 (IMMEDIATE)            logs/mercenaries2_040.log:105,148
  no fps/encoder lines in logs               logs/mercenaries2_040.log (grep empty)
  decrypted PE (VA = 0x82000000 + off)       phase6_audit/default_xex_pe.bin
  prior 30/60 FPS findings                   phase6_audit/AUDIT.md
```

*End of report. Prepared read-only; no project files were modified. The only artifact written is this file.*