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
# Steam's shortcut "Start In" directory is often the Steam client directory.
launch_cwd=$(pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$ROOT"

PREF="${XDG_DATA_HOME:-$HOME/.local/share}/openspades"
RES="$PREF/Resources"
mkdir -p "$RES"
LAUNCH_LOG="$PREF/launcher.log"
log_stamp() {
	date -u +%Y-%m-%dT%H:%M:%S.%3NZ 2>/dev/null || date -u +%Y-%m-%dT%H:%M:%SZ
}
log() {
	printf '%s %s\n' "$(log_stamp)" "$*" | tee -a "$LAUNCH_LOG"
}
logerr() {
	printf '%s %s\n' "$(log_stamp)" "$*" | tee -a "$LAUNCH_LOG" >&2
}
{
	printf '\n--- launcher %s ---\n' "$(date -u +%Y-%m-%dT%H:%M:%SZ 2>/dev/null || date)"
} >>"$LAUNCH_LOG"
log "argv0: $0"
log "launch cwd: $launch_cwd"
log "cwd: $(pwd)"
log "archive: $ROOT"
log "XDG_SESSION_TYPE: ${XDG_SESSION_TYPE:-unset}"
log "XDG_CURRENT_DESKTOP: ${XDG_CURRENT_DESKTOP:-unset}"
log "GAMESCOPE_WAYLAND_DISPLAY: ${GAMESCOPE_WAYLAND_DISPLAY:-unset}"
log "SteamAppId: ${SteamAppId:-unset}"
log "SteamGameId: ${SteamGameId:-unset}"
log "Incoming WAYLAND_DISPLAY: ${WAYLAND_DISPLAY:-unset}"
log "Incoming DISPLAY: ${DISPLAY:-unset}"
log "Incoming XAUTHORITY: ${XAUTHORITY:-unset}"
log "Incoming XDG_RUNTIME_DIR: ${XDG_RUNTIME_DIR:-unset}"
log "Incoming SDL_VIDEODRIVER: ${SDL_VIDEODRIVER:-unset}"
log "Incoming LD_PRELOAD: ${LD_PRELOAD:-unset}"
log "Incoming LD_LIBRARY_PATH: ${LD_LIBRARY_PATH:-unset}"
# Steam's client and its overlay set these. They must not apply to the
# bundled SDL and GLEW. A preload is already mapped into this shell; clearing
# it here keeps it off the game process.
unset LD_PRELOAD || true
unset LD_LIBRARY_PATH || true
log "Cleared LD_PRELOAD and LD_LIBRARY_PATH"

if [ ! -x "$ROOT/bin/openspades" ] || [ ! -f "$ROOT/lib/libGLEW.so.2.2" ]; then
	logerr "This launcher must sit next to bin/ and lib/ from the same archive."
	logerr "Extract the whole archive into one directory (for example ~/OpenSpades)"
	logerr "and run $ROOT/openspades.sh. A previous extract into ~ leaves a broken"
	logerr "copy at ~/bin/openspades; do not launch that one."
	log "Game exit code: 1"
	exit 1
fi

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
# them on plasmashell and kwin. Game Mode does not run those processes.
# gamescope-session-plus clears DISPLAY in the systemd environment and
# Armada's session script writes it to gamescope-environment. Copy only
# variables this launch did not set.
uid=$(id -u)
if [ -z "${XDG_RUNTIME_DIR:-}" ]; then
	export XDG_RUNTIME_DIR="/run/user/$uid"
	log "XDG_RUNTIME_DIR was unset. Using $XDG_RUNTIME_DIR"
fi

env_file_value() {
	file=$1
	key=$2
	if [ ! -r "$file" ]; then
		return 0
	fi
	while IFS= read -r line || [ -n "$line" ]; do
		case $line in
			"$key"=*)
				printf '%s\n' "${line#"$key"=}"
				return 0
				;;
		esac
	done <"$file"
}

gs_env="$XDG_RUNTIME_DIR/gamescope-environment"
if [ -r "$gs_env" ]; then
	log "Reading $gs_env"
	if [ -z "${DISPLAY:-}" ]; then
		val=$(env_file_value "$gs_env" DISPLAY)
		if [ -n "$val" ]; then
			export DISPLAY=$val
			log "DISPLAY from gamescope-environment: $val"
		fi
	fi
	if [ -z "${GAMESCOPE_WAYLAND_DISPLAY:-}" ]; then
		val=$(env_file_value "$gs_env" GAMESCOPE_WAYLAND_DISPLAY)
		if [ -n "$val" ]; then
			GAMESCOPE_WAYLAND_DISPLAY=$val
			log "GAMESCOPE_WAYLAND_DISPLAY from gamescope-environment: $val"
		fi
	fi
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
	log "Session process: $session_name pid $session_pid"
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
			log "Session $key=$val (kept $current)"
		else
			export "$key=$val"
			log "Session $key=$val"
		fi
	done
else
	log "No plasmashell or kwin process was readable. Session variables were not copied."
fi

log "Wayland sockets in $XDG_RUNTIME_DIR:"
socket_count=0
only_socket=
for sock in "$XDG_RUNTIME_DIR"/wayland-*; do
	if [ -S "$sock" ]; then
		log "  $sock"
		socket_count=$((socket_count + 1))
		only_socket=${sock##*/}
	fi
done
if [ "$socket_count" -eq 0 ]; then
	log "  (none)"
fi

# The session name wins. A single socket is the fallback when the session
# did not name one. Several sockets and no name is not guessed.
if [ -z "${WAYLAND_DISPLAY:-}" ] && [ "$socket_count" -eq 1 ]; then
	export WAYLAND_DISPLAY=$only_socket
	log "WAYLAND_DISPLAY was unset. Using the only socket $XDG_RUNTIME_DIR/$only_socket"
fi

wayland_ok=0
if [ -n "${WAYLAND_DISPLAY:-}" ]; then
	session_socket="$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY"
	if [ -S "$session_socket" ]; then
		wayland_ok=1
		log "Wayland socket: $session_socket"
	else
		logerr "WAYLAND_DISPLAY=$WAYLAND_DISPLAY but $session_socket is not a socket."
	fi
fi

in_gamescope=0
case ${XDG_CURRENT_DESKTOP:-} in
	*gamescope*|*Gamescope*)
		in_gamescope=1
		;;
esac
if [ -n "${GAMESCOPE_WAYLAND_DISPLAY:-}" ] || [ -r "$gs_env" ]; then
	in_gamescope=1
fi
log "Gamescope session: $in_gamescope"

# An explicit SDL_VIDEODRIVER, including SDL_VIDEODRIVER=x11, is left as set.
# Gamescope takes game frames from the game's Xwayland, not from a Wayland
# client of the Gamescope socket. Plasma's Wayland socket is a normal
# compositor, so desktop launches keep Wayland.
if [ -n "${SDL_VIDEODRIVER:-}" ]; then
	log "Keeping explicit SDL_VIDEODRIVER=$SDL_VIDEODRIVER"
elif [ "$in_gamescope" -eq 1 ] && [ -n "${DISPLAY:-}" ]; then
	export SDL_VIDEODRIVER=x11
	log "Gamescope session with DISPLAY. Using x11 (Xwayland)."
	log "Gamescope focuses an Xwayland window with the STEAM_GAME property, not a Wayland client of its socket."
elif [ "$wayland_ok" -eq 1 ]; then
	export SDL_VIDEODRIVER=wayland
	log "Using the Wayland socket."
elif [ -n "${DISPLAY:-}" ]; then
	export SDL_VIDEODRIVER=x11
	log "No usable Wayland socket. Using x11."
else
	logerr "OpenSpades needs a Wayland or X11 display."
	logerr "Start Plasma Desktop or Game Mode, then run this script again."
	logerr "An SSH shell does not inherit the session. No plasmashell/kwin environment, no gamescope-environment, and no Wayland socket was found."
	log "Game exit code: 1"
	exit 1
fi

# SDL's x11 driver must not also see Gamescope's Wayland socket. That socket
# is the session compositor, and a window there is not the Xwayland Gamescope
# scans out for the running title.
if [ "${SDL_VIDEODRIVER:-}" = "x11" ] && [ -n "${WAYLAND_DISPLAY:-}" ]; then
	log "Clearing WAYLAND_DISPLAY ($WAYLAND_DISPLAY) because the video driver is x11"
	unset WAYLAND_DISPLAY
fi

x_display=${DISPLAY:-}
x_display=${x_display#unix:}
x_display=${x_display#:}
x_display=${x_display%%.*}
if [ -n "$x_display" ]; then
	x_socket="/tmp/.X11-unix/X${x_display}"
	if [ -S "$x_socket" ]; then
		log "X socket: $x_socket"
	else
		log "X socket missing: $x_socket"
	fi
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

export LD_LIBRARY_PATH="$ROOT/lib"
log "Renderer: $renderer"
log "High-DPI backbuffer: $OPENSPADES_HIGHDPI"
log "WAYLAND_DISPLAY: ${WAYLAND_DISPLAY:-unset}"
log "DISPLAY: ${DISPLAY:-unset}"
log "XAUTHORITY: ${XAUTHORITY:-unset}"
log "XDG_RUNTIME_DIR: ${XDG_RUNTIME_DIR:-unset}"
log "SDL_VIDEODRIVER: ${SDL_VIDEODRIVER:-unset}"
log "LD_PRELOAD: ${LD_PRELOAD:-unset}"
log "LD_LIBRARY_PATH: $LD_LIBRARY_PATH"
if [ -x "$ROOT/tools/rp6-rear-buttons.sh" ]; then
	"$ROOT/tools/rp6-rear-buttons.sh" check || true
fi
log "milestone: starting game"
# tee keeps the game's own lines on stdout for CI and copies them into the
# log. Gaming Mode has no terminal, so this file is the record of how far
# startup got. pipefail makes the pipeline status the game's status.
if (set -o pipefail) >/dev/null 2>&1; then
	set -o pipefail
	"$ROOT/bin/openspades" "$@" 2>&1 | tee -a "$LAUNCH_LOG"
	code=$?
	set +o pipefail
else
	"$ROOT/bin/openspades" "$@" 2>&1 | tee -a "$LAUNCH_LOG"
	code=$?
fi
log "Game exit code: $code"
exit "$code"
