#!/bin/sh
# LOCAL ONLY: links against Homebrew Qt, so the app runs only on THIS Mac's macOS version (it once shipped a
# macOS-27-only DMG to a tester). Installers for other people: tools/package-mac-universal.sh (or CI artifacts
# Facet-macos / Facet-windows).
# Build a self-contained Facet.app + DMG and install it to /Applications.
# Usage: tools/package-mac.sh            (run from the repo root)
set -e
VER=$(sed -n 's/^project(Facet VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
cmake -S . -B build.noindex/rel -G Ninja -DCMAKE_PREFIX_PATH=/opt/homebrew -DQT_NO_PRIVATE_MODULE_WARNING=ON >/dev/null
cmake --build build.noindex/rel
./build.noindex/rel/core_test >/dev/null || { echo "core tests failed — not packaging"; exit 1; }

mkdir -p release && rm -rf release/Facet.app release/Facet-*-arm64.dmg && cp -R build.noindex/rel/Facet.app release/  # leaves the universal DMG alone
A=release/Facet.app/Contents
# the development build is "Facet Dev"; the installed app is Facet
/usr/libexec/PlistBuddy -c "Set :CFBundleName Facet" -c "Set :CFBundleDisplayName Facet" -c "Set :CFBundleIdentifier in.facet.cad" $A/Info.plist
/opt/homebrew/opt/qt/bin/macdeployqt release/Facet.app -always-overwrite -libpath=/opt/homebrew/opt/qt/lib -libpath=/opt/homebrew/lib >/dev/null 2>&1 || true

# drop plugins/frameworks Facet never loads (QML, virtual keyboard, network…)
rm -rf $A/PlugIns/platforminputcontexts $A/PlugIns/virtualkeyboard $A/PlugIns/qmltooling $A/PlugIns/generic $A/PlugIns/tls \
       $A/PlugIns/networkinformation $A/PlugIns/sqldrivers $A/PlugIns/iconengines $A/PlugIns/imageformats/libqpdf.dylib $A/PlugIns/imageformats/libqsvg.dylib
BINS=$(find $A -type f -exec sh -c 'file -b "$1" | grep -q Mach-O && echo "$1"' _ {} \;)
for pass in 1 2 3; do  # a framework is kept only if some *other* binary links it
  BINS=$(find $A -type f -exec sh -c 'file -b "$1" | grep -q Mach-O && echo "$1"' _ {} \;)
  for fw in $A/Frameworks/*.framework; do
    n=$(basename "$fw" .framework)
    used=$(for f in $BINS; do [ "${f#"$fw"/}" != "$f" ] && continue; otool -L "$f" 2>/dev/null | tail -n +2; done | grep -c "$n.framework" || true)
    [ "$used" = "0" ] && rm -rf "$fw"
  done
done

# make every library self-contained: no Homebrew ids, references or search paths
BINS=$(find $A -type f -exec sh -c 'file -b "$1" | grep -q Mach-O && echo "$1"' _ {} \;)
for f in $BINS; do
  otool -D "$f" 2>/dev/null | tail -n +2 | grep -q /opt/homebrew && install_name_tool -id "@executable_path/../Frameworks/$(basename "$f")" "$f" 2>/dev/null
  for dep in $(otool -L "$f" 2>/dev/null | tail -n +2 | grep -o "/opt/homebrew[^ ]*"); do
    install_name_tool -change "$dep" "@executable_path/../Frameworks/$(basename "$dep")" "$f" 2>/dev/null
  done
  for rp in $(otool -l "$f" 2>/dev/null | grep -A2 LC_RPATH | sed -n 's/ *path \(.*\) (offset.*/\1/p' | grep /opt/homebrew); do
    install_name_tool -delete_rpath "$rp" "$f" 2>/dev/null
  done
done
otool -l $A/MacOS/Facet | grep -q "@executable_path/../Frameworks" || install_name_tool -add_rpath "@executable_path/../Frameworks" $A/MacOS/Facet
LEFT=$(for f in $BINS; do otool -L "$f" 2>/dev/null | tail -n +2; otool -l "$f" 2>/dev/null | grep -A2 LC_RPATH; done | grep -c /opt/homebrew || true)
[ "$LEFT" = "0" ] || { echo "still $LEFT Homebrew references"; exit 1; }

# ad-hoc signature (Developer ID + notarisation once the Apple account exists)
codesign --force --deep -s - release/Facet.app
codesign --verify --deep release/Facet.app
hdiutil create -volname Facet -srcfolder release/Facet.app -ov -format UDZO "release/Facet-$VER-arm64.dmg" >/dev/null 2>&1
rm -rf /Applications/Facet.app && cp -R release/Facet.app /Applications/
echo "LOCAL install only (runs on this macOS version). To share: tools/package-mac-universal.sh"; echo "Facet $VER: $(du -sh release/Facet.app | cut -f1) app, $(du -sh release/Facet-$VER-arm64.dmg | cut -f1) dmg, installed to /Applications"
rm -rf release/Facet.app; touch release/.metadata_never_index  # one Facet on this Mac: /Applications
LSR=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
$LSR -u "$(pwd -P)/build.noindex/rel/Facet.app" 2>/dev/null || true  # the dev build stays out of Launchpad
