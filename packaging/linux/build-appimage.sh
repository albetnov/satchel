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

# linuxdeploy's Qt plugin aborts when a Qt plugin (distro Qt ships extra
# plugins with optional dependencies) needs a library that is not installed.
# Only in that case, point QMAKE at a wrapper reporting a symlink tree of the
# plugin directory without the plugins whose dependencies do not resolve.
real_qmake=${QMAKE:-$(command -v qmake6 || command -v qmake || true)}
[[ -n "$real_qmake" ]] || { echo "Set QMAKE to the Qt 6 qmake executable." >&2; exit 1; }
export QMAKE="$real_qmake"
real_plugins=$("$real_qmake" -query QT_INSTALL_PLUGINS)
broken_plugins=()
while IFS= read -r plugin; do
    if ldd "$plugin" 2>/dev/null | grep -q "not found"; then
        broken_plugins+=("${plugin#$real_plugins/}")
    fi
done < <(find "$real_plugins" -name '*.so')
if ((${#broken_plugins[@]})); then
    echo "Excluding Qt plugins with unresolved dependencies:" >&2
    printf '  %s\n' "${broken_plugins[@]}" >&2
    filtered_plugins="$root/build/appimage/qt-plugins"
    cmake -E rm -rf "$filtered_plugins"
    mkdir -p "$filtered_plugins"
    cp -rs "$real_plugins"/. "$filtered_plugins"/
    for plugin in "${broken_plugins[@]}"; do
        rm -f "$filtered_plugins/$plugin"
    done
    qmake_wrapper="$root/build/appimage/qmake-filtered-plugins"
    cat > "$qmake_wrapper" <<EOF
#!/bin/sh
if [ "\$1" = "-query" ] && [ \$# -eq 2 ] && [ "\$2" = "QT_INSTALL_PLUGINS" ]; then
    echo "$filtered_plugins"
    exit 0
fi
out=\$("$real_qmake" "\$@")
if [ "\$1" = "-query" ]; then
    printf '%s\n' "\$out" | sed "s|^QT_INSTALL_PLUGINS:.*|QT_INSTALL_PLUGINS:$filtered_plugins|"
else
    printf '%s\n' "\$out"
fi
EOF
    chmod +x "$qmake_wrapper"
    export QMAKE="$qmake_wrapper"
fi

export APPIMAGE_EXTRACT_AND_RUN=1
export NO_STRIP=1
export QML_SOURCES_PATHS="$root/src/app"
export EXTRA_PLATFORM_PLUGINS="libqoffscreen.so;libqwayland.so"
export LDAI_OUTPUT="$output"
"$linuxdeploy" --appdir "$appdir" --executable "$root/bin/rdr2-mod-manager" \
    --desktop-file "$root/packaging/linux/satchel.desktop" \
    --icon-file "$icon" --custom-apprun "$root/packaging/linux/AppRun" --plugin qt --output appimage
