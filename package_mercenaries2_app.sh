#!/bin/bash
# package_mercenaries2_app.sh — assemble a self-contained "Mercenaries 2.app"
# around the compiled ReXGlue static-recomp binary for
#   Mercenaries 2: World in Flames (Xbox 360, Title ID 45410828).
#
# Adapted from the Magna Carta II reference bundle
# (/Volumes/tb2/SWITCH 2/Magna Carta II/Magna Carta II.app) and the
# macos-app-bundle packaging template. The script only READS the build tree
# and never invokes the build system — build first, then package.
#
# Bundle layout (mirrors the verified Magna Carta II.app, plus one
# self-containment fix):
#   Contents/Info.plist                      staged plist (CFBundleExecutable
#                                            must match EXE_NAME)
#   Contents/PkgInfo                         APPL????
#   Contents/MacOS/<exe>                     main binary
#   Contents/MacOS/librex*.dylib             SDK runtime dylibs; their
#                                            @rpath refs resolve via the main
#                                            exe's @executable_path rpath
#   Contents/Frameworks/libvulkan.1.dylib   Vulkan loader + MoltenVK ICD.
#   Contents/Frameworks/libMoltenVK.dylib   The runtime dlopen()s them by bare
#                                            name; verified that dyld searches
#                                            the MAIN EXECUTABLE's rpaths, so
#                                            the exe must carry
#                                            @executable_path/../Frameworks
#                                            (added below, idempotently).
#   Contents/Resources/vulkan/               the build tree's vulkan/ tree
#                                            copied verbatim (lib/ +
#                                            share/vulkan/icd.d/MoltenVK_icd.json).
#                                            FIX vs. M2: the ICD manifest's
#                                            relative library_path
#                                            (../../../lib/libMoltenVK.dylib)
#                                            resolves INSIDE the bundle here;
#                                            M2.app shipped only share/ and
#                                            left that reference dangling.
#   Contents/Resources/AppIcon.icns          optional (warn + skip if absent;
#                                            Info.plist still references it)
#
# Parameters (all optional environment variables):
#   PROJECT_DIR   repo root. Default: this script's directory — drop the
#                 script (with Info.plist next to it) into
#                 /Volumes/tb2/mercenaries2-mac and run it from there.
#   BUILD_DIR     build tree containing <exe> + SDK dylibs + vulkan/.
#                 Default: auto-detected, first existing of
#                 $PROJECT_DIR/out/build/mac-arm64-release,
#                 $PROJECT_DIR/build/mac-arm64-release,
#                 $PROJECT_DIR/out/build/mac-arm64-debug,
#                 $PROJECT_DIR/build
#   EXE_NAME      default: mercenaries2
#   APP_NAME      default: "Mercenaries 2"  ->  $OUT_DIR/$APP_NAME.app
#   OUT_DIR       default: $PROJECT_DIR (positional arg $1 also accepted)
#   PLIST         default: Info.plist next to this script, else
#                 $PROJECT_DIR/Info.plist
#   ENTITLEMENTS  default: NONE — the reference bundle is ad-hoc signed with
#                 no entitlements. Set to Mercenaries2.entitlements to opt in.
#   APP_ICON      default: auto-detect ($PROJECT_DIR/AppIcon.icns, then next
#                 to this script); warn + skip when absent.
#   DYLIBS_MACOS  space-separated SDK dylibs to ship in Contents/MacOS/.
#                 Default: "librexruntime.dylib librexgpu-xenos.dylib
#                 libTracyClient.dylib" (trim/extend for your GPU plugin set)
#   VULKAN_SRC    default: $BUILD_DIR/vulkan
#
# Usage:
#   ./package_mercenaries2_app.sh [OUT_DIR]
#   BUILD_DIR=/path/to/build EXE_NAME=mercenaries2 ./package_mercenaries2_app.sh
#
# bash 3.2-safe (macOS /bin/bash: no associative arrays / mapfile).
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"

PROJECT_DIR="${PROJECT_DIR:-$HERE}"
EXE_NAME="${EXE_NAME:-mercenaries2}"
APP_NAME="${APP_NAME:-Mercenaries 2}"
OUT_DIR="${1:-${OUT_DIR:-$PROJECT_DIR}}"
DYLIBS_MACOS="${DYLIBS_MACOS:-librexruntime.dylib librexgpu-xenos.dylib libTracyClient.dylib}"

log() { printf '==> %s\n' "$*"; }
die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

[ -n "$APP_NAME" ] || die "APP_NAME must not be empty"

# --- locate inputs -----------------------------------------------------------
if [ -z "${BUILD_DIR:-}" ]; then
    BUILD_DIR=""
    for cand in "$PROJECT_DIR/recomp_build/out/build/mac-arm64-release" \
                "$PROJECT_DIR/out/build/mac-arm64-release" \
                "$PROJECT_DIR/build/mac-arm64-release" \
                "$PROJECT_DIR/recomp_build/out/build/mac-arm64-debug" \
                "$PROJECT_DIR/out/build/mac-arm64-debug" \
                "$PROJECT_DIR/build"; do
        if [ -f "$cand/$EXE_NAME" ]; then
            BUILD_DIR="$cand"
            break
        fi
    done
    [ -n "$BUILD_DIR" ] || die "could not auto-detect BUILD_DIR (looked for $EXE_NAME under $PROJECT_DIR/{out/build,build}/...). Set BUILD_DIR=/path/to/build"
fi

BIN="$BUILD_DIR/$EXE_NAME"
VULKAN_SRC="${VULKAN_SRC:-$BUILD_DIR/vulkan}"

if [ -z "${PLIST:-}" ]; then
    if [ -f "$HERE/Info.plist" ]; then
        PLIST="$HERE/Info.plist"
    else
        PLIST="$PROJECT_DIR/Info.plist"
    fi
fi

APP="$OUT_DIR/$APP_NAME.app"
EXE="$APP/Contents/MacOS/$EXE_NAME"

log "PROJECT_DIR = $PROJECT_DIR"
log "BUILD_DIR   = $BUILD_DIR"
log "APP         = $APP"

# --- preflight ----------------------------------------------------------------
[ -f "$BIN" ] || die "executable not found: $BIN (override with BUILD_DIR=... / EXE_NAME=...)"
[ -f "$PLIST" ] || die "Info.plist not found: $PLIST (override with PLIST=...)"

if ! lipo -archs "$BIN" 2>/dev/null | grep -q "arm64"; then
    die "$BIN is not an arm64 Mach-O (lipo -archs: $(lipo -archs "$BIN" 2>/dev/null || echo unreadable)) — this packager targets mac-arm64"
fi

PLIST_EXE="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$PLIST" 2>/dev/null || true)"
if [ -n "$PLIST_EXE" ] && [ "$PLIST_EXE" != "$EXE_NAME" ]; then
    die "$PLIST has CFBundleExecutable=$PLIST_EXE but EXE_NAME=$EXE_NAME — the bundle would not launch. Align them (e.g. EXE_NAME=$PLIST_EXE or re-stage the plist)."
fi

[ -d "$VULKAN_SRC" ] || die "vulkan runtime tree not found: $VULKAN_SRC (override with VULKAN_SRC=...)"
for req in "$VULKAN_SRC/lib/libvulkan.1.dylib" \
           "$VULKAN_SRC/lib/libMoltenVK.dylib" \
           "$VULKAN_SRC/share/vulkan/icd.d/MoltenVK_icd.json"; do
    [ -f "$req" ] || die "missing required Vulkan runtime file: $req"
done

# --- assemble -----------------------------------------------------------------
log "Creating bundle: $APP"
mkdir -p "$OUT_DIR"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Frameworks" "$APP/Contents/Resources"

cp "$PLIST" "$APP/Contents/Info.plist"
printf 'APPL????' > "$APP/Contents/PkgInfo"

log "Copying executable: $BIN"
cp "$BIN" "$EXE"
chmod 755 "$EXE"

log "Copying SDK dylibs into Contents/MacOS/"
for lib in $DYLIBS_MACOS; do
    src="$BUILD_DIR/$lib"
    [ -f "$src" ] || die "missing dylib: $src (trim DYLIBS_MACOS=... to your build's actual set)"
    cp "$src" "$APP/Contents/MacOS/$lib"
done

log "Copying Vulkan loader + ICD into Contents/Frameworks/"
cp "$VULKAN_SRC/lib/libvulkan.1.dylib" "$APP/Contents/Frameworks/"
cp "$VULKAN_SRC/lib/libMoltenVK.dylib" "$APP/Contents/Frameworks/"

log "Copying vulkan tree into Contents/Resources/vulkan/ (self-contained ICD resolution)"
cp -R "$VULKAN_SRC" "$APP/Contents/Resources/vulkan"

if [ -z "${APP_ICON:-}" ]; then
    for cand in "$PROJECT_DIR/recomp_build/assets/AppIcon.icns" "$PROJECT_DIR/AppIcon.icns" "$HERE/AppIcon.icns"; do
        if [ -f "$cand" ]; then
            APP_ICON="$cand"
            break
        fi
    done
fi
if [ -n "${APP_ICON:-}" ] && [ -f "$APP_ICON" ]; then
    log "Bundling icon: $APP_ICON"
    cp "$APP_ICON" "$APP/Contents/Resources/AppIcon.icns"
else
    log "WARNING: no AppIcon.icns found (looked in \$PROJECT_DIR and next to this script)."
    log "         Shipping without an icon; Info.plist still references AppIcon"
    log "         and Finder will show the generic icon. Set APP_ICON=/path/to/AppIcon.icns"
    log "         (or drop AppIcon.icns in \$PROJECT_DIR) and re-run to fix."
fi

# --- rpaths -------------------------------------------------------------------
# The build-tree binary links with @executable_path (SDK dylibs live beside
# it). The bundle additionally needs @executable_path/../Frameworks so the
# runtime's dlopen("libvulkan.1.dylib") resolves to the bundled loader.
has_rpath() {  # $1=file  $2=rpath
    otool -l "$1" 2>/dev/null | grep -A2 "LC_RPATH" | grep -q "path $2 "
}
add_rpath() {  # $1=file  $2=rpath
    if has_rpath "$1" "$2"; then
        log "    rpath $2 already present"
    else
        if ! install_name_tool -add_rpath "$2" "$1" 2>/dev/null; then
            die "install_name_tool -add_rpath '$2' failed on $1 — binary was linked without -headerpad_max_install_names; relink with that flag"
        fi
        log "    rpath $2 added"
    fi
}
log "Ensuring rpaths on the executable"
add_rpath "$EXE" "@executable_path"
add_rpath "$EXE" "@executable_path/../Frameworks"

# --- closure gate --------------------------------------------------------------
# Every Mach-O in the bundle must reference only system paths or @-relative
# install names, and carry only @-prefixed rpaths (relocatability).
log "Closure gate: scanning every Mach-O for absolute third-party references"
gate_fail=0
MACHOS="$EXE"
while IFS= read -r dylib; do
    MACHOS="$MACHOS
$dylib"
done <<EOF
$(find "$APP" -name '*.dylib')
EOF
while IFS= read -r macho; do
    [ -n "$macho" ] || continue
    bad_deps="$(otool -L "$macho" | tail -n +2 | awk '{print $1}' | grep -E '^/' | grep -vE '^/usr/lib/|^/System/' || true)"
    if [ -n "$bad_deps" ]; then
        log "    FAIL: $macho has absolute non-system dependencies:"
        printf '%s\n' "$bad_deps" | sed 's/^/      /'
        gate_fail=1
    fi
    bad_rpaths="$(otool -l "$macho" | grep -A2 "LC_RPATH" | awk '/path /{print $2}' | grep -E '^/' || true)"
    if [ -n "$bad_rpaths" ]; then
        log "    FAIL: $macho has absolute (non-relocatable) rpaths:"
        printf '%s\n' "$bad_rpaths" | sed 's/^/      /'
        gate_fail=1
    fi
done <<EOF
$MACHOS
EOF
[ "$gate_fail" -eq 0 ] || die "closure gate FAILED — bundle is not self-contained"
log "    OK: zero absolute third-party references; all rpaths relocatable"

# --- ad-hoc codesign -----------------------------------------------------------
if [ -n "${ENTITLEMENTS:-}" ]; then
    [ -f "$ENTITLEMENTS" ] || die "entitlements file not found: $ENTITLEMENTS"
    log "Ad-hoc codesigning with entitlements: $ENTITLEMENTS"
    codesign --force --sign - --deep --entitlements "$ENTITLEMENTS" "$APP"
else
    log "Ad-hoc codesigning: codesign --force --sign - --deep (no entitlements, matching the reference bundle)"
    codesign --force --sign - --deep "$APP"
fi
codesign --verify --deep "$APP"
log "codesign verify OK"

# --- summary --------------------------------------------------------------------
log "Done: $APP"
du -sh "$APP" | sed 's/^/    size: /'
log "Launch with:  open \"$APP\""
log "Note: the app code should point VK_ICD_FILENAMES at"
log "      Contents/Resources/vulkan/share/vulkan/icd.d/MoltenVK_icd.json when"
log "      running from the bundle (see Magna Carta II's magnacarta2_app.h"
log "      OnPreSetup for the reference implementation)."