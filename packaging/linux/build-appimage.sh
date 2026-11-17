#!/usr/bin/env bash
set -euo pipefail

root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
appdir="$root/build/appimage/AppDir"
icon="$root/build/appimage/satchel.png"
output=${1:?Pass the absolute AppImage output path}
linuxdeploy=${LINUXDEPLOY:?Set LINUXDEPLOY to the linuxdeploy executable}
runtime_source=${APPIMAGE_RUNTIME_SOURCE:?Set APPIMAGE_RUNTIME_SOURCE to the runtime source archive}

cmake -E rm -rf "$appdir"
mkdir -p "$appdir/usr/share/doc/satchel"
convert "$root/assets/icon.png" -resize 512x512 "$icon"
cp "$root/LICENSE" "$appdir/usr/share/doc/satchel/LICENSE"
cp -R "$root/assets/licenses" "$appdir/usr/share/doc/satchel/licenses"
cp "$root/assets/fonts/OFL.txt" "$appdir/usr/share/doc/satchel/FiraSansCondensed-OFL.txt"
cp "$root/packaging/linux/APPIMAGE-NOTICES.txt" "$appdir/usr/share/doc/satchel/"
tar -xOf "$runtime_source" type2-runtime-fedfad51acc2860b2916a1eef32ba4a500ff31ef/LICENSE > "$appdir/usr/share/doc/satchel/appimage-runtime-LICENSE.txt"
if [[ -d /var/lib/dpkg ]]; then
    for notice in /usr/share/doc/*/copyright; do
        [[ -f "$notice" ]] || continue
        package=$(basename "$(dirname "$notice")")
        mkdir -p "$appdir/usr/share/doc/satchel/system-packages/$package"
        cp "$notice" "$appdir/usr/share/doc/satchel/system-packages/$package/copyright"
    done
fi

export APPIMAGE_EXTRACT_AND_RUN=1
export NO_STRIP=1
export QML_SOURCES_PATHS="$root/src/app"
export EXTRA_PLATFORM_PLUGINS="libqoffscreen.so;libqwayland.so"
export LDAI_OUTPUT="$output"
"$linuxdeploy" --appdir "$appdir" --executable "$root/bin/rdr2-mod-manager" \
    --desktop-file "$root/packaging/linux/satchel.desktop" \
    --icon-file "$icon" --custom-apprun "$root/packaging/linux/AppRun" --plugin qt --output appimage
