#!/bin/sh
# The DMG to give other people: one app for Apple Silicon and Intel Macs, macOS 12 Monterey and later.
# Same recipe as CI (official Qt universal SDK + Manifold built for both architectures), run on this Mac.
# One-time setup (about 1 GB in ~/facet-deps):
#   uv tool run --from aqtinstall aqt install-qt mac desktop 6.8.3 clang_64 -m qtshadertools -O ~/facet-deps/Qt
#   git clone --depth 1 --branch v3.5.4 https://github.com/elalish/manifold.git ~/facet-deps/manifold-src
#   cmake -S ~/facet-deps/manifold-src -B ~/facet-deps/manifold-build -G Ninja -DCMAKE_BUILD_TYPE=Release \
#     -DMANIFOLD_TEST=OFF -DMANIFOLD_CBIND=OFF -DMANIFOLD_PAR=OFF -DBUILD_SHARED_LIBS=OFF \
#     -DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew -DCMAKE_INSTALL_PREFIX=$HOME/facet-deps/manifold "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0
#   cmake --build ~/facet-deps/manifold-build && cmake --install ~/facet-deps/manifold-build
# Usage: tools/package-mac-universal.sh   (from the repo root) → release/Facet-<version>-mac-universal.dmg
set -e
DEPS=$HOME/facet-deps
QT=$(ls -d "$DEPS"/Qt/6.*/macos | tail -1)
VER=$(sed -n 's/^project(Facet VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
B=build.noindex/universal
cmake -S . -B $B -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT;$DEPS/manifold" -DQT_NO_PRIVATE_MODULE_WARNING=ON \
  "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
  -DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew `# Homebrew's libraries are this Mac's only (arm64, newest macOS)` \
  -DWrapOpenGL_AGL="$(xcrun --show-sdk-path)/System/Library/Frameworks/OpenGL.framework" `# Qt 6.8 asks for AGL, gone from new SDKs` >/dev/null
cmake --build $B
$B/core_test >/dev/null || { echo "core tests failed — not packaging"; exit 1; }
rm -rf $B/dist && (cd $B && cpack -B dist >/dev/null)
DMG=$(ls $B/dist/*.dmg | head -1)

# check what is inside before calling it universal: every binary has both architectures and asks for macOS 12 at most
MNT=$(mktemp -d)
hdiutil attach "$DMG" -nobrowse -readonly -mountpoint "$MNT" >/dev/null
APP=$(ls -d "$MNT"/*.app | head -1)
BAD=0
for f in $(find "$APP/Contents" -type f -perm +111 -o -type f -name '*.dylib'); do
  file -b "$f" | grep -q Mach-O || continue
  archs=$(lipo -archs "$f" 2>/dev/null)
  case "$archs" in *arm64*x86_64*|*x86_64*arm64*) ;; *) echo "not universal: $f ($archs)"; BAD=1 ;; esac
  minos=$(otool -l "$f" | awk '/LC_BUILD_VERSION/{b=1} b&&/minos/{print $2; exit}')
  [ -n "$minos" ] && [ "${minos%%.*}" -gt 12 ] && { echo "needs macOS $minos: $f"; BAD=1; }
done
otool -L "$APP/Contents/MacOS/"* | grep -q /opt/homebrew && { echo "links Homebrew"; BAD=1; }
codesign --verify --deep "$APP" || BAD=1
hdiutil detach "$MNT" >/dev/null
[ $BAD = 0 ] || { echo "NOT shipping $DMG"; exit 1; }
mkdir -p release
cp "$DMG" "release/Facet-$VER-mac-universal.dmg"
touch release/.metadata_never_index
echo "release/Facet-$VER-mac-universal.dmg  $(du -sh "release/Facet-$VER-mac-universal.dmg" | cut -f1)  (Apple Silicon + Intel, macOS 12+)"
