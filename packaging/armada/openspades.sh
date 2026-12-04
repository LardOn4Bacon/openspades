#!/bin/sh
# Relocatable launcher for the Armada sideload tree.
# Fetches the official non-free paks on first run. They are not shipped in the archive.
set -u

# The archive root is this script's directory, including when it is started
# from somewhere else or after the tree is moved. $0 is the path used to
# launch the script, so extraction into ~/OpenSpades or any other folder works.
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$ROOT"

if [ ! -x "$ROOT/bin/openspades" ] || [ ! -f "$ROOT/lib/libGLEW.so.2.2" ]; then
	echo "This launcher must sit next to bin/ and lib/ from the same archive." >&2
	echo "Extract the whole archive into one directory (for example ~/OpenSpades)" >&2
	echo "and run $ROOT/openspades.sh. A previous extract into ~ leaves a broken" >&2
	echo "copy at ~/bin/openspades; do not launch that one." >&2
	exit 1
fi

PREF="${XDG_DATA_HOME:-$HOME/.local/share}/openspades"
RES="$PREF/Resources"
mkdir -p "$RES"

if [ ! -f "$RES/SPConfig.cfg" ] && [ -f "$ROOT/user-config.cfg" ]; then
	cp "$ROOT/user-config.cfg" "$RES/SPConfig.cfg"
	echo "Seeded $RES/SPConfig.cfg"
	echo "Edit that file while OpenSpades is closed to change the player name or name presets."
fi

# A launch with no display used to save r_renderer=sw. Put gl back unless
# OPENSPADES_RENDERER is set (for example OPENSPADES_RENDERER=sw).
# The same pass pins a 1920x1080 fullscreen desktop window. Override with
# OPENSPADES_FULLSCREEN, OPENSPADES_WIDTH, and OPENSPADES_HEIGHT.
renderer=${OPENSPADES_RENDERER:-gl}
fullscreen=${OPENSPADES_FULLSCREEN:-1}
video_width=${OPENSPADES_WIDTH:-1920}
video_height=${OPENSPADES_HEIGHT:-1080}
set_cfg() {
	key=$1
	val=$2
	if [ -f "$RES/SPConfig.cfg" ] && grep -q "^${key}:" "$RES/SPConfig.cfg"; then
		tmp=$(mktemp)
		sed "s/^${key}:.*/${key}: ${val}/" "$RES/SPConfig.cfg" >"$tmp"
		mv "$tmp" "$RES/SPConfig.cfg"
	else
		printf '%s: %s\n' "$key" "$val" >>"$RES/SPConfig.cfg"
	fi
}
set_cfg r_renderer "$renderer"
set_cfg r_fullscreen "$fullscreen"
set_cfg r_videoWidth "$video_width"
set_cfg r_videoHeight "$video_height"

if [ -z "${WAYLAND_DISPLAY:-}" ] && [ -z "${DISPLAY:-}" ]; then
	uid=$(id -u)
	runtime="/run/user/$uid"
	if [ -S "$runtime/wayland-0" ]; then
		export XDG_RUNTIME_DIR="$runtime"
		export WAYLAND_DISPLAY=wayland-0
		echo "No display was set. Using $XDG_RUNTIME_DIR/$WAYLAND_DISPLAY"
	else
		echo "OpenSpades needs a Wayland or X11 display." >&2
		echo "Start it from Desktop Mode or Game Mode." >&2
		echo "An SSH shell has neither WAYLAND_DISPLAY nor DISPLAY, and $runtime/wayland-0 was not found." >&2
		exit 1
	fi
fi

# An explicit SDL_VIDEODRIVER, including SDL_VIDEODRIVER=x11, is left as set.
if [ -n "${WAYLAND_DISPLAY:-}" ] && [ -z "${SDL_VIDEODRIVER:-}" ]; then
	export SDL_VIDEODRIVER=wayland
fi

need_paks=0
if [ ! -f "$RES/pak000-Nonfree.pak" ] || [ ! -f "$RES/font-unifont.pak" ]; then
	need_paks=1
fi

if [ "$need_paks" -eq 1 ]; then
	echo "Fetching official OpenSpades paks (r33) into $RES"
	tmp=$(mktemp -d)
	url="https://github.com/yvt/openspades-paks/releases/download/r33/OpenSpadesDevPackage-r33.zip"
	if curl -fL --retry 3 --retry-delay 2 -o "$tmp/paks.zip" "$url"; then
		unzip -q "$tmp/paks.zip" -d "$tmp/unz"
		if [ -f "$tmp/unz/Nonfree/pak000-Nonfree.pak" ]; then
			mv "$tmp/unz/Nonfree/pak000-Nonfree.pak" "$RES/pak000-Nonfree.pak"
		fi
		if [ -f "$tmp/unz/OfficialMods/font-unifont.pak" ]; then
			mv "$tmp/unz/OfficialMods/font-unifont.pak" "$RES/font-unifont.pak"
		fi
		if [ -f "$tmp/unz/Nonfree/LICENSE.md" ]; then
			cp "$tmp/unz/Nonfree/LICENSE.md" "$RES/LICENSE.pak000.md"
		fi
		if [ -f "$tmp/unz/OfficialMods/LICENSE" ]; then
			cp "$tmp/unz/OfficialMods/LICENSE" "$RES/LICENSE.unifont.txt"
		fi
	else
		echo "Could not download the official paks."
		echo "OpenSpades will start with the free paks only. Sounds, models, or text may be missing."
		echo "Quick Connect still works. Run this script again when the device is online."
	fi
	rm -rf "$tmp"
fi

apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
mkdir -p "$apps"
icon="$ROOT/share/icons/hicolor/256x256/apps/openspades.png"
if [ ! -f "$icon" ]; then
	icon="$ROOT/share/icons/hicolor/128x128/apps/openspades.png"
fi
cat >"$apps/openspades-armada.desktop" <<EOF
[Desktop Entry]
Version=1.0
Type=Application
Name=OpenSpades
GenericName=Sandbox building and FPS videogame
Comment=Open-source Ace of Spades client
Exec=$ROOT/openspades.sh
Icon=$icon
Terminal=false
Categories=Game;ActionGame;
EOF

export LD_LIBRARY_PATH="$ROOT/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
echo "Renderer: $renderer"
echo "SDL_VIDEODRIVER: ${SDL_VIDEODRIVER:-unset}"
exec "$ROOT/bin/openspades" "$@"
