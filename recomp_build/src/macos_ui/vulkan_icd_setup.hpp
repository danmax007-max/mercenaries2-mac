/**
 * @file        macos_ui/vulkan_icd_setup.hpp
 * @brief       Drop-in Vulkan ICD wiring — Mercenaries 2: World in Flames
 *              (Xbox 360, Title ID 45410828), static-recomp macOS port.
 *
 * Mirrors the Apple block of Magna Carta II's `OnPreSetup`
 * (`recomp_build/src/magnacarta2_app.h`, ReXGlue reference bundle) so a
 * `Mercenaries 2.app` launched from Finder finds its bundled MoltenVK ICD
 * manifest instead of relying on loader defaults:
 *
 *   - Inside an `.app` bundle (`<App>.app/Contents/MacOS/<exe>`):
 *     sets `VK_ICD_FILENAMES` and `VK_DRIVER_FILES` to
 *     `Contents/Resources/vulkan/share/vulkan/icd.d/MoltenVK_icd.json`
 *     (only when the user has not already set them), and defaults
 *     `MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS=0` — identical to the M2
 *     reference. The packager
 *     (`package_mercenaries2_app.sh`) copies the whole build-tree
 *     `vulkan/` tree (`lib/` + `share/`) into `Contents/Resources/`, so
 *     the manifest's relative `library_path` resolves in-bundle.
 *   - Running from the build tree (fallback): points the same two vars at
 *     `<exe_dir>/vulkan/share/vulkan/icd.d/MoltenVK_icd.json` when that
 *     manifest exists — the same copy the SDK's root-marker auto-detection
 *     would pick, made explicit. `MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS` is
 *     left at its SDK default outside the bundle, matching M2.
 *
 * Env vars the user already set always win (setenv is only called for
 * unset/empty vars), so `VK_ICD_FILENAMES=... ./mercenaries2` overrides
 * cleanly in both layouts.
 *
 * Header-only and self-contained: no `rex::` includes (uses
 * `_NSGetExecutablePath`, equivalent to `rex::filesystem::GetExecutableFolder`),
 * so it syntax-checks standalone and compiles on the Windows worker's
 * toolchain too (the whole body is a no-op outside `__APPLE__`).
 *
 * Usage — wire into the game's app header exactly where M2 does it:
 *
 *   #include "macos_ui/vulkan_icd_setup.hpp"
 *
 *   void Mercenaries2App::OnPreSetup(rex::RuntimeConfig& config) {
 *     if (config.gpu_plugin.empty()) {
 *       config.gpu_plugin = "xenos";
 *     }
 * #if defined(__APPLE__)
 *     // Before any Vulkan init: point the loader at the bundled ICD.
 *     mercenaries2::vulkan_icd::SetupVulkanIcd();
 * #endif
 *     // ...rest of OnPreSetup (resolution scale, vsync, etc.)...
 *   }
 *
 * Verified: `clang++ -std=c++20 -fsyntax-only` on the header alone and on a
 * TU that includes + calls every entry point; the non-Apple fallback branch
 * was syntax-checked separately with stub stdlib headers (Apple SDK libc++
 * cannot compile with `-U__APPLE__`).
 */

#pragma once

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>

#if defined(__APPLE__)

#include <mach-o/dyld.h>  // _NSGetExecutablePath

namespace mercenaries2::vulkan_icd {

// Bundle-relative path to the MoltenVK ICD manifest, relative to the
// bundle root (the directory containing `Contents/`).
inline constexpr const char* kBundledIcdRelativePath =
    "Contents/Resources/vulkan/share/vulkan/icd.d/MoltenVK_icd.json";

// Executable's directory (equivalent of rex::filesystem::GetExecutableFolder
// for this purpose). Empty on failure.
inline std::filesystem::path GetExecutableFolder() {
  char buf[1024];
  std::uint32_t size = sizeof(buf);
  if (_NSGetExecutablePath(buf, &size) != 0) {
    return {};
  }
  std::error_code ec;
  // Resolve symlinks so an app launched through a symlinked path still
  // detects the bundle layout.
  const auto exe = std::filesystem::weakly_canonical(buf, ec);
  if (ec || exe.empty()) {
    return {};
  }
  return exe.parent_path();
}

// Same layout check as Magna Carta II's IsRunningFromAppBundle():
// <...>/Contents/MacOS/<exe>.
inline bool IsRunningFromAppBundle() {
  const auto exe_dir = GetExecutableFolder();
  if (exe_dir.empty()) {
    return false;
  }
  return exe_dir.filename() == "MacOS" && exe_dir.parent_path().filename() == "Contents";
}

namespace detail {

// Sets VK_ICD_FILENAMES / VK_DRIVER_FILES to `icd_path` when the file
// exists and the vars are unset/empty. Returns true when the manifest was
// found and the vars wired (M2 uses setenv overwrite=1 but only after the
// unset check — user-supplied values always win).
inline bool SetIcdEnvIfUnset(const std::filesystem::path& icd_path) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(icd_path, ec)) {
    return false;
  }
  const std::string icd_str = icd_path.string();
  if (const char* v = std::getenv("VK_ICD_FILENAMES"); !v || !v[0]) {
    setenv("VK_ICD_FILENAMES", icd_str.c_str(), 1);
  }
  if (const char* v = std::getenv("VK_DRIVER_FILES"); !v || !v[0]) {
    setenv("VK_DRIVER_FILES", icd_str.c_str(), 1);
  }
  return true;
}

}  // namespace detail

// One-call wiring for OnPreSetup (Apple only). Returns true when an ICD
// manifest was found and the env vars were set (or already set by the user).
// Safe to call once at startup; repeated calls are harmless (idempotent via
// the unset checks).
inline bool SetupVulkanIcd() {
  const auto exe_dir = GetExecutableFolder();
  if (exe_dir.empty()) {
    return false;
  }

  if (IsRunningFromAppBundle()) {
    // exe = <bundle>/Contents/MacOS/<exe>  ->  bundle root = exe_dir/../../
    const auto bundle_root = exe_dir.parent_path().parent_path();
    const auto icd_path = bundle_root / kBundledIcdRelativePath;
    const bool ok = detail::SetIcdEnvIfUnset(icd_path);
    // M2 reference: async queue submits off by default in the bundle.
    if (const char* v = std::getenv("MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS"); !v || !v[0]) {
      setenv("MVK_CONFIG_SYNCHRONOUS_QUEUE_SUBMITS", "0", 1);
    }
    return ok;
  }

  // Build-tree fallback: <build_dir>/vulkan/... sits next to the executable
  // (the runtime's POST_BUILD copies the vulkan/ tree there).
  const auto icd_path =
      exe_dir / "vulkan" / "share" / "vulkan" / "icd.d" / "MoltenVK_icd.json";
  return detail::SetIcdEnvIfUnset(icd_path);
}

}  // namespace mercenaries2::vulkan_icd

#else  // !__APPLE__ — Windows worker builds and non-Apple hosts: no-op.

namespace mercenaries2::vulkan_icd {

// Same constant as the Apple branch so call sites compile unchanged.
inline constexpr const char* kBundledIcdRelativePath =
    "Resources/vulkan/share/vulkan/icd.d/MoltenVK_icd.json";

inline std::filesystem::path GetExecutableFolder() { return {}; }
inline bool IsRunningFromAppBundle() { return false; }
inline bool SetupVulkanIcd() { return false; }

}  // namespace mercenaries2::vulkan_icd

#endif  // __APPLE__