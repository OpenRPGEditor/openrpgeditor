#!/usr/bin/env bash
# Build the editor, ore_asbuild and ore_convert first. No network or FUSE
# mount is needed when using the x86_64 linuxdeploy AppImage distribution.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
build=$(realpath "${1:-$root/build}")
name=OpenRPGEditor
output=$build/$name-x86_64.AppImage
deploy=$(command -v "${LINUXDEPLOY:-linuxdeploy}")
deploy=$(realpath "$deploy")
if [[ $(uname -m) != x86_64 ]]; then
    echo "This package requires a native x86_64 build." >&2
    exit 1
fi
for tool in "$name" ore_asbuild ore_convert; do
    if [[ ! -x $build/$tool ]]; then
        echo "Missing $build/$tool. Build with cmake --build '$build' --target OpenRPGEditor ore_asbuild ore_convert" >&2
        exit 1
    fi
done

work=$(mktemp -d "$build/.appimage.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
cd "$work"
export TMPDIR=$work ARCH=x86_64
unset DESTDIR LD_LIBRARY_PATH
app=$work/AppDir
prefix=$work/install

# Keep dependency development packages out of the runtime image.
cmake --install "$build" --prefix "$prefix" --component Unspecified
install -Dm755 "$prefix/bin/$name" "$app/usr/bin/$name"
install -m755 "$build/ore_asbuild" "$build/ore_convert" "$app/usr/bin/"
for file in "applications/$name.desktop" "icons/hicolor/scalable/apps/$name.svg" "$name/icon-license.txt" "$name/QuickJS-NG.LICENSE"; do
    install -Dm644 "$prefix/share/$file" "$app/usr/share/$file"
done
cmp "$build/QuickJS-NG.LICENSE" "$app/usr/share/$name/QuickJS-NG.LICENSE"
install -m644 "$root/LICENSE" "$app/usr/share/$name/LICENSE"
if command -v desktop-file-validate >/dev/null; then
    desktop-file-validate "$app/usr/share/applications/$name.desktop"
fi

# linuxdeploy ships a matching appimagetool. Reuse its local type-2
# runtime to prevent appimagetool fetching one on every build.
"$deploy" --appimage-extract >/dev/null
runtime=$work/runtime
offset=$("$deploy" --appimage-offset)
[[ $offset =~ ^[1-9][0-9]*$ ]]
head -c "$offset" "$deploy" > "$runtime"
# The launcher must never offer an update to linuxdeploy itself.
read -r start length < <(readelf -SW "$runtime" | awk '$2 == ".upd_info" {print $5, $6}')
dd if=/dev/zero of="$runtime" bs=1 seek="$((16#$start))" count="$((16#$length))" conv=notrunc status=none

# The bundled strip can predate GNU RELR sections. Leave system libraries
# intact and strip only our own staged copies with the build host's tool.
strip --strip-debug "$app/usr/bin/"*
NO_STRIP=1 ./squashfs-root/AppRun --appdir "$app"
for binary in "$app/usr/bin/"*; do
    dependencies=$(ldd "$binary")
    if [[ $dependencies == *'not found'* ]]; then
        echo "$dependencies" >&2
        exit 1
    fi
done

tool=./squashfs-root/plugins/linuxdeploy-plugin-appimage/usr/bin/appimagetool
"$tool" --runtime-file "$runtime" --no-appstream "$app" "$work/$name.AppImage"
# Verify the packed image with no dependency on prior editor settings.
mkdir "$work/home"
export HOME=$work/home XDG_CONFIG_HOME=$work/home XDG_CACHE_HOME=$work/home
export SDL_VIDEO_DRIVER=offscreen SDL_RENDER_DRIVER=opengl
"$work/$name.AppImage" --appimage-extract-and-run --snapshot "$work/check.ppm"
test -s "$work/check.ppm"
mv --backup=numbered "$work/$name.AppImage" "$output"
echo "Created $output"
