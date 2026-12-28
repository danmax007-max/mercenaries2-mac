# Mercenaries 2: World in Flames (Xbox 360 -> macOS ARM64) — Architecture Audit

> **PRIMARY Template (Read-Only):** `/Volumes/tb2/SWITCH 2/Magna Carta II`
> **Secondary Reference (Read-Only):** `/Volumes/tb2/fable 2` (`Fable2RecompMac`, `Fable2RecompMac-Data`, `rexglue-sdk-src`)
> **Target Workspace:** `/Volumes/tb2/mercenaries2-mac` (all large builds/caches stay on `/Volumes/tb2`)
> **Host Toolchain:** Apple Clang 21.0.0 (`arm64-apple-darwin27.3.0`), CMake 4.5.1 (`/opt/homebrew/bin/cmake`), Ninja 1.13.2 (`/opt/homebrew/bin/ninja`), Xcode (`/Applications/Xcode.app/Contents/Developer`), Python 3.

---

## 1. ReXGlue SDK Setup (Primary: Magna Carta II vs. Secondary: Fable 2)

| Item | Primary: Magna Carta II (Read-Only) | Secondary: Fable 2 (Read-Only) |
|---|---|---|
| SDK Source | `/Volumes/tb2/SWITCH 2/Magna Carta II/tools/rexglue-sdk` | `/Volumes/tb2/fable 2/rexglue-sdk-src` |
| Base Commit / Tag | `546a082` (`Release v0.10.1`) + `magnacarta2_sdk_final_60fps.patch` + `magnacarta2_moltenvk_final_60fps.patch` | `bd833a2a` (`tag: v0.10.1` / `0.10.0.24-dev.gbd833a2`) |
| Pre-Built Install Prefix (`REXSDK`) | `/Volumes/tb2/SWITCH 2/Magna Carta II/tools/rexglue-sdk/out/install/mac-arm64` | `/Volumes/tb2/fable 2/rexglue-sdk-src/out/install/mac-arm64` |
| ReXGlue CLI | `.../tools/rexglue-sdk/out/install/mac-arm64/bin/rexglue` | `.../rexglue-sdk-src/out/install/mac-arm64/bin/rexglue` |
| Runtime & GPU Dylibs | `librexruntime.dylib` (10.9 MB), `librexgpu-xenos.dylib` (5.1 MB), `libTracyClient.dylib` (314 KB), `libvulkan.1.dylib` (1.4.357), `libMoltenVK.dylib` (1.4.3 patched) | Same core dylibs + `libSDL3.a`, `libxxhash.a`, `libfmt.a`, `libspdlog.a`, `libavcodec.a`, `libavutil.a`, `libmspack.a`, `libo1heap.a` |
| Unique SDK Features | 60 FPS pacing, EDRAM transfer optimizations, Bink/FMV `k_8` watch & hash fixes, `macos_menu.h`/`.mm`, `ToggleSettingsOverlay()`, `xam_content` UTF-8 fix, recursive input mutex, patched MoltenVK | Unmodified `bd833a2a` install; Fable 2 uses custom native renderer (`plume` + `XenosRecomp`) |

### Integration Recommendation
- **Primary SDK prefix:** Point `CMAKE_PREFIX_PATH` / `REXSDK` directly (read-only) at:
  ```bash
  export REXSDK="/Volumes/tb2/SWITCH 2/Magna Carta II/tools/rexglue-sdk/out/install/mac-arm64"
  ```
  This immediately gives Mercenaries 2 all of Magna Carta II's macOS ARM64 Vulkan/MoltenVK optimizations, 60 FPS pacing, EDRAM/FMV fixes, native macOS menu bar, and stability fixes without touching either reference directory.
- **Note on Mercenaries 2-specific SDK patches:** If Mercenaries 2 later needs custom SDK edits (e.g., XAudio1/XMA or EA/Xbox Live stubs), clone a fresh copy of `rexglue-sdk` into `/Volumes/tb2/mercenaries2-mac/tools/rexglue-sdk`, apply `magnacarta2_sdk_final_60fps.patch` + `magnacarta2_moltenvk_final_60fps.patch`, and build there. **Never** modify `/Volumes/tb2/SWITCH 2/Magna Carta II` or `/Volumes/tb2/fable 2`.
- **Pre-Built Extraction / Inspection Tools (Read-Only):**
  - ISO extractor: `/Volumes/tb2/fable 2/Fable2RecompMac/out/sdk_tools/extract <iso> <out_dir>`
  - Decrypted XEX dumper: `/Volumes/tb2/fable 2/Fable2RecompMac/out/sdk_tools/dump <game_dir> <base_hex> <size_hex> <out>`

---

## 2. CMake / Ninja Configuration & Compiler/Linker Flags (Magna Carta II Template)

Reference files:
- `/Volumes/tb2/SWITCH 2/Magna Carta II/recomp_build/CMakeLists.txt`
- `/Volumes/tb2/SWITCH 2/Magna Carta II/recomp_build/CMakePresets.json`
- `/Volumes/tb2/SWITCH 2/Magna Carta II/recomp_build/magnacarta2_manifest.toml`

### Build System & Presets
- **CMake >= 3.25**, **Ninja**, **C++23** (`CMAKE_CXX_STANDARD 23`, `CMAKE_CXX_STANDARD_REQUIRED ON`).
- **Preset (`mac-arm64-release`):**
  - `CMAKE_C_COMPILER=clang`, `CMAKE_CXX_COMPILER=clang++`
  - `CMAKE_OSX_ARCHITECTURES=arm64`
  - `CMAKE_C_FLAGS="-march=armv8-a"`, `CMAKE_CXX_FLAGS="-march=armv8-a"`
  - `CMAKE_BUILD_TYPE=Release` (`-O3 -DNDEBUG`; `RelWithDebInfo` uses `-O2 -g -DNDEBUG`)
  - `binaryDir`: `${sourceDir}/out/build/${presetName}`
- **Target Wiring (`CMakeLists.txt`):**
  ```cmake
  include(generated/rexglue.cmake)
  add_executable(mercenaries2
      src/main.cpp
      src/dispatch_tolerance.cpp
      src/crash_diag.cpp
  )
  rexglue_setup_target(mercenaries2 GPU_PLUGINS xenos)
  ```
- **Compile-Time Optimization (from Fable 2 secondary reference):**
  Apply `-O0 -fno-global-isel` and `SKIP_PRECOMPILE_HEADERS ON` to `generated/default/mercenaries2_register.cpp` so Clang's GlobalISel Localizer does not stall for 10+ minutes on the startup function registration table.
- **RPATH & Staging (`rexglue_helpers.cmake`):**
  - `INSTALL_RPATH "@executable_path"`, `BUILD_WITH_INSTALL_RPATH ON`.
  - Automatically stages `librexruntime.dylib`, `libTracyClient.dylib`, `librexgpu-xenos.dylib`, and `vulkan/{lib/libvulkan.1.dylib, lib/libMoltenVK.dylib, share/vulkan/icd.d/MoltenVK_icd.json}` next to the executable.

---

## 3. Graphics, Resolution Scaling, 60 FPS Pacing, EDRAM & FMV Optimizations

### A. MoltenVK & Metal Backend Config (Magna Carta II)
- **Patched MoltenVK (`magnacarta2_moltenvk_final_60fps.patch`):**
  1. `MVKCommandBuffer.mm`: relaxes `_isRenderingEntireAttachment` check (`extent.width > 0 && extent.height > 0`) for partial/scaled render areas.
  2. `MVKPipeline.mm`: silences thousands/sec `"Metal does not support disabling primitive restart"` warning spam, and guards unsupported-blend warnings with `&& pCA->blendEnable`.
- **Runtime Environment (`OnPreSetup` + `Info.plist` `LSEnvironment`):**
  - `MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS=0` (offloads Vulkan->Metal encoding off the GPU command processor thread).
  - `VK_ICD_FILENAMES` / `VK_DRIVER_FILES` pinned to `<App>/Contents/Resources/vulkan/share/vulkan/icd.d/MoltenVK_icd.json` when running from `.app` bundle (avoids dual-MoltenVK conflicts).
  - `MTL_HUD_ENABLED=1`, `MTL_HUD_SCALE=0.08`, `MTL_HUD_ELEMENTS=fps,gputime`, `MTL_HUD_OPACITY=0.65`, `MTL_HUD_ALIGNMENT=topleft` (live toggleable with `Shift+F9`).

### B. 3x (4K) Internal Resolution Scaling & Present Effect
- Configured in `OnPreSetup` (`magnacarta2_app.h`) via environment variables / cvars:
  - `REX_DRAW_RESOLUTION_SCALE_X=3`, `REX_DRAW_RESOLUTION_SCALE_Y=3` (overridable via `REX_RESOLUTION_SCALE` or CLI `--draw_resolution_scale_x=2 --draw_resolution_scale_y=2`).
  - `REX_ANISOTROPIC_OVERRIDE=5` (16x AF), `REX_VSYNC=true`.
  - Smart `present_effect` selection: uses `"bilinear"` when `scale >= 3x` (already 3840x2160+ 1:1, skipping an expensive 4K FSR/CAS pass), and `"fsr"` below 3x.

### C. 60 FPS Frame Pacing & Command Processor Throughput
- **Swapchain pacing (`CommandProcessor::ExecutePacketType3_XE_SWAP`):** When `vsync` is enabled, clamps frame interval to `kFrameInterval = 16,666,667 ns` (60.0 FPS) using `std::chrono::steady_clock` with catch-up clamp so stutter doesn't burst frames.
- **Occlusion query stall elimination:** New `execute_unclipped_draw_vs_on_cpu` cvar (default on) + `--occlusion_query_enable=false` eliminates GPU occlusion-query stalls in command processing.
- **GPU Profiling Spans:** `MC2_GPU_PROFILE=0/1` gates per-scope Vulkan timestamp queries (`kDraws`, `kResolves`, `kEdramCopy`, `kEdramCopyImg`, `kEdramDump`, plus presenter GPU timestamps in `vulkan_presenter.cpp`).

### D. EDRAM Transfer Optimizations (`src/graphics/vulkan/render_target_cache.cpp`)
- **Direct Host Resolve (`direct_host_resolve` / `TryResolveCopyDirectly`):** Resolves scaled render targets directly into `VulkanTextureCache` without a round-trip through guest EDRAM/shared memory.
- **Full-Overwrite Detection (`full_overwrite_extent`):** When EDRAM transfers completely cover a destination render target starting at `(0,0)`, transitions with `LOAD_OP_DONT_CARE` instead of loading stale tile memory (huge win on Apple Silicon TBDR GPUs).
- **Scaled Transfer & Dump Math:** Properly multiplies EDRAM tile dimensions and transfer rectangles by `draw_resolution_scale_x()` / `draw_resolution_scale_y()`, plus `CmdVkCopyImage` fast-path (`kEdramCopyImg`) and SPIR-V `GLSLstd450FClamp` (instead of `NClamp` / `precise::clamp`) in pixel shader `PWLGammaToLinear` / `LinearToPWLGamma` + vectorized texture sign/gamma conversion.

### E. FMV (Bink Video) Color & Flicker Handling (`src/graphics/pipeline/texture/cache.cpp`)
- **Race-Free Streaming Uploads (`PrepareTextureLoad`):** Calls `texture.MakeUpToDateAndWatch(global_lock)` **before** `RequestRanges` protects and uploads memory ranges, preventing lost guest CPU writes when Bink streams new Y/U/V video frames every vblank (eliminates FMV flicker/stutter).
- **Untiled `k_8` Fast Path (`CommitPreparedTextureLoad`):** Bypasses `XXH3_64bits` content-hash deduplication for untiled 8-bit textures (`!texture_key.tiled && texture_key.format == xenos::TextureFormat::k_8`, which are Bink's Y/U/V planes), while keeping `XXH3_64bits` hashing for all other textures to avoid redundant uploads.

### F. Secondary Reference Additions (from Fable 2, Optional/Additive)
- **Persistent `VkPipelineCache` + `vk_pso_descriptors.bin` (`PSO1` manifest):** Stored off-SSD in `/Volumes/tb2/mercenaries2-mac/data` (optionally symlinked from `~/Library/Application Support/Mercenaries2Mac`) with atomic `.tmp`+rename saves and 2–4 async startup replay workers (`src/gpu/device.cpp`, `pipeline_cache.cpp`).
- **64-Stripe FIFO `Rtl*CriticalSection` Shim (`src/critical_sections.cpp`):** Available if Mercenaries 2 hits lock-starvation deadlocks between game/worker threads under SDK auto-reset events.

---

## 4. Runtime Shims, Diagnostics, Native macOS Menu Bar & `.app` Bundling

### Runtime Shims (Magna Carta II `recomp_build/src/`)
1. **`src/magnacarta2_app.h` (`ReXApp` subclass):**
   - Auto-detects `.app` bundle execution (`Contents/MacOS`), resolves `extracted/` relative to bundle parent or `/Volumes/tb2/...`, puts config in `~/Library/Application Support/<App>/` and logs in `~/Library/Logs/<App>/`.
   - Sets up `VK_ICD_FILENAMES`, `MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS=0`, 3x scale defaults, and `present_effect`.
   - `OnPostLoadXexImage()`: hook for writable `.data` runtime patches (if needed).
   - `OnCreateDialogs()`: sets window title and installs native macOS menu bar (`rex::ui::InstallMacOSMenuBar`).
2. **`src/crash_diag.cpp`:** Installs POSIX `SIGSEGV`/`SIGBUS`/`SIGABRT` handlers + `rex::arch::ExceptionHandler` fallback to write `crash_diag.log` backtraces and cleanly exit instead of spinning.
3. **`src/dispatch_tolerance.cpp`:** Overrides `rex::runtime::ResolveIndirectFunction` to tolerate unregistered indirect function-pointer calls via a deduplicating `NoopTrap` that logs unique `(target, lr)` pairs to `dispatch_tolerance.log` (invaluable during early bring-up to collect missed vtable/function pointers for `<game>_manifest.toml`).
4. **SDK Stability Fixes already in Magna Carta II's SDK:**
   - `xam_content.cpp`: fixes dangling `std::string_view` causing async `Invalid UTF-8` crashes on `save0:\` creation.
   - `input_system.h`/`.cpp`: uses `std::recursive_mutex` for controller thread safety.

### Native macOS Menu Bar & Settings Menu (`rex/ui/macos_menu.h` + `macos_menu.mm`)
- Compiled with `-fobjc-arc`, linked against `Cocoa` / `CoreFoundation`.
- Provides native AppKit menu bar:
  - **App Menu:** About, **Settings… (`Cmd+,`)** -> calls `ReXApp::ToggleSettingsOverlay()` (ImGui `SettingsDialog` backed by `config_path_`), Services, Hide/Hide Others/Show All, Quit (`Cmd+Q`).
  - **View Menu:** Toggle Fullscreen (`Ctrl+Cmd+F`), Toggle VSync (live cvar toggle), Show/Hide Metal HUD info (`Shift+F9`).
  - **Game Menu:** Open Save Data Folder, Open Logs Folder (in Finder via `NSWorkspace`).
  - **Window Menu:** Minimize (`Cmd+M`), Zoom, Close (`Cmd+W`).

### `.app` Bundle Structure & `.command` Launcher (Magna Carta II)
- **Self-contained bundle (`Magna Carta II.app`):**
  - `Contents/MacOS/`: main executable + `librexruntime.dylib`, `librexgpu-xenos.dylib`, `libTracyClient.dylib`
  - `Contents/Frameworks/`: `libvulkan.1.dylib`, `libMoltenVK.dylib`
  - `Contents/Resources/`: `AppIcon.icns`, `vulkan/share/vulkan/icd.d/MoltenVK_icd.json`
  - `Contents/Info.plist`: `LSMinimumSystemVersion=14.0`, `NSHighResolutionCapable=true`, `LSSupportsGameMode=true`, `GCSupportsGameMode=true`, `LSApplicationCategoryType=public.app-category.games`, and `LSEnvironment` (`MTL_HUD_*`, `MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS=0`, `REX_DRAW_RESOLUTION_SCALE_X/Y=3`).
  - Ad-hoc signed (`codesign --force --deep --sign -`).
- **Quick Terminal Launcher (`play_magna_carta_2_recomp.command`):** Exports `MTL_HUD_*` and `MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS=0` and `exec`s the binary from `recomp_build/out/build/mac-arm64-release` with `--game_data_root`, `--draw_resolution_scale_x/y`, `--present_effect`, `--anisotropic_override=5`, `--vsync=true`.
- **Icon Generation (from Fable 2):** `sips` (16..512 @1x/@2x) + `iconutil -c icns` -> `AppIcon.icns`.

---

## 5. Scaffolded Workspace Layout (`/Volumes/tb2/mercenaries2-mac`)

Mirrors **Magna Carta II** as the primary structure, with optional Fable 2 data/tool directories preserved:

```text
/Volumes/tb2/mercenaries2-mac/
├── ARCHITECTURE_AUDIT.md      # This audit (Magna Carta II primary + Fable 2 secondary)
├── PROGRESS.md                # Phase tracker
├── XEX_ANALYSIS.md            # Phase 2 XEX & import analysis (owned by @xex-analyst)
├── extracted/                 # Extracted ISO files (55 files, 6.32 GB, default.xex)
├── recomp_build/              # Primary ReXGlue CMake project root (Magna Carta II layout)
│   ├── analysis/              # Investigation notes & shader/dispatch logs
│   ├── generated/             # ReXGlue codegen output (EMPTY — paused after Phase 2)
│   ├── out/                   # Ninja build trees (out/build/mac-arm64-release)
│   └── src/                   # main.cpp, mercs2_app.h, crash_diag.cpp, dispatch_tolerance.cpp
├── data/                      # Persistent off-SSD caches (vk_pipeline_cache.bin, vk_pso_descriptors.bin)
├── assets/                    # Optional staging (game/, update/)
├── cmake/                     # Optional CMake helpers
├── docs/                      # Port documentation
├── tools/                     # Local scripts, icon generator, optional SDK/launcher tools
└── thirdparty/                # Reserved for optional third-party libs (e.g., dlmalloc)
```
