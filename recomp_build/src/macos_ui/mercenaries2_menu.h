/**
 * @file        macos_ui/mercenaries2_menu.h
 * @brief       Native macOS menu bar — Mercenaries 2: World in Flames
 *              (Xbox 360, Title ID 45410828), static-recomp macOS port.
 *
 * Adapted from the ReXGlue SDK's rex/ui/macos_menu.h — the menu bar shipped
 * in the Magna Carta II reference bundle — and staged as a standalone,
 * drop-in replacement for the Mercenaries 2 project.
 *
 * Differences from the SDK reference:
 *   - Standalone: no rex:: dependencies in the menu machinery itself; the
 *     game supplies behavior through the callback struct below (same
 *     architecture as Magna Carta II's magnacarta2_app.h OnPostSetup).
 *   - Namespace mercenaries2::ui so it can replace (or be developed
 *     alongside) the SDK's rex::ui menu without symbol collisions. Install
 *     only ONE menu bar per process — two Install*MenuBar calls replace each
 *     other's NSMenu, which is wasteful but not fatal.
 *   - Adds a View-menu "Resolution Scale" cycle item driven by
 *     on_cycle_resolution_scale / resolution_scale_label.
 *   - No disc-swap menu item: the Magna Carta II two-disc flow was a cvar
 *     (disc2_data_root) + launcher-script mechanism, never a menu item, and
 *     Mercenaries 2 (45410828) is a single-disc title.
 */

#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace mercenaries2::ui {

struct Mercenaries2MenuConfig {
  // Menu title app name; empty defaults to "Mercenaries 2".
  std::string app_name;

  // "Game" menu folder shortcuts (items self-disable when the path is
  // missing, same as the SDK reference).
  std::filesystem::path save_data_dir;
  std::filesystem::path logs_dir;

  // App menu: Settings… (Cmd+,)
  std::function<void()> on_toggle_settings;
  std::function<bool()> is_settings_open;

  // View menu: Toggle Fullscreen (Ctrl+Cmd+F)
  std::function<void()> on_toggle_fullscreen;
  std::function<bool()> is_fullscreen;

  // View menu: Toggle VSync
  std::function<void()> on_toggle_vsync;
  std::function<bool()> is_vsync_enabled;

  // View menu: Resolution Scale cycle (1x -> 2x -> 3x -> 4x -> 1x is owned
  // by the game-side glue; the menu only advances it and shows the label).
  // Both optional — the item is disabled when the toggle callback is unset.
  std::function<void()> on_cycle_resolution_scale;
  std::function<std::string()> resolution_scale_label;  // e.g. "2x"

  // Window menu: Close (Cmd+W)
  std::function<void()> on_close_window;
};

// Installs the menu bar on the main thread (dispatches internally when called
// off the UI thread — wrap game-side state changes in your app context's
// CallInUIThread, as the reference does).
void InstallMercenaries2MenuBar(Mercenaries2MenuConfig config);

// Detaches the menu handler (items fall back to disabled). Call from
// OnShutdown, mirroring the reference's UninstallMacOSMenuBar().
void UninstallMercenaries2MenuBar();

}  // namespace mercenaries2::ui