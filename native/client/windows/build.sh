#!/bin/bash
# Build the Windows BarSteak client package (32-bit) with MinGW-w64 on macOS.
#   native/client/windows/build.sh [output-dir]   (default builds/windows-client/package)
# Package: BarSteakLaunch.exe (the bootstrap Steam starts), the installer
# scripts, and app\ (BarSteakLaunch.exe again as the version's launcher, the
# module, the Singleplayer server, VERSION), which installs to
# %LOCALAPPDATA%\BarSteak\versions\<serial>\. Also writes the signed update
# release of the same version (builds/client-update/release,
# research/docs/CLIENT_UPDATES.md); publish it with
# research/tools/client_update/publish.sh --platform windows.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
out="${1:-$root/builds/windows-client/package}"
cxx="${MINGW_CXX:-i686-w64-mingw32-g++}"
version="$(date +%Y.%m.%d.%H%M)"
serial="$(date -u +%Y%m%d%H%M%S)"
rm -rf "$out/app" "$out/server" "$out/barsteak_client.dll"
mkdir -p "$out/plugins" "$out/app"
# --no-insert-timestamp: an unchanged source builds to the same file, so the
# updater does not replace the launcher with a new, unknown file each release
# (antivirus reputation, USER-REPORTED 2026-11-10: Windows Security flagged a
# player's BarSteakLaunch.exe). Version information and a manifest go in too.
flags=(-std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type -static -static-libgcc -static-libstdc++ -s -Wl,--no-insert-timestamp)
windres="${MINGW_WINDRES:-i686-w64-mingw32-windres}"
res="$root/builds/windows-client/res"; mkdir -p "$res"
"$windres" --include-dir "$here" '-DBS_MANIFEST=\"barsteak_launch.manifest\"' -DBS_FILETYPE=VFT_APP '-DBS_NAME=\"BarSteakLaunch.exe\"' \
  '-DBS_DESCRIPTION=\"BarSteak launcher for StarBreak\"' "$here/barsteak_version.rc" -O coff -o "$res/launch_res.o"
"$windres" --include-dir "$here" -DBS_FILETYPE=VFT_DLL '-DBS_NAME=\"barsteak_client.dll\"' \
  '-DBS_DESCRIPTION=\"BarSteak module for the StarBreak game client\"' "$here/barsteak_version.rc" -O coff -o "$res/client_res.o"
# Scene-texture regions: the server's stock .d layout -> the sprites this
# client loaded. Generated beside the sources (native/client/texture_layouts.h,
# also included by the Mac module, retail_menu.cpp).
python3 -I "$here/gen_texture_layouts.py" "$root/game/assets/texture_layouts.json" "$root/game/assets/texture" "$here/../texture_layouts.h"
"$cxx" "${flags[@]}" -shared -Wl,--kill-at -o "$out/app/barsteak_client.dll" "$here/barsteak_client.cpp" "$res/client_res.o" -lws2_32
"$cxx" "${flags[@]}" -municode -mwindows -o "$out/BarSteakLaunch.exe" "$here/barsteak_launch.cpp" "$res/launch_res.o" -lws2_32 -lwinhttp
cp "$out/BarSteakLaunch.exe" "$out/app/BarSteakLaunch.exe"
# Client add-ons beside the module (research/docs/SUPERIOR_IMPLANTS.md, "Any
# base pack"): the Superior implants' and the Ancient's art as a page of its
# own, which barsteak_client.dll adds on top of whatever base pack the player
# has installed, .d, .m or modded (../addon_overlay.h). Built and checked
# here, the module's own merge included (research/tools/client_addons; needs
# Pillow, numpy and clang++).
addon_dir="$root/builds/client-addons/superior_implants"
python3 "$root/research/tools/client_addons/build_addon_overlay.py" "$root" "$addon_dir" > /dev/null
python3 "$root/research/tools/client_addons/verify_addon_overlay.py" "$root" "$addon_dir" > /dev/null \
  || { echo "The client add-on overlay failed its check (verify_addon_overlay.py)." >&2; exit 1; }
mkdir -p "$out/app/client-addons/superior_implants"
read -r _ fragment _ page _ < "$addon_dir/overlay.txt"
cp "$addon_dir/overlay.txt" "$addon_dir/$fragment" "$addon_dir/$page" "$out/app/client-addons/superior_implants/"
# The Derelict's art (research/docs/DERELICT_PORTAL.md): the images
# barsteak_client.dll draws for barsteak.derelict: vids (the Eschaton portal's
# still, the ship's terrain, doors, scenery, decks, traps and enemies), from
# client-addons\derelict_surfaces\<name>.png. Copied from the current art and
# checked against it. On by default since the portal opened to all players
# (URGENT 2026-11-15: without it Windows players saw nothing inside);
# BARSTEAK_DERELICT_ART=0 leaves it out.
if [ "${BARSTEAK_DERELICT_ART:-1}" = 1 ]; then
  derelict_dir="$root/builds/client-addons/derelict_surfaces"
  python3 "$root/research/tools/client_addons/build_derelict_surfaces.py" "$root" "$derelict_dir" > /dev/null \
    && python3 "$root/research/tools/client_addons/build_derelict_surfaces.py" "$root" "$derelict_dir" --check > /dev/null \
    || { echo "The Derelict art add-on could not be built (build_derelict_surfaces.py)." >&2; exit 1; }
  mkdir -p "$out/app/client-addons/derelict_surfaces"
  cp "$derelict_dir/"*.png "$derelict_dir/addon.txt" "$out/app/client-addons/derelict_surfaces/"
fi
cp "$here/barsteak.ini" "$here/installer/INSTALL.cmd" "$here/installer/UNINSTALL.cmd" "$here/installer/install.ps1" "$here/installer/README.txt" "$out/"
cp "$here/sbpe_plugin/barsteak.py" "$out/plugins/"
# Singleplayer server, if one is staged in builds/windows-client/server; without
# it the package still works, minus SINGLEPLAYER. Its builder, build_server.sh,
# exported the Godot server and was removed with Godot on 2026-11-29; there is
# no Windows build of the C++ server yet.
if [ -f "$root/builds/windows-client/server/BarSteakServer.exe" ]; then
  cp -c -R "$root/builds/windows-client/server" "$out/app/server" 2>/dev/null || cp -R "$root/builds/windows-client/server" "$out/app/server"
else
  echo "Note: no Singleplayer server staged in builds/windows-client/server; packaging without it." >&2
fi
# Windows text files: CRLF, ASCII only (Windows PowerShell 5.1 reads BOM-less scripts as ANSI)
for f in barsteak.ini INSTALL.cmd UNINSTALL.cmd install.ps1 README.txt; do
  if LC_ALL=C grep -q '[^ -~[:space:]]' "$out/$f"; then echo "non-ASCII text in $f" >&2; exit 1; fi
  perl -pi -e 's/\r?\n/\r\n/' "$out/$f"
done
python3 -I "$here/verify_offline.py" "$out/app/barsteak_client.dll" "${BARSTEAK_WINDOWS_GAME:-$root/builds/windows-client/game/mvmmoclient.exe}"
printf '%s\n' "$version" > "$out/VERSION"
printf '%s\n' "$version" > "$out/app/VERSION"
printf '%s\n' "$serial" > "$out/SERIAL"
# The signed update release of this version; the installer keeps its manifest.
boot="$(dirname "$out")/boot"
rm -rf "$boot"; mkdir -p "$boot"
cp -p "$out/BarSteakLaunch.exe" "$boot/"
"$root/research/tools/client_update/make_release.sh" --platform windows --app "$out/app" --boot "$boot" \
  --out "$root/builds/client-update/release" --serial "$serial" --version "$version"
cp "$root/builds/client-update/release/windows/manifest" "$out/manifest"
(cd "$out" && shasum -a 256 BarSteakLaunch.exe app/barsteak_client.dll > SHA256SUMS.txt)
zip_path="$(dirname "$out")/BarSteak-Windows-$(date +%Y%m%d).zip"
rm -f "$zip_path"
(cd "$out" && zip -q -r -X "$zip_path" . -x '.*')
echo "Built $out and $zip_path (version $version, update serial $serial)"
echo "Publish the matching update: research/tools/client_update/publish.sh --platform windows"
