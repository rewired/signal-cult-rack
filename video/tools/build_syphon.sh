#!/usr/bin/env bash
# Build the pinned OpenGL-only test framework for one native Rack package.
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
test "$(uname -m)" = "$arch"
fw="$work/Syphon.framework"
version="$fw/Versions/A"
mkdir -p "$version/Headers" "$version/Resources" "$work/objects"
ln -s A "$fw/Versions/Current"
for name in Headers Resources Syphon; do
    ln -s "Versions/Current/$name" "$fw/$name"
done
cp "$src/Info.plist" "$version/Resources/"
plist="$version/Resources/Info.plist"
plutil -replace CFBundleExecutable -string Syphon "$plist"
plutil -replace CFBundleName -string Syphon "$plist"
plutil -replace CFBundleIdentifier -string info.v002.Syphon "$plist"

# Follow the pinned Release target, excluding the Metal renderer and shader.
for h in "$src"/*.h; do
    case "$h" in *Metal*) continue;; esac
    cp "$h" "$version/Headers/"
done
grep -v 'SyphonMetal' "$src/Syphon.h" > "$version/Headers/Syphon.h"
sed -nE 's|^.* /\* (Syphon[A-Za-z]+\.[mc]) in Sources \*/,.*$|\1|p' \
    "$src/Syphon.xcodeproj/project.pbxproj" | grep -v Metal | sort -u > "$work/units"
test "$(wc -l < "$work/units")" -eq 31
ln -s "$src" "$work/Syphon"
flags=(-arch "$arch" -mmacosx-version-min=11.0 -O2 -fPIC -fblocks
       -DSYPHON_CORE_SHARE -DGL_SILENCE_DEPRECATION -I"$work" -I"$src" -include "$src/Syphon_Prefix.pch")
while read -r unit; do
    echo "Compiling $unit"
    case "$unit" in
        *.m) clang "${flags[@]}" -fobjc-arc -c "$src/$unit" -o "$work/objects/$unit.o" ;;
        *.c) clang "${flags[@]}" -c "$src/$unit" -o "$work/objects/$unit.o" ;;
    esac
done < "$work/units"
bin="$version/Syphon"
clang -arch "$arch" -mmacosx-version-min=11.0 -dynamiclib -install_name @rpath/Syphon.framework/Versions/A/Syphon \
    -compatibility_version 1.0 -current_version 1.0 "$work"/objects/*.o \
    -framework Cocoa -framework IOSurface -framework OpenGL -framework CoreFoundation -o "$bin"
lipo "$bin" -verify_arch "$arch"
otool -L "$bin" | tee "$work/libs"
nm -g "$bin" > "$work/symbols"
if grep -Ei 'Metal(K(it)?)?\.framework|SyphonMetal|SyphonServerRendererMetal|_MTLCreate' "$work/libs" "$work/symbols"; then
    exit 1
fi
for cls in SyphonServerDirectory SyphonOpenGLClient SyphonOpenGLServer; do
    grep -F "_OBJC_CLASS_\$_$cls" "$work/symbols"
done
codesign --force --sign - "$fw"
codesign --verify "$fw"
ditto "$fw" "$out/Syphon.framework"
cp "$src/License.txt" "$out/Syphon-License.txt"
