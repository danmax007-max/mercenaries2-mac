# Mercenaries 2: World in Flames (Xbox 360 -> macOS ARM64) — Progress Log

## Workspace & Constraints
- **Workspace:** `/Volumes/tb2/mercenaries2-mac` (all large build artifacts and caches remain on `/Volumes/tb2`)
- **Primary Template (Read-Only):** `/Volumes/tb2/SWITCH 2/Magna Carta II` (never modified)
- **Secondary Reference (Read-Only):** `/Volumes/tb2/fable 2` (never modified)
- **Primary SDK Prefix (`REXSDK`):** `/Volumes/tb2/SWITCH 2/Magna Carta II/tools/rexglue-sdk/out/install/mac-arm64` (`Release v0.10.1` `546a082` + `magnacarta2_sdk_final_60fps.patch` + `magnacarta2_moltenvk_final_60fps.patch`)

---

## Phase Tracker

### Phase 1: Reference Architecture Audit & Workspace Scaffolding — COMPLETE
- [x] Audited **Magna Carta II** (`/Volumes/tb2/SWITCH 2/Magna Carta II`, primary template) and **Fable 2** (`/Volumes/tb2/fable 2`, secondary reference) strictly read-only.
- [x] Cataloged ReXGlue SDK v0.10.1 + Magna Carta II final 60 FPS & MoltenVK patches, CMake/Ninja ARM64 flags, 3x (4K) resolution scaling, 60 FPS pacing (`kFrameInterval`), EDRAM transfer optimizations (`direct_host_resolve`, `full_overwrite_extent`), Bink FMV `k_8` watch/hash fixes, native macOS menu bar & settings overlay (`macos_menu.h`/`.mm`), and `.app` bundle layout (`LSSupportsGameMode`, `LSEnvironment`, `MTL_HUD_*`) in [`ARCHITECTURE_AUDIT.md`](ARCHITECTURE_AUDIT.md).
- [x] Scaffolded `/Volumes/tb2/mercenaries2-mac` mirroring Magna Carta II's `recomp_build/` layout (with `data/` for optional Fable 2-style persistent `VkPipelineCache`/PSO manifest).

### Phase 2: ISO Extraction & XEX Static Analysis — COMPLETE
- [x] Extracted `Mercenaries 2 - World in Flames (USA) (En,Fr).iso` into `/Volumes/tb2/mercenaries2-mac/extracted` (55 files, 6.32 GB, 0 errors).
- [x] Decrypted/inspected `default.xex` (`0x45410828`, `Mercs2_Xenon_F.exe`) and wrote [`XEX_ANALYSIS.md`](XEX_ANALYSIS.md).
- [x] Cross-referenced all 271 Kernel/XAM imports against Magna Carta II (primary) and Fable 2 (secondary): **0 missing symbols**.

### Phase 3: ReXGlue Codegen, Runtime Plumbing, Build & First Boot — COMPLETE
- [x] Created `recomp_build/mercenaries2_manifest.toml`, `recomp_build/CMakeLists.txt`, `recomp_build/CMakePresets.json` (read-only SDK link against Magna Carta II's `v0.10.1` `mac-arm64` install; `-O0 -fno-global-isel` + `SKIP_PRECOMPILE_HEADERS ON` on `mercenaries2_register.cpp` & `mercenaries2_init.cpp`).
- [x] Ran `rexglue codegen`: **46,103** recompiled PPC functions (**46,363** registered entries incl. 260 import thunks), **305** generated files (**149** `.cpp` TUs), **449** jump tables auto-resolved (**0** unresolved), 2 manual TOML entries (`0x828892C0`, `0x8223D340`).
- [x] Implemented Phase 3 runtime plumbing in `recomp_build/src/{main.cpp, mercs2_app.h, crash_diag.cpp, dispatch_tolerance.cpp, stubs.cpp}`:
  - Writable VFS `cache:` (`\Device\Mercs2Cache` -> `/Volumes/tb2/mercenaries2-mac/data/cache` + `$cache$`) and writable `user_data_root` (`/Volumes/tb2/mercenaries2-mac/data/user`).
  - Diagnostic offline overrides for the 6 unique stubs (`NetDll_getpeername`, `NetDll_WSARecv`, `NetDll_XNetServerToInAddr`, `XNetLogonGetMachineID`, `XamShowMarketplaceDownloadItemsUI`, `IoDismountVolume`).
- [x] Compiled ARM64 Release binary (`mercenaries2`, 65 MB) with CMake + Ninja in **40.33s** (`158/158` steps, **0 compiler/linker errors**).
- [x] Completed 25-second first-boot verification (`logs/run_01_boot.log`, `logs/run_01_boot.png`):
  - **0 crashes / 0 fatal assertions** (ran full 25s, terminated cleanly on `SIGTERM`).
  - MoltenVK 1.4.3 initialized on Apple M5 Max (`1280x720` -> `3840x2160` swapchain); Xenos GPU compiled initial VS/PS pipelines and wrote shader cache (`data/cache/shaders/shareable/45410828.{xsh,fbo.vk.xpso}`).
  - **XAudio1 (`XAUD`)** initialized cleanly (`Mac Studio Speakers: 6 ch, 48000 Hz, format 0x8120`) with 0 audio errors.
  - `dispatch_tolerance` (`NoopTrap`) caught **6 unregistered indirect call targets** (`0x82163E10`, `0x828ACBC8`, `0x823D9128`, `0x82382CE8`, `0x82389690`, `0x82897088`) — add these to `mercenaries2_manifest.toml` in Phase 4 to advance past the initial black frame into Bink FMVs / Title Screen.

### Phase 4: macOS ARM64 Bring-Up (Xenos Vulkan/MoltenVK) — COMPLETE
- [x] Completed 3-iteration `NoopTrap` registration loop in `recomp_build/mercenaries2_manifest.toml` (**11 newly registered indirect-call targets total**):
  - Iter 1 (6): `0x82163E10`, `0x828ACBC8`, `0x823D9128`, `0x82382CE8`, `0x82389690`, `0x82897088`
  - Iter 2 (3): `0x82731E88`, `0x8271C668`, `0x8278EE80`
  - Iter 3 (2): `0x82834C10`, `0x826FC5E0`
  - Final 70-second 3x (`3840x2160`) boot reached **0 `NoopTrap` hits** and **0 crashes**.
- [x] Applied Magna Carta II's 3x (`3840x2160`) scaling, 16x AF (`REX_ANISOTROPIC_OVERRIDE=5`), 60 FPS pacing (`REX_VSYNC=true`), smart `present_effect` (`bilinear` at >=3x, `fsr` below 3x), and `MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS=0` in `recomp_build/src/mercs2_app.h`.
- [x] Visually verified **Bink FMV playback** (`Pandemic.bik` / golden grenade intro — crystal clear, zero color/tiling corruption via SDK's `MakeUpToDateAndWatch` + untiled `k_8` bypass) and **Title Screen ("MERCENARIES 2: WORLD IN FLAMES / Press START button")** at native 3x (`3840x2160`) 4K.
- [x] Verified **FPS & frame pacing** via `MC2_GPU_PROFILE=1`: locked **60.0 FPS** (`120–121 frames/2s`, ~2.2–2.6 ms total GPU time) during intro/FMVs at 3x 4K; **44–60 FPS** (`draws_ms=4.11–5.67 ms`, `284 draw_calls`, `72 render_passes`, `rt_vram_mb=2498 MB`, `scaled_buf_mb=4608 MB`) on the 4K Title Screen.
- [x] Verified **persistent shader/pipeline cache** (`data/cache/shaders/shareable/45410828.{xsh,fbo.vk.xpso}` — **39/39** graphics pipelines replayed cleanly on boot), **SDL controller detection** (`slot 0`), and **XAudio1 (`XAUD`)** audio (`Mac Studio Speakers: 6 ch, 48000 Hz`).

### Phase 5: Native macOS Menu Bar, Vulkan ICD Wiring & `.app` Bundling — COMPLETE
- [x] Integrated native macOS AppKit menu bar (`recomp_build/src/macos_ui/mercenaries2_menu.{h,mm}`, compiled with `OBJCXX` + `-fobjc-arc`, linked `-framework AppKit -framework Cocoa`) wired in `Mercs2App::OnPostSetup` / `OnShutdown` (`Cmd+,` Settings, `Ctrl+Cmd+F` Fullscreen, VSync toggle, 1x–4x Resolution Scale cycle with smart `bilinear`/`fsr`, `Shift+F9` Metal HUD info bridge, Open Save/Logs folders).
- [x] Wired in-bundle Vulkan ICD (`recomp_build/src/macos_ui/vulkan_icd_setup.hpp`, with `kBundledIcdRelativePath` fixed to `Contents/Resources/vulkan/share/vulkan/icd.d/MoltenVK_icd.json`) in `Mercs2App::OnPreSetup`, plus bundle-relative `extracted/` & `logs/` auto-detection.
- [x] Packaged self-contained, ad-hoc-signed **`/Volumes/tb2/mercenaries2-mac/Mercenaries 2.app`** (`92M`) via `package_mercenaries2_app.sh` + `Info.plist` (`MC2_GPU_PROFILE=0` preserved untouched, `MTL_HUD_*`, `LSSupportsGameMode`/`GCSupportsGameMode`, `REX_DRAW_RESOLUTION_SCALE_X/Y=3`):
  - `codesign --verify --deep --strict`: **PASSED**
  - Mach-O closure gate (`otool -L` / `LC_RPATH`): **PASSED** (0 absolute non-system paths; `@executable_path` + `@executable_path/../Frameworks`)
  - `AppIcon.icns`: not present in `/tmp/m2_x360_prep` (skipped cleanly; generic icon until cover art is added)
- [x] Smoke-tested packaged `Mercenaries 2.app` (`logs/run_03_app_smoke.log`, `logs/run_03_app_smoke.png`): loaded bundled `libvulkan.1.dylib` + `libMoltenVK.dylib` cleanly with `VK_ICD_FILENAMES`/`VK_DRIVER_FILES` unset, replayed 39/39 Vulkan pipelines, initialized `Mac Studio Speakers` (6 ch, 48000 Hz) + controller slot 0, and rendered intro FMVs (`EA.bik`, `Pandemic.bik`) cleanly with 0 crashes.
