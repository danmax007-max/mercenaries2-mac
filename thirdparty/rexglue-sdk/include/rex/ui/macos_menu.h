/**
 * @file        rex/ui/macos_menu.h
 * @brief       Native macOS menu bar helpers
 *
 * @copyright   Copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>
 *              All rights reserved.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */

#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace rex::ui {

struct MacOSMenuConfig {
  std::string app_name;
  std::filesystem::path save_data_dir;
  std::filesystem::path logs_dir;
  std::function<void()> on_toggle_settings;
  std::function<bool()> is_settings_open;
  std::function<void()> on_toggle_fullscreen;
  std::function<bool()> is_fullscreen;
  std::function<void()> on_toggle_vsync;
  std::function<bool()> is_vsync_enabled;
  std::function<void()> on_close_window;
};

void InstallMacOSMenuBar(MacOSMenuConfig config);
void UninstallMacOSMenuBar();

}  // namespace rex::ui
