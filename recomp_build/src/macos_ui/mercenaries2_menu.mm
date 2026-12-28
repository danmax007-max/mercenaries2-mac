/**
 * @file        macos_ui/mercenaries2_menu.mm
 * @brief       Native macOS menu bar implementation — Mercenaries 2
 *              (Xbox 360, Title ID 45410828), static-recomp macOS port.
 *
 * Adapted from the ReXGlue SDK's src/ui/macos_menu.mm (the menu bar shipped
 * in the Magna Carta II reference bundle):
 *   Original copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>
 *   BSD 3-Clause License.
 *
 * Mercenaries 2 adaptations:
 *   - Renamed namespace/symbols (mercenaries2::ui) — standalone file, no
 *     rex:: dependencies; compile with -fobjc-arc (matches the SDK's
 *     src/ui/CMakeLists.txt treatment of macos_menu.mm).
 *   - Added the View-menu "Resolution Scale" cycle item (on_cycle_resolution_scale
 *     / resolution_scale_label callbacks; live label via validateMenuItem).
 *   - No disc-swap menu item: the Magna Carta II two-disc flow was a cvar
 *     (disc2_data_root) + launcher-script mechanism, never a menu item;
 *     Mercenaries 2 (45410828) is a single-disc title.
 *   - Metal Performance HUD: the Shift+F9 toggle itself is handled by
 *     Metal/MoltenVK at runtime (MTL_HUD_ENABLED); the menu item is the same
 *     informational bridge the reference ships.
 */

#include "mercenaries2_menu.h"

#import <Cocoa/Cocoa.h>

#include <memory>
#include <utility>

// setAppleMenu: is the documented-but-unpublic AppKit hook every game/app
// menu bar uses to claim the application menu (same as the SDK reference).
@interface NSApplication (Mercenaries2AppleMenu)
- (void)setAppleMenu:(NSMenu *)menu;
@end

@interface Mercenaries2MacOSMenuHandler : NSObject <NSMenuItemValidation>
- (instancetype)initWithConfig:(mercenaries2::ui::Mercenaries2MenuConfig)config;
- (void)onToggleSettings:(id)sender;
- (void)onToggleFullscreen:(id)sender;
- (void)onToggleVsync:(id)sender;
- (void)onCycleResolutionScale:(id)sender;
- (void)onMetalHudInfo:(id)sender;
- (void)onOpenSaveFolder:(id)sender;
- (void)onOpenLogsFolder:(id)sender;
- (void)onCloseWindow:(id)sender;
@end

@implementation Mercenaries2MacOSMenuHandler {
  mercenaries2::ui::Mercenaries2MenuConfig config_;
}

- (instancetype)initWithConfig:(mercenaries2::ui::Mercenaries2MenuConfig)config {
  self = [super init];
  if (self) {
    config_ = std::move(config);
  }
  return self;
}

- (void)openDirectory:(const std::filesystem::path &)dir {
  if (dir.empty()) {
    return;
  }
  std::error_code ec;
  if (!std::filesystem::exists(dir, ec)) {
    return;
  }
  NSString *pathStr = [NSString stringWithUTF8String:dir.string().c_str()];
  if (!pathStr) {
    return;
  }
  BOOL isDir = NO;
  if ([[NSFileManager defaultManager] fileExistsAtPath:pathStr isDirectory:&isDir]) {
    NSURL *url = [NSURL fileURLWithPath:pathStr isDirectory:isDir];
    [[NSWorkspace sharedWorkspace] openURL:url];
  }
}

- (BOOL)validateMenuItem:(NSMenuItem *)menuItem {
  SEL action = [menuItem action];
  if (action == @selector(onToggleSettings:)) {
    const BOOL open = config_.is_settings_open && config_.is_settings_open();
    [menuItem setState:(open ? NSControlStateValueOn : NSControlStateValueOff)];
    return config_.on_toggle_settings != nullptr;
  }
  if (action == @selector(onToggleFullscreen:)) {
    const BOOL fs = config_.is_fullscreen && config_.is_fullscreen();
    [menuItem setState:(fs ? NSControlStateValueOn : NSControlStateValueOff)];
    return config_.on_toggle_fullscreen != nullptr;
  }
  if (action == @selector(onToggleVsync:)) {
    const BOOL vsync = config_.is_vsync_enabled && config_.is_vsync_enabled();
    [menuItem setState:(vsync ? NSControlStateValueOn : NSControlStateValueOff)];
    return config_.on_toggle_vsync != nullptr;
  }
  if (action == @selector(onCycleResolutionScale:)) {
    if (!config_.on_cycle_resolution_scale) {
      return NO;
    }
    if (config_.resolution_scale_label) {
      NSString *label =
          [NSString stringWithUTF8String:config_.resolution_scale_label().c_str()];
      if (label) {
        [menuItem setTitle:[NSString stringWithFormat:@"Resolution Scale: %@", label]];
      }
    }
    return YES;
  }
  if (action == @selector(onOpenSaveFolder:)) {
    std::error_code ec;
    return !config_.save_data_dir.empty() && std::filesystem::exists(config_.save_data_dir, ec);
  }
  if (action == @selector(onOpenLogsFolder:)) {
    std::error_code ec;
    return !config_.logs_dir.empty() && std::filesystem::exists(config_.logs_dir, ec);
  }
  return YES;
}

- (void)onToggleSettings:(id)sender {
  (void)sender;
  if (config_.on_toggle_settings) {
    config_.on_toggle_settings();
  }
}

- (void)onToggleFullscreen:(id)sender {
  (void)sender;
  if (config_.on_toggle_fullscreen) {
    config_.on_toggle_fullscreen();
  }
}

- (void)onToggleVsync:(id)sender {
  (void)sender;
  if (config_.on_toggle_vsync) {
    config_.on_toggle_vsync();
  }
}

- (void)onCycleResolutionScale:(id)sender {
  (void)sender;
  if (config_.on_cycle_resolution_scale) {
    config_.on_cycle_resolution_scale();
  }
}

- (void)onMetalHudInfo:(id)sender {
  (void)sender;
  NSAlert *alert = [[NSAlert alloc] init];
  [alert setAlertStyle:NSAlertStyleInformational];
  [alert setMessageText:@"Metal Performance HUD"];
  [alert setInformativeText:
             @"Press Shift + F9 (or Shift + Fn + F9 on compact keyboards) to toggle the Metal "
              "Performance HUD live, or edit MTL_HUD_ENABLED in Info.plist -> LSEnvironment."];
  [alert addButtonWithTitle:@"OK"];
  [alert runModal];
}

- (void)onOpenSaveFolder:(id)sender {
  (void)sender;
  [self openDirectory:config_.save_data_dir];
}

- (void)onOpenLogsFolder:(id)sender {
  (void)sender;
  [self openDirectory:config_.logs_dir];
}

- (void)onCloseWindow:(id)sender {
  (void)sender;
  NSWindow *keyWindow = [NSApp keyWindow];
  if (keyWindow && ![NSStringFromClass([keyWindow class]) containsString:@"SDL"]) {
    [keyWindow performClose:nil];
    return;
  }
  if (config_.on_close_window) {
    config_.on_close_window();
  } else if (keyWindow) {
    [keyWindow performClose:nil];
  }
}

@end

namespace mercenaries2::ui {

namespace {

Mercenaries2MacOSMenuHandler *g_menu_handler = nil;

void InstallOnMainThread(Mercenaries2MenuConfig config) {
  @autoreleasepool {
    if (NSApp == nil) {
      return;
    }

    NSString *appName =
        !config.app_name.empty()
            ? [NSString stringWithUTF8String:config.app_name.c_str()]
            : @"Mercenaries 2";
    if (!appName) {
      appName = @"Mercenaries 2";
    }

    Mercenaries2MacOSMenuHandler *handler =
        [[Mercenaries2MacOSMenuHandler alloc] initWithConfig:std::move(config)];
    g_menu_handler = handler;

    NSMenu *mainMenu = [[NSMenu alloc] init];

    // 1. Application menu — About / Settings… (Cmd+,) / Services / Hide / Quit
    NSMenu *appMenu = [[NSMenu alloc] initWithTitle:@""];
    [appMenu addItemWithTitle:[NSString stringWithFormat:@"About %@", appName]
                       action:@selector(orderFrontStandardAboutPanel:)
                keyEquivalent:@""];
    [appMenu addItem:[NSMenuItem separatorItem]];

    NSMenuItem *settingsItem =
        [appMenu addItemWithTitle:@"Settings…" action:@selector(onToggleSettings:)
                    keyEquivalent:@","];
    [settingsItem setTarget:handler];

    [appMenu addItem:[NSMenuItem separatorItem]];

    NSMenu *servicesMenu = [[NSMenu alloc] initWithTitle:@"Services"];
    NSMenuItem *servicesItem = [appMenu addItemWithTitle:@"Services" action:nil keyEquivalent:@""];
    [servicesItem setSubmenu:servicesMenu];
    [NSApp setServicesMenu:servicesMenu];

    [appMenu addItem:[NSMenuItem separatorItem]];

    [appMenu addItemWithTitle:[NSString stringWithFormat:@"Hide %@", appName]
                       action:@selector(hide:)
                keyEquivalent:@"h"];

    NSMenuItem *hideOthersItem =
        [appMenu addItemWithTitle:@"Hide Others" action:@selector(hideOtherApplications:)
                    keyEquivalent:@"h"];
    [hideOthersItem setKeyEquivalentModifierMask:(NSEventModifierFlagOption |
                                                  NSEventModifierFlagCommand)];

    [appMenu addItemWithTitle:@"Show All"
                       action:@selector(unhideAllApplications:)
                keyEquivalent:@""];
    [appMenu addItem:[NSMenuItem separatorItem]];

    [appMenu addItemWithTitle:[NSString stringWithFormat:@"Quit %@", appName]
                       action:@selector(terminate:)
                keyEquivalent:@"q"];

    NSMenuItem *appMenuItem = [[NSMenuItem alloc] initWithTitle:@"" action:nil keyEquivalent:@""];
    [appMenuItem setSubmenu:appMenu];
    [mainMenu addItem:appMenuItem];
    [NSApp setAppleMenu:appMenu];

    // 2. View menu — Fullscreen / VSync / Resolution Scale / Metal HUD info
    NSMenu *viewMenu = [[NSMenu alloc] initWithTitle:@"View"];
    NSMenuItem *fsItem =
        [viewMenu addItemWithTitle:@"Toggle Fullscreen" action:@selector(onToggleFullscreen:)
                     keyEquivalent:@"f"];
    [fsItem setKeyEquivalentModifierMask:(NSEventModifierFlagControl | NSEventModifierFlagCommand)];
    [fsItem setTarget:handler];

    NSMenuItem *vsyncItem =
        [viewMenu addItemWithTitle:@"Toggle VSync" action:@selector(onToggleVsync:)
                     keyEquivalent:@""];
    [vsyncItem setTarget:handler];

    // Mercenaries 2 addition (absent from the SDK reference): cycles the
    // draw resolution scale through the game-side glue.
    NSMenuItem *scaleItem =
        [viewMenu addItemWithTitle:@"Toggle Resolution Scale"
                            action:@selector(onCycleResolutionScale:)
                     keyEquivalent:@""];
    [scaleItem setTarget:handler];

    [viewMenu addItem:[NSMenuItem separatorItem]];

    NSMenuItem *hudItem =
        [viewMenu addItemWithTitle:@"Show / Hide Metal HUD (⇧F9)…"
                            action:@selector(onMetalHudInfo:)
                     keyEquivalent:@""];
    [hudItem setTarget:handler];

    NSMenuItem *viewMenuItem = [[NSMenuItem alloc] initWithTitle:@"View" action:nil
                                                  keyEquivalent:@""];
    [viewMenuItem setSubmenu:viewMenu];
    [mainMenu addItem:viewMenuItem];

    // 3. Game menu — save data / logs folders.
    // (No disc-swap item by design; see file header.)
    NSMenu *gameMenu = [[NSMenu alloc] initWithTitle:@"Game"];
    NSMenuItem *saveItem =
        [gameMenu addItemWithTitle:@"Open Save Data Folder" action:@selector(onOpenSaveFolder:)
                     keyEquivalent:@""];
    [saveItem setTarget:handler];

    NSMenuItem *logsItem =
        [gameMenu addItemWithTitle:@"Open Logs Folder" action:@selector(onOpenLogsFolder:)
                     keyEquivalent:@""];
    [logsItem setTarget:handler];

    NSMenuItem *gameMenuItem = [[NSMenuItem alloc] initWithTitle:@"Game" action:nil
                                                  keyEquivalent:@""];
    [gameMenuItem setSubmenu:gameMenu];
    [mainMenu addItem:gameMenuItem];

    // 4. Window menu — Minimize / Zoom / Close
    NSMenu *windowMenu = [[NSMenu alloc] initWithTitle:@"Window"];
    [windowMenu addItemWithTitle:@"Minimize"
                          action:@selector(performMiniaturize:)
                   keyEquivalent:@"m"];
    [windowMenu addItemWithTitle:@"Zoom"
                          action:@selector(performZoom:)
                   keyEquivalent:@""];
    [windowMenu addItem:[NSMenuItem separatorItem]];

    NSMenuItem *closeItem =
        [windowMenu addItemWithTitle:@"Close" action:@selector(onCloseWindow:)
                     keyEquivalent:@"w"];
    [closeItem setTarget:handler];

    NSMenuItem *windowMenuItem =
        [[NSMenuItem alloc] initWithTitle:@"Window" action:nil keyEquivalent:@""];
    [windowMenuItem setSubmenu:windowMenu];
    [mainMenu addItem:windowMenuItem];
    [NSApp setWindowsMenu:windowMenu];

    [NSApp setMainMenu:mainMenu];
  }
}

}  // namespace

void InstallMercenaries2MenuBar(Mercenaries2MenuConfig config) {
  auto shared_cfg = std::make_shared<Mercenaries2MenuConfig>(std::move(config));
  if ([NSThread isMainThread]) {
    InstallOnMainThread(std::move(*shared_cfg));
  } else {
    dispatch_async(dispatch_get_main_queue(), ^{
      InstallOnMainThread(std::move(*shared_cfg));
    });
  }
}

void UninstallMercenaries2MenuBar() {
  if ([NSThread isMainThread]) {
    @autoreleasepool {
      g_menu_handler = nil;
    }
  } else {
    dispatch_sync(dispatch_get_main_queue(), ^{
      @autoreleasepool {
        g_menu_handler = nil;
      }
    });
  }
}

}  // namespace mercenaries2::ui