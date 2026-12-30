// mercenaries2 - ReXGlue Recompiled Project (Phase 5: Native macOS UI & .app Bundle)
//
// - Writable VFS cache: partition (cache:\$cache$\) backed by /Volumes/tb2/mercenaries2-mac/data/cache
// - Writable profile/save user_data_root under /Volumes/tb2/mercenaries2-mac/data/user
// - In-bundle MoltenVK ICD wiring (OnPreSetup)
// - Native macOS AppKit menu bar (OnPostSetup / OnShutdown)
// - Crash diagnostics + indirect dispatch tolerance

#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#if defined(__APPLE__) || defined(__unix__)
#include <sys/mman.h>
#include <unistd.h>
#endif

#include <rex/audio/nop/nop_audio_system.h>
#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/filesystem/devices/host_path_device.h>
#include <rex/filesystem/vfs.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/rex_app.h>

#include "macos_ui/mercenaries2_menu.h"
#include "macos_ui/vulkan_icd_setup.hpp"

// Guest 60 FPS unlock: override weak generated symbol `sub_82571890` (SetFramePacing on
// frame controller 0x8365F980, writing vblank target [obj+11528], flag [obj+11532], dirty
// bit [obj+11544]). Pandemic's embedded preset "Loose Hybrid 30" passes r4=2 (60 Hz / 2 =
// 30 FPS). Clamping requested targets > 1 down to 1 unlocks 60 FPS while keeping
// video_mode_refresh_rate=60 and REX_VSYNC=true intact. Because this is a strong hook
// overriding the weak symbol in generated/default/mercenaries2_recomp.82.cpp, codegen
// regeneration will not overwrite it. Set MERCS2_LOCK_30FPS=1 to restore original pacing.
REX_EXTERN(__imp__sub_82571890);
REX_HOOK_RAW(sub_82571890) {
  static const bool lock_30fps = [] {
    const char* v = std::getenv("MERCS2_LOCK_30FPS");
    return v && v[0] == '1';
  }();

  const uint32_t obj = ctx.r3.u32;
  const uint32_t requested_target = ctx.r4.u32;
  const uint32_t flag = ctx.r5.u8;

  if (!lock_30fps && requested_target > 1u) {
    ctx.r4.u64 = 1u;
  }

  static std::atomic<uint32_t> log_count{0};
  const uint32_t n = log_count.fetch_add(1, std::memory_order_relaxed) + 1;
  if (n <= 8) {
    REXLOG_INFO(
        "Mercs2App: SetFramePacing(obj=0x{:08X}, target={} -> {}, flag={}) [MERCS2_LOCK_30FPS={}]",
        obj, requested_target, ctx.r4.u32, flag, lock_30fps ? 1 : 0);
  }

  __imp__sub_82571890(ctx, base);

  // 3D shadow reach: MERCS2_SHADOW_DIST=<float> (default 30.0f = 3x stock, clamped [5.0, 100.0];
  // set MERCS2_SHADOW_DIST=10 for stock 10.0f). Renderer singleton *0x82DE7A20 stores
  // ShadowBaseDistance at +11200 (+0x2BC0), initialized to 10.0f by the constructor and updated by
  // SetShadowBaseDistance (sub_82318038). Reads/logs the live transition once after renderer init.
  {
    constexpr uint32_t kRendererMgrPtrVA = 0x82DE7A20;
    constexpr uint32_t kShadowBaseDistOffset = 11200;  // 0x2BC0
    const uint32_t mgr = REX_LOAD_U32(kRendererMgrPtrVA);
    if (mgr != 0) {
      static const float shadow_dist_target = [] {
        const char* v = std::getenv("MERCS2_SHADOW_DIST");
        if (!v || !v[0]) return 30.0f;
        char* end = nullptr;
        float parsed = std::strtof(v, &end);
        if (end == v || parsed <= 0.0f) return 30.0f;
        return std::clamp(parsed, 5.0f, 100.0f);
      }();
      static std::atomic<bool> logged_shadow_dist{false};
      const uint32_t raw_cur = REX_LOAD_U32(mgr + kShadowBaseDistOffset);
      float cur_dist = 0.0f;
      std::memcpy(&cur_dist, &raw_cur, sizeof(float));
      const bool apply_override = (shadow_dist_target != 10.0f);
      if (apply_override) {
        uint32_t raw_new = 0;
        std::memcpy(&raw_new, &shadow_dist_target, sizeof(float));
        REX_STORE_U32(mgr + kShadowBaseDistOffset, raw_new);
      }
      if (!logged_shadow_dist.exchange(true, std::memory_order_relaxed)) {
        if (apply_override) {
          REXLOG_INFO(
              "Mercs2App: ShadowBaseDistance [*0x{:08X}+0x2BC0] (mgr=0x{:08X}): {:.2f} -> {:.2f} "
              "(set MERCS2_SHADOW_DIST=10 for stock)",
              kRendererMgrPtrVA, mgr, cur_dist, shadow_dist_target);
          std::fprintf(stderr,
                       "[mercs2] ShadowBaseDistance (mgr=0x%08X): %.2f -> %.2f "
                       "(set MERCS2_SHADOW_DIST=10 for stock)\n",
                       mgr, cur_dist, shadow_dist_target);
        } else {
          REXLOG_INFO(
              "Mercs2App: ShadowBaseDistance [*0x{:08X}+0x2BC0] (mgr=0x{:08X}): stock {:.2f}",
              kRendererMgrPtrVA, mgr, cur_dist);
        }
      }
    }
  }
}

// Keep MERCS2_SHADOW_DIST active if a level script invokes SetShadowBaseDistance (sub_82318038).
REX_EXTERN(__imp__sub_82318038);
REX_HOOK_RAW(sub_82318038) {
  __imp__sub_82318038(ctx, base);
  static const float shadow_dist_target = [] {
    const char* v = std::getenv("MERCS2_SHADOW_DIST");
    if (!v || !v[0]) return 30.0f;
    char* end = nullptr;
    float parsed = std::strtof(v, &end);
    if (end == v || parsed <= 0.0f) return 30.0f;
    return std::clamp(parsed, 5.0f, 100.0f);
  }();
  if (shadow_dist_target != 10.0f) {
    const uint32_t mgr = REX_LOAD_U32(0x82DE7A20);
    if (mgr != 0) {
      uint32_t raw_new = 0;
      std::memcpy(&raw_new, &shadow_dist_target, sizeof(float));
      REX_STORE_U32(mgr + 11200, raw_new);
    }
  }
}

// Defense-in-depth NULL guards for PalSoundEngineXenon (vtable 0x82076268, singleton 0x82E7D800).
// If host audio init fails (or MERCS2_NOP_AUDIO=1 is used), [PalSoundEngineXenon + 516] remains
// NULL; these 5 vtable methods (+36..+52) dereference [r3 + 516] without a NULL check (crashing
// at guest 0x00000150 in sub_82835400 during Mission 1 load).
namespace mercs2_audio_guard {
inline bool IsSoundEngineDriverNull(PPCContext& ctx, uint8_t* base, const char* fn_name) {
  if (ctx.r3.u32 == 0 || REX_LOAD_U32(ctx.r3.u32 + 516) == 0) {
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true, std::memory_order_relaxed)) {
      REXLOG_WARN(
          "Mercs2App: PalSoundEngineXenon NULL driver guard triggered in {} (this=0x{:08X}, "
          "lr=0x{:08X}); returning cleanly",
          fn_name, ctx.r3.u32, static_cast<uint32_t>(ctx.lr));
    }
    return true;
  }
  return false;
}
}  // namespace mercs2_audio_guard

REX_EXTERN(__imp__sub_828353B0);
REX_HOOK_RAW(sub_828353B0) {
  if (mercs2_audio_guard::IsSoundEngineDriverNull(ctx, base, "sub_828353B0")) {
    ctx.r3.s64 = 0;
    return;
  }
  __imp__sub_828353B0(ctx, base);
}

REX_EXTERN(__imp__sub_828353C8);
REX_HOOK_RAW(sub_828353C8) {
  if (mercs2_audio_guard::IsSoundEngineDriverNull(ctx, base, "sub_828353C8")) {
    ctx.r3.s64 = 0;
    return;
  }
  __imp__sub_828353C8(ctx, base);
}

REX_EXTERN(__imp__sub_828353E8);
REX_HOOK_RAW(sub_828353E8) {
  if (mercs2_audio_guard::IsSoundEngineDriverNull(ctx, base, "sub_828353E8")) {
    ctx.r3.s64 = 0;
    return;
  }
  __imp__sub_828353E8(ctx, base);
}

REX_EXTERN(__imp__sub_82835400);
REX_HOOK_RAW(sub_82835400) {
  if (mercs2_audio_guard::IsSoundEngineDriverNull(ctx, base, "sub_82835400")) {
    ctx.r3.s64 = 0;
    return;
  }
  __imp__sub_82835400(ctx, base);
}

REX_EXTERN(__imp__sub_82835418);
REX_HOOK_RAW(sub_82835418) {
  if (mercs2_audio_guard::IsSoundEngineDriverNull(ctx, base, "sub_82835418")) {
    ctx.r3.s64 = 0;
    return;
  }
  __imp__sub_82835418(ctx, base);
}

namespace mercs2_diag {
void InstallFallbackExceptionHandler();
void UninstallFallbackExceptionHandler();
}  // namespace mercs2_diag

class Mercs2App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Mercs2App>(
        new Mercs2App(ctx, "mercenaries2", PPCImageConfig));
  }

  void OnConfigurePaths(rex::PathConfig& paths) override {
    const std::filesystem::path workspace = ResolveWorkspaceFolder();
    std::error_code ec;

    if (paths.game_data_root.empty()) {
      const auto extracted = workspace / "extracted";
      if (std::filesystem::is_directory(extracted, ec)) {
        paths.game_data_root = extracted;
      }
    }

    if (paths.user_data_root.empty() ||
        rex::cvar::GetFlagSource("user_data_root") == rex::cvar::Source::kDefault) {
      paths.user_data_root = workspace / "data" / "user";
    }
    if (paths.cache_root.empty() ||
        rex::cvar::GetFlagSource("cache_root") == rex::cvar::Source::kDefault) {
      paths.cache_root = workspace / "data" / "cache";
    }
    if (paths.update_data_root.empty() ||
        rex::cvar::GetFlagSource("update_data_root") == rex::cvar::Source::kDefault) {
      paths.update_data_root = workspace / "data" / "update";
    }

    if (mercenaries2::vulkan_icd::IsRunningFromAppBundle()) {
      if (const char* home = std::getenv("HOME"); home && home[0]) {
        paths.config_path = std::filesystem::path(home) / "Library" / "Application Support" /
                            "Mercenaries 2" / "mercenaries2.toml";
      }
    }

    std::filesystem::create_directories(paths.user_data_root, ec);
    std::filesystem::create_directories(paths.cache_root, ec);
    std::filesystem::create_directories(paths.cache_root / "$cache$", ec);
    std::filesystem::create_directories(paths.update_data_root, ec);
  }

  void OnConfigureLogging(rex::LogConfig& config) override {
    if (mercenaries2::vulkan_icd::IsRunningFromAppBundle()) {
      const std::filesystem::path workspace = ResolveWorkspaceFolder();
      std::error_code ec;
      if (!workspace.empty() && std::filesystem::is_directory(workspace, ec)) {
        config.log_dir = workspace / "logs";
        std::filesystem::create_directories(config.log_dir, ec);
      } else if (const char* home = std::getenv("HOME"); home && home[0]) {
        config.log_dir = std::filesystem::path(home) / "Library" / "Logs" / "Mercenaries 2";
      }
    }
  }

  void OnPreSetup(rex::RuntimeConfig& config) override {
    if (config.gpu_plugin.empty()) {
      config.gpu_plugin = "xenos";
    }
    if (const char* v = std::getenv("MERCS2_NOP_AUDIO"); v && v[0] == '1') {
      config.audio_factory = rex::audio::nop::NopAudioSystem::Create;
    }

#if defined(__APPLE__)
    // Before any Vulkan init: point the loader at the bundled MoltenVK ICD
    // (or build-tree vulkan/ fallback).
    mercenaries2::vulkan_icd::SetupVulkanIcd();

    if (const char* v = std::getenv("MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS"); !v || !v[0]) {
      setenv("MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS", "0", 1);
    }

    setenv("REX_ANISOTROPIC_OVERRIDE", "5", 0);
    setenv("REX_VSYNC", "true", 0);
    setenv("REX_PRESENT_EFFECT", "cas", 0);
    setenv("REX_PRESENT_CAS_ADDITIONAL_SHARPNESS", "0.35", 0);

    // Phase 6A: Keep FBO render target path (FSI causes tile corruption at 3x on MoltenVK 1.4.3)
    // and keep readback_resolve off (fast causes rainbow corruption on FBO).
    // Keep occlusion queries on 1000-sample fallback, allow invalid fetch constants, and preserve
    // clear_memory_page_state; all remain overridable via env vars or CLI flags.
    setenv("REX_RENDER_TARGET_PATH_VULKAN", "fbo", 0);
    setenv("REX_OCCLUSION_QUERY_ENABLE", "false", 0);
    setenv("REX_GPU_ALLOW_INVALID_FETCH_CONSTANTS", "true", 0);
    setenv("REX_CLEAR_MEMORY_PAGE_STATE", "true", 0);
    // Mercenaries 2 PgWaterHeightMapFP renders ocean height (~ -29.5) into k_16_16 [-32..+32].
    // Without full-range SNORM16, R16G16_SNORM clamps -29.5 to -1.0, projecting the ocean 170m
    // up into the sky.
    setenv("REX_SNORM16_RENDER_TARGET_FULL_RANGE", "true", 0);
#endif
  }

  // Runs after SetupPresentation() has loaded librexgpu-xenos.dylib (so GPU cvars are
  // registered and have already replayed config TOML, REX_* env vars, and CLI flags),
  // and before ConstructRuntime() starts the CommandProcessor / TextureCache.
  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults,
      std::function<void(rex::PathConfig)> resume) override {
    (void)resume;
#if defined(__APPLE__)
    constexpr int kDefaultScale = 2;

    auto parse_env_scale = [](const char* env_name) -> int {
      const char* v = std::getenv(env_name);
      if (!v || !v[0]) return -1;
      char* end = nullptr;
      long parsed = std::strtol(v, &end, 10);
      if (end == v || parsed < 1) return -1;
      return static_cast<int>(std::clamp<long>(parsed, 1, 8));
    };

    const bool has_shared_flag =
        rex::cvar::GetFlagSource("resolution_scale") != rex::cvar::Source::kDefault;
    int shared_scale = -1;
    if (has_shared_flag) {
      shared_scale = std::clamp<int>(rex::cvar::Query<int32_t>("resolution_scale"), 1, 8);
    } else {
      // Legacy shorthand alias supported alongside REX_RESOLUTION_SCALE.
      shared_scale = parse_env_scale("REX_DRAW_RESOLUTION_SCALE");
    }

    const int fallback_scale = (shared_scale > 0) ? shared_scale : kDefaultScale;
    bool applied_startup_default = false;

    if (rex::cvar::GetFlagSource("draw_resolution_scale_x") == rex::cvar::Source::kDefault) {
      rex::cvar::SetFlagByName("draw_resolution_scale_x", std::to_string(fallback_scale));
      applied_startup_default = true;
    }
    if (rex::cvar::GetFlagSource("draw_resolution_scale_y") == rex::cvar::Source::kDefault) {
      rex::cvar::SetFlagByName("draw_resolution_scale_y", std::to_string(fallback_scale));
      applied_startup_default = true;
    }

    // Both flags have kRequiresRestart, but CommandProcessor has not initialized yet, so
    // these values take effect immediately on this launch.
    if (applied_startup_default) {
      rex::cvar::ClearPendingRestartFlags();
    }

    const int effective_x =
        std::max(1, static_cast<int>(rex::cvar::Query<int32_t>("draw_resolution_scale_x")));
    const int effective_y =
        std::max(1, static_cast<int>(rex::cvar::Query<int32_t>("draw_resolution_scale_y")));

    if (rex::cvar::GetFlagSource("present_effect") == rex::cvar::Source::kDefault) {
      rex::cvar::SetFlagByName("present_effect", "cas");
    }
    if (rex::cvar::GetFlagSource("present_cas_additional_sharpness") ==
        rex::cvar::Source::kDefault) {
      rex::cvar::SetFlagByName("present_cas_additional_sharpness", "0.35");
    }

    REXLOG_INFO(
        "Mercs2App: Effective draw_resolution_scale={}x{}, present_effect={} (cas_sharp={:.2f})",
        effective_x, effective_y, rex::cvar::GetFlagByName("present_effect"),
        rex::cvar::Query<double>("present_cas_additional_sharpness"));
#endif
    return defaults;
  }

  void OnPostSetup() override {
    mercs2_diag::InstallFallbackExceptionHandler();

    // Mount writable VFS cache: partition (cache:\$cache$\) for Pandemic's Pangea engine.
    // ReXGlue SDK intentionally skips registering cache: by default; Mercenaries 2 uses
    // cache:\$cache$\ for streaming/scratch data.
    if (auto* rt = runtime()) {
      if (auto* vfs = rt->file_system()) {
        const std::filesystem::path host_cache =
            cache_root().empty()
                ? std::filesystem::path("/Volumes/tb2/mercenaries2-mac/data/cache")
                : cache_root();
        std::error_code ec;
        std::filesystem::create_directories(host_cache / "$cache$", ec);

        constexpr const char* kCacheDevicePath = "\\Device\\Mercs2Cache";
        auto cache_device = std::make_unique<rex::filesystem::HostPathDevice>(
            kCacheDevicePath, host_cache, /*read_only=*/false, /*allow_share_delete=*/true);
        if (cache_device->Initialize() && vfs->RegisterDevice(std::move(cache_device))) {
          vfs->RegisterSymbolicLink("cache:", kCacheDevicePath);
          REXLOG_INFO("Mercs2App: Mounted writable VFS cache: -> {} ({})", kCacheDevicePath,
                      host_cache.string());
          std::fprintf(stderr, "[mercs2] Mounted writable VFS cache: -> %s\n",
                       host_cache.string().c_str());
        } else {
          REXLOG_WARN("Mercs2App: Failed to mount writable VFS cache: at {}",
                      host_cache.string());
          std::fprintf(stderr, "[mercs2] WARNING: Failed to mount VFS cache: at %s\n",
                       host_cache.string().c_str());
        }
      }

      // Helper to safely patch read-only guest .rdata bytes in-place (with mprotect).
      auto patch_guest_rdata = [&](uint32_t va, const char* expected, const char* replacement,
                                   size_t len) -> bool {
        auto* mem = rt->memory();
        if (!mem) return false;
        auto* ptr = mem->TranslateVirtual<uint8_t*>(va);
        if (!ptr || std::memcmp(ptr, expected, len) != 0) return false;
#if defined(__APPLE__) || defined(__unix__)
        const size_t page_sz = static_cast<size_t>(sysconf(_SC_PAGESIZE));
        const uintptr_t start = reinterpret_cast<uintptr_t>(ptr) & ~(page_sz - 1);
        const uintptr_t end =
            (reinterpret_cast<uintptr_t>(ptr) + len + page_sz - 1) & ~(page_sz - 1);
        if (mprotect(reinterpret_cast<void*>(start), end - start, PROT_READ | PROT_WRITE) != 0) {
          return false;
        }
        std::memcpy(ptr, replacement, len);
        mprotect(reinterpret_cast<void*>(start), end - start, PROT_READ);
#else
        std::memcpy(ptr, replacement, len);
#endif
        return true;
      };

      // QoL 1: Permanent intro skip (default-on). Flips PlayIntroMovies default '1' -> '0' at
      // VA 0x820CE252 (" PlayIntroMovies    1 ") in guest .rdata.
      // Opt out with MERCS2_PLAY_INTROS=1 or MERCS2_SKIP_INTROS=0.
      const char* play_intros_env = std::getenv("MERCS2_PLAY_INTROS");
      const char* skip_intros_env = std::getenv("MERCS2_SKIP_INTROS");
      const bool restore_intros =
          (play_intros_env && play_intros_env[0] == '1') ||
          (skip_intros_env && skip_intros_env[0] == '0');
      if (!restore_intros) {
        constexpr uint32_t kPlayIntroMoviesDefaultByteVA = 0x820CE252;
        if (patch_guest_rdata(kPlayIntroMoviesDefaultByteVA, "1", "0", 1)) {
          REXLOG_INFO(
              "Mercs2App: Intro skip active (PlayIntroMovies at 0x{:08X} '1' -> '0'; "
              "set MERCS2_PLAY_INTROS=1 to restore)",
              kPlayIntroMoviesDefaultByteVA);
          std::fprintf(
              stderr,
              "[mercs2] Intro skip active (PlayIntroMovies '1' -> '0'; set MERCS2_PLAY_INTROS=1 "
              "to restore)\n");
        } else {
          REXLOG_WARN("Mercs2App: Intro skip failed to patch 0x{:08X}",
                      kPlayIntroMoviesDefaultByteVA);
        }
      } else {
        REXLOG_INFO("Mercs2App: Stock intro movies restored (MERCS2_PLAY_INTROS=1 / SKIP=0)");
        std::fprintf(stderr, "[mercs2] Stock intro movies restored\n");
      }

      // QoL 2: Higher TreeImposterFarClipAdjust draw distance (default 6000, 12x stock 500).
      // Tunable via MERCS2_TREE_FAR_CLIP=<int> clamped to [250, 9999] (500 restores stock).
      // Path A in-place byte-safe patch using trailing tab/comment whitespace (zero layout shift):
      //   Site 1 (0x820CF18D): "500\t\t"  (5 bytes) -> "%-4d\t"  (followed by "# far clip...")
      //   Site 2 (0x820CF581, [x360]): "500\t# " (6 bytes) -> "%-4d\t#" (followed by "far clip...")
      int tree_far_clip = 6000;
      if (const char* v = std::getenv("MERCS2_TREE_FAR_CLIP"); v && v[0]) {
        char* end = nullptr;
        long parsed = std::strtol(v, &end, 10);
        if (end != v) {
          tree_far_clip = static_cast<int>(std::clamp<long>(parsed, 250, 9999));
        }
      }
      if (tree_far_clip != 500) {
        char site1_buf[8];
        char site2_buf[8];
        std::snprintf(site1_buf, sizeof(site1_buf), "%-4d\t", tree_far_clip);
        std::snprintf(site2_buf, sizeof(site2_buf), "%-4d\t#", tree_far_clip);
        constexpr uint32_t kTreeFarClipSite1VA = 0x820CF18D;
        constexpr uint32_t kTreeFarClipSite2VA = 0x820CF581;
        const bool ok1 = patch_guest_rdata(kTreeFarClipSite1VA, "500\t\t", site1_buf, 5);
        const bool ok2 = patch_guest_rdata(kTreeFarClipSite2VA, "500\t# ", site2_buf, 6);
        if (ok1 || ok2) {
          REXLOG_INFO(
              "Mercs2App: TreeImposterFarClipAdjust at 0x{:08X}({})/0x{:08X}({}): 500 -> {} "
              "(set MERCS2_TREE_FAR_CLIP=500 for stock)",
              kTreeFarClipSite1VA, ok1 ? "ok" : "skip", kTreeFarClipSite2VA, ok2 ? "ok" : "skip",
              tree_far_clip);
          std::fprintf(
              stderr,
              "[mercs2] TreeImposterFarClipAdjust at 0x%08X/0x%08X: 500 -> %d "
              "(set MERCS2_TREE_FAR_CLIP=500 for stock)\n",
              kTreeFarClipSite1VA, kTreeFarClipSite2VA, tree_far_clip);
        } else {
          REXLOG_WARN("Mercs2App: TreeImposterFarClipAdjust patch failed at 0x{:08X}/0x{:08X}",
                      kTreeFarClipSite1VA, kTreeFarClipSite2VA);
        }
      } else {
        REXLOG_INFO("Mercs2App: TreeImposterFarClipAdjust kept at stock 500");
        std::fprintf(stderr, "[mercs2] TreeImposterFarClipAdjust: stock 500\n");
      }

      // QoL 3: [animation] LOD distance table multiplier (MERCS2_ANIM_LOD_SCALE=<float>,
      // default 2.5 = 2.5x stock, clamped [0.5, 4.0]; set MERCS2_ANIM_LOD_SCALE=1.0 for stock).
      // Each row in 0x820D0AE9..0x820D0FB5 uses two tabs ("\t\t") after the distance integer,
      // allowing zero-shift in-place scaling within each row's exact digit budget while
      // preserving strict ascending order (< 1000).
      float anim_lod_scale = 2.5f;
      if (const char* v = std::getenv("MERCS2_ANIM_LOD_SCALE"); v && v[0]) {
        char* end = nullptr;
        float parsed = std::strtof(v, &end);
        if (end != v && parsed > 0.0f) {
          anim_lod_scale = std::clamp(parsed, 0.5f, 4.0f);
        }
      }
      if (anim_lod_scale != 1.0f) {
        struct AnimLodRow {
          uint32_t va;
          const char* expected;
          size_t len;
          int stock_val;
          int max_val;
          char trail;
          bool new_table;
        };
        static constexpr AnimLodRow kAnimLodRows[] = {
            // LodDefault: 25, 60, 80 (cap 1000)
            {0x820D0B0E, "25\t\t", 4, 25, 997, '\t', true},
            {0x820D0B24, "60\t\t", 4, 60, 998, '\t', false},
            {0x820D0B3A, "80\t\t", 4, 80, 999, '\t', false},
            // LodDriver: 5, 10, 20 (cap 1000)
            {0x820D0BA0, "5\t\t", 3, 5, 99, '\t', true},
            {0x820D0BB4, "10\t\t", 4, 10, 998, '\t', false},
            {0x820D0BC9, "20\t\t", 4, 20, 999, '\t', false},
            // LodPassenger: 5, 10 (cap 1000)
            {0x820D0C37, "5\t\t", 3, 5, 99, '\t', true},
            {0x820D0C4E, "10\t\t", 4, 10, 999, '\t', false},
            // LodGunner: 15, 30, 60 (cap 1000)
            {0x820D0CBE, "15\t\t", 4, 15, 997, '\t', true},
            {0x820D0CD3, "30\t\t", 4, 30, 998, '\t', false},
            {0x820D0CE8, "60\t\t", 4, 60, 999, '\t', false},
            // LodRiderEnterExit: 60, 100 (cap 1000)
            {0x820D0D67, "60\t\t", 4, 60, 998, '\t', true},
            {0x820D0D83, "100\t\t", 5, 100, 999, '\t', false},
            // LodRagdoll: 60, 100 (cap 1000)
            {0x820D0DEE, "60\t\t", 4, 60, 998, '\t', true},
            {0x820D0E04, "100\t\t", 5, 100, 999, '\t', false},
            // LodMaxFootPinningDistance: "60 " at 0x820D0FB1..0x820D0FB3 before '\n'
            {0x820D0FB1, "60 ", 3, 60, 99, ' ', true},
        };
        int prev_val = 0;
        int patched_rows = 0;
        for (const auto& row : kAnimLodRows) {
          if (row.new_table) prev_val = 0;
          int scaled = static_cast<int>(row.stock_val * anim_lod_scale + 0.5f);
          scaled = std::clamp(scaled, prev_val + 1, row.max_val);
          if (scaled <= prev_val) continue;
          char buf[8];
          const int width = static_cast<int>(row.len) - 1;
          std::snprintf(buf, sizeof(buf), "%-*d%c", width, scaled, row.trail);
          if (std::strlen(buf) == row.len &&
              patch_guest_rdata(row.va, row.expected, buf, row.len)) {
            ++patched_rows;
            prev_val = scaled;
          }
        }
        REXLOG_INFO("Mercs2App: MERCS2_ANIM_LOD_SCALE={:.2f} applied ({}/16 [animation] rows)",
                    anim_lod_scale, patched_rows);
        std::fprintf(stderr, "[mercs2] MERCS2_ANIM_LOD_SCALE=%.2f applied (%d/16 rows)\n",
                     anim_lod_scale, patched_rows);
      }
    }

#if defined(__APPLE__)
    mercenaries2::ui::Mercenaries2MenuConfig menu_config;
    menu_config.app_name = "Mercenaries 2";
    menu_config.save_data_dir = user_data_root();
    menu_config.logs_dir = log_dir();

    menu_config.on_toggle_settings = [this] {
      app_context().CallInUIThread([this] { ToggleSettingsOverlay(); });
    };
    menu_config.is_settings_open = [this] { return IsSettingsOverlayOpen(); };

    menu_config.on_toggle_fullscreen = [this] {
      app_context().CallInUIThread([this] {
        if (window()) {
          const bool next = !window()->IsFullscreen();
          window()->SetFullscreen(next);
          rex::cvar::SetFlagByName("fullscreen", next ? "true" : "false");
        }
      });
    };
    menu_config.is_fullscreen = [this] { return window() && window()->IsFullscreen(); };

    menu_config.on_toggle_vsync = [] {
      const bool cur = rex::cvar::Query<bool>("vsync");
      rex::cvar::SetFlagByName("vsync", cur ? "false" : "true");
    };
    menu_config.is_vsync_enabled = [] { return rex::cvar::Query<bool>("vsync"); };

    // Resolution scale cycle: 1x -> 2x -> 3x -> 4x -> 1x.
    menu_config.on_cycle_resolution_scale = [] {
      static const int kScales[] = {1, 2, 3, 4};
      const int cur = rex::cvar::Query<int32_t>("draw_resolution_scale_x");
      int next = kScales[0];
      for (int i = 0; i < 4; ++i) {
        if (kScales[i] == cur) {
          next = kScales[(i + 1) % 4];
          break;
        }
      }
      rex::cvar::SetFlagByName("draw_resolution_scale_x", std::to_string(next));
      rex::cvar::SetFlagByName("draw_resolution_scale_y", std::to_string(next));
      if (rex::cvar::GetFlagSource("present_effect") == rex::cvar::Source::kDefault) {
        rex::cvar::SetFlagByName("present_effect", next >= 3 ? "bilinear" : "fsr");
      }
    };
    menu_config.resolution_scale_label = [] {
      return std::to_string(rex::cvar::Query<int32_t>("draw_resolution_scale_x")) + "x";
    };

    menu_config.on_close_window = [this] {
      app_context().CallInUIThread([this] {
        if (window()) {
          window()->RequestClose();
        }
      });
    };

    mercenaries2::ui::InstallMercenaries2MenuBar(std::move(menu_config));
#endif
  }

  void OnCreateDialogs(rex::ui::ImGuiDrawer* drawer) override {
    (void)drawer;
    if (window()) {
      window()->SetTitle("Mercenaries 2: World in Flames");
    }
  }

  void OnShutdown() override {
#if defined(__APPLE__)
    mercenaries2::ui::UninstallMercenaries2MenuBar();
#endif
    mercs2_diag::UninstallFallbackExceptionHandler();
  }

 private:
  static std::filesystem::path ResolveWorkspaceFolder() {
    std::error_code ec;
    if (mercenaries2::vulkan_icd::IsRunningFromAppBundle()) {
      const auto exe_dir = mercenaries2::vulkan_icd::GetExecutableFolder();
      // <workspace>/Mercenaries 2.app/Contents/MacOS -> parent^3 = <workspace>
      const auto bundle_parent = exe_dir.parent_path().parent_path().parent_path();
      if (std::filesystem::is_directory(bundle_parent / "extracted", ec)) {
        return bundle_parent;
      }
    }
    return std::filesystem::path("/Volumes/tb2/mercenaries2-mac");
  }
};
