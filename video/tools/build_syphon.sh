#!/usr/bin/env bash
# Build the pinned OpenGL + Metal framework for one native Rack package.
set -euo pipefail
arch=${1:?expected x86_64 or arm64}
case "$arch" in x86_64|arm64) ;; *) exit 2 ;; esac
out="$PWD/dep/syphon-$arch"
mkdir -p "$out"
work=$(mktemp -d "$out/build.XXXXXXXX")
rev=f4761677a45b8034a3c2069ec0f3d2553da81fba
curl -fsSL --retry 3 "https://codeload.github.com/Syphon/Syphon-Framework/tar.gz/$rev" -o "$work/src.tgz"
echo "a3766088c46588c42b087f4e5ff7ae7bb0f83292af59a0aeb8bba69eba5311c5  $work/src.tgz" | shasum -a 256 -c -
tar -xzf "$work/src.tgz" -C "$work"
src="$work/Syphon-Framework-$rev"
# Xcode 26 can install Metal separately. Prefer a complete local toolchain.
if ! xcrun -sdk macosx metal -v >/dev/null 2>&1 && [[ -d /Applications/Xcode_16.4.app ]]; then
    export DEVELOPER_DIR=/Applications/Xcode_16.4.app/Contents/Developer
fi
xcodebuild -quiet -project "$src/Syphon.xcodeproj" -target Syphon -configuration Release \
    ARCHS="$arch" ONLY_ACTIVE_ARCH=NO MACOSX_DEPLOYMENT_TARGET=11.0 \
    CODE_SIGNING_ALLOWED=NO SYMROOT="$work/products" OBJROOT="$work/objects" \
    CONFIGURATION_BUILD_DIR="$work/products" build
fw="$work/products/Syphon.framework"
bin="$fw/Versions/A/Syphon"
lipo "$bin" -verify_arch "$arch"
otool -D "$bin" | grep -Fx '@rpath/Syphon.framework/Versions/A/Syphon'
codesign --force --sign - "$fw"
codesign --verify "$fw"
ditto "$fw" "$out/Syphon.framework"
cp "$src/License.txt" "$out/Syphon-License.txt"
