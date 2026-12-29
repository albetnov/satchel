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
# It also deploys every KDE image-format plugin (with large codec libraries
# such as HEIF/AVIF/JPEG XL support that Satchel does not need) and all Qt
# translations (Satchel installs no translator). Point QMAKE at a wrapper
# reporting a plugin tree without the excluded plugins and an empty
# translations directory.
real_qmake=${QMAKE:-$(command -v qmake6 || command -v qmake || true)}
[[ -n "$real_qmake" ]] || { echo "Set QMAKE to the Qt 6 qmake executable." >&2; exit 1; }
real_plugins=$("$real_qmake" -query QT_INSTALL_PLUGINS)
excluded_plugins=()
while IFS= read -r plugin; do
    if ldd "$plugin" 2>/dev/null | grep -q "not found"; then
        excluded_plugins+=("${plugin#$real_plugins/}")
    fi
done < <(find "$real_plugins" -name '*.so')
if [[ -d "$real_plugins/imageformats" ]]; then
    while IFS= read -r plugin; do
        excluded_plugins+=("${plugin#$real_plugins/}")
    done < <(find "$real_plugins/imageformats" -maxdepth 1 -name 'kimg_*.so')
fi
filtered_plugins="$real_plugins"
real_qml=$("$real_qmake" -query QT_INSTALL_QML)
filtered_qml="$real_qml"
if ((${#excluded_plugins[@]})); then
    echo "Excluding Qt plugins:" >&2
    printf '  %s\n' "${excluded_plugins[@]}" | sort -u >&2
    filtered_plugins="$root/build/appimage/qt-plugins"
    cmake -E rm -rf "$filtered_plugins"
    mkdir -p "$filtered_plugins"
    cp -rs "$real_plugins"/. "$filtered_plugins"/
    for plugin in "${excluded_plugins[@]}"; do
        rm -f "$filtered_plugins/$plugin"
    done
    # Satchel forces the Basic QuickControls2 style (see main.cpp), so the
    # other style QML modules and their libraries are never loaded. Drop
    # them from the QML tree linuxdeploy scans. Only done together with the
    # filtered plugin tree above, so other Qt installations are untouched.
    # The Qt plugin logs a "Missing qml module" error for each excluded style
    # (they are on its hardcoded module list) but still completes.
    filtered_qml="$root/build/appimage/qt-qml"
    cmake -E rm -rf "$filtered_qml"
    mkdir -p "$filtered_qml"
    cp -rs "$real_qml"/. "$filtered_qml"/
    rm -rf "$filtered_qml/QtQuick/Controls/FluentWinUI3" \
        "$filtered_qml/QtQuick/Controls/Fusion" \
        "$filtered_qml/QtQuick/Controls/Imagine" \
        "$filtered_qml/QtQuick/Controls/Material" \
        "$filtered_qml/QtQuick/Controls/Universal"
fi
# linuxdeploy's Qt plugin does not deploy the Wayland client buffer
# integration, without which Qt Quick cannot create an OpenGL context on
# Wayland and aborts. Copy it and its wayland libraries into the AppDir;
# libEGL/libGL are deliberately left to the host (linuxdeploy blacklist).
wayland_egl="$real_plugins/wayland-graphics-integration-client/libqt-plugin-wayland-egl.so"
if [[ -f "$wayland_egl" ]]; then
    mkdir -p "$appdir/usr/plugins/wayland-graphics-integration-client" "$appdir/usr/lib"
    cp "$wayland_egl" "$appdir/usr/plugins/wayland-graphics-integration-client/"
    for lib in libwayland-client.so.0 libwayland-egl.so.1 libwayland-cursor.so.0; do
        resolved=$(ldd "$wayland_egl" | awk -v lib="$lib" '$1 == lib {print $3}')
        if [[ -n "$resolved" && -f "$resolved" ]]; then
            cp "$resolved" "$appdir/usr/lib/$lib"
        fi
    done
fi
filtered_translations="$root/build/appimage/qt-translations"
cmake -E rm -rf "$filtered_translations"
mkdir -p "$filtered_translations"
qmake_wrapper="$root/build/appimage/qmake-filtered-plugins"
cat > "$qmake_wrapper" <<EOF
#!/bin/sh
if [ "\$1" = "-query" ] && [ \$# -eq 2 ]; then
    case "\$2" in
        QT_INSTALL_PLUGINS) echo "$filtered_plugins"; exit 0 ;;
        QT_INSTALL_QML) echo "$filtered_qml"; exit 0 ;;
        QT_INSTALL_TRANSLATIONS) echo "$filtered_translations"; exit 0 ;;
    esac
fi
out=\$("$real_qmake" "\$@")
if [ "\$1" = "-query" ]; then
    printf '%s\n' "\$out" | sed \
        -e "s|^QT_INSTALL_PLUGINS:.*|QT_INSTALL_PLUGINS:$filtered_plugins|" \
        -e "s|^QT_INSTALL_QML:.*|QT_INSTALL_QML:$filtered_qml|" \
        -e "s|^QT_INSTALL_TRANSLATIONS:.*|QT_INSTALL_TRANSLATIONS:$filtered_translations|"
else
    printf '%s\n' "\$out"
fi
EOF
chmod +x "$qmake_wrapper"
export QMAKE="$qmake_wrapper"

# Satchel's SQLite data store needs Qt's QSQLITE driver at runtime. Never let
# the plugin filter above silently drop it.
if [[ ! -f "$filtered_plugins/sqldrivers/libqsqlite.so" ]]; then
    echo "Qt SQLite driver missing from $filtered_plugins -- refusing to build AppImage" >&2
    exit 1
fi

export APPIMAGE_EXTRACT_AND_RUN=1
export NO_STRIP=1
export QML_SOURCES_PATHS="$root/src/app"
# Only force-deploy platform plugins that survived the filter above; on CI
# runners libqwayland.so is excluded when its Wayland dependencies are absent,
# and linuxdeploy aborts if asked to deploy a removed plugin.
extra_platform_plugins="libqoffscreen.so"
if [[ -f "$filtered_plugins/platforms/libqwayland.so" ]]; then
    extra_platform_plugins="libqoffscreen.so;libqwayland.so"
fi
export EXTRA_PLATFORM_PLUGINS="$extra_platform_plugins"
export LDAI_OUTPUT="$output"
"$linuxdeploy" --appdir "$appdir" --executable "$root/bin/satchel" \
    --desktop-file "$root/packaging/linux/satchel.desktop" \
    --icon-file "$icon" --custom-apprun "$root/packaging/linux/AppRun" --plugin qt --output appimage

# Satchel uses QtKeychain for the Nexus API key; make sure its runtime was bundled.
if ! find "$appdir" -name 'libqt6keychain.so*' -print -quit | grep -q .; then
    echo "QtKeychain runtime (libqt6keychain.so) missing from $appdir -- refusing to ship AppImage" >&2
    exit 1
fi
