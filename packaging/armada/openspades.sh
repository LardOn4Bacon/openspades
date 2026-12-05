#!/bin/sh
# Relocatable launcher for the Armada sideload tree.
# Fetches the official non-free paks on first run. They are not shipped in the archive.
set -u

# OPENSPADES_FPS_LOG=10 logs a frame-time summary every 10 seconds.
# ./openspades.sh --fps-log does the same. --fps-log 5 sets the interval.
# 0 turns cg_fpsLog off. Unset leaves the saved value alone.
fps_log=${OPENSPADES_FPS_LOG-}
if [ "${1-}" = "--fps-log" ]; then
	shift
	case ${1-} in
		''|*[!0-9.]*)
			fps_log=10
			;;
		*)
			fps_log=$1
			shift
			;;
	esac
fi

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
# 1 asks SDL for a high-DPI backbuffer (native pixels when the compositor
# scales). 0 leaves the backbuffer at the logical window size.
highdpi=${OPENSPADES_HIGHDPI:-1}
export OPENSPADES_HIGHDPI="$highdpi"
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
# FD740's GL 4.6 core profile rejects the radiosity 3D-texture upload and
# then the next framebuffer attach throws. These effects also allocate
# hundreds of megabytes. Keep the handheld on the path the menu already runs.
set_cfg r_radiosity 0
set_cfg r_ssao 0
set_cfg r_softParticles 1
set_cfg r_hdr 0
set_cfg r_highPrec 0
set_cfg r_depthOfField 0
set_cfg r_depthPrepass 0
set_cfg r_temporalAA 0
set_cfg r_cameraBlur 0
set_cfg r_multisamples 0
set_cfg r_fogShadow 0
set_cfg r_mapSoftShadow 0
set_cfg r_ignoreGLErrors 0
if [ -n "$fps_log" ]; then
	set_cfg cg_fpsLog "$fps_log"
	echo "FPS log interval: ${fps_log}s (cg_fpsLog)"
fi

# An SSH shell has none of the desktop session's variables. Plasma keeps
# them on plasmashell and kwin. Copy the ones this launch did not set.
uid=$(id -u)
if [ -z "${XDG_RUNTIME_DIR:-}" ]; then
	export XDG_RUNTIME_DIR="/run/user/$uid"
fi

session_env() {
	pid=$1
	key=$2
	tr '\0' '\n' <"/proc/$pid/environ" 2>/dev/null | while IFS= read -r line; do
		case $line in
			"$key"=*)
				printf '%s\n' "${line#"$key"=}"
				break
				;;
		esac
	done
}

session_pid=
session_name=
for want in plasmashell kwin_wayland kwin_wayland_wr kwin_x11; do
	for dir in /proc/[0-9]*; do
		comm=$(cat "$dir/comm" 2>/dev/null || true)
		if [ "$comm" = "$want" ] && [ -r "$dir/environ" ]; then
			session_pid=${dir#/proc/}
			session_name=$want
			break
		fi
	done
	if [ -n "$session_pid" ]; then
		break
	fi
done

if [ -n "$session_pid" ]; then
	echo "Session process: $session_name pid $session_pid"
	for key in WAYLAND_DISPLAY DISPLAY XAUTHORITY XDG_RUNTIME_DIR; do
		val=$(session_env "$session_pid" "$key")
		if [ -z "$val" ]; then
			continue
		fi
		case $key in
			WAYLAND_DISPLAY) current=${WAYLAND_DISPLAY:-} ;;
			DISPLAY) current=${DISPLAY:-} ;;
			XAUTHORITY) current=${XAUTHORITY:-} ;;
			XDG_RUNTIME_DIR) current=${XDG_RUNTIME_DIR:-} ;;
		esac
		if [ -n "$current" ]; then
			echo "Session $key=$val (kept $current)"
		else
			export "$key=$val"
			echo "Session $key=$val"
		fi
	done
else
	echo "No plasmashell or kwin process was readable. Session variables were not copied."
fi

echo "Wayland sockets in $XDG_RUNTIME_DIR:"
socket_count=0
only_socket=
for sock in "$XDG_RUNTIME_DIR"/wayland-*; do
	if [ -S "$sock" ]; then
		echo "  $sock"
		socket_count=$((socket_count + 1))
		only_socket=${sock##*/}
	fi
done
if [ "$socket_count" -eq 0 ]; then
	echo "  (none)"
fi

# The session name wins. A single socket is the fallback when the session
# did not name one. Several sockets and no name is not guessed.
if [ -z "${WAYLAND_DISPLAY:-}" ] && [ "$socket_count" -eq 1 ]; then
	export WAYLAND_DISPLAY=$only_socket
	echo "WAYLAND_DISPLAY was unset. Using the only socket $XDG_RUNTIME_DIR/$only_socket"
fi

if [ -n "${WAYLAND_DISPLAY:-}" ]; then
	session_socket="$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY"
	if [ -S "$session_socket" ]; then
		echo "Wayland socket: $session_socket"
	else
		echo "WAYLAND_DISPLAY=$WAYLAND_DISPLAY but $session_socket is not a socket." >&2
	fi
fi

if [ -z "${WAYLAND_DISPLAY:-}" ] && [ -z "${DISPLAY:-}" ]; then
	echo "OpenSpades needs a Wayland or X11 display." >&2
	echo "Start Plasma Desktop or Game Mode, then run this script again." >&2
	echo "An SSH shell does not inherit the session. No plasmashell/kwin environment and no Wayland socket was found." >&2
	exit 1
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
echo "High-DPI backbuffer: $OPENSPADES_HIGHDPI"
echo "WAYLAND_DISPLAY: ${WAYLAND_DISPLAY:-unset}"
echo "DISPLAY: ${DISPLAY:-unset}"
echo "XAUTHORITY: ${XAUTHORITY:-unset}"
echo "XDG_RUNTIME_DIR: ${XDG_RUNTIME_DIR:-unset}"
echo "SDL_VIDEODRIVER: ${SDL_VIDEODRIVER:-unset}"
if [ -x "$ROOT/tools/rp6-rear-buttons.sh" ]; then
	"$ROOT/tools/rp6-rear-buttons.sh" check || true
fi
exec "$ROOT/bin/openspades" "$@"
