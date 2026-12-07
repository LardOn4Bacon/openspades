#!/bin/bash
# Start the packaged binary under Xvfb and llvmpipe, then under headless
# Weston. OPENSPADES_SKIP_STARTUP leaves the beta startup window and
# OPENSPADES_FORCE_GC runs full garbage-collection cycles on the main
# screen. The non-free pak is downloaded only into this container so
# SquareFontBig.png exists. It is not copied into the uploaded archive.
set -euo pipefail

forbid_pointer_before_mouse() {
	local log=$1 msg=$2 name=$3
	if grep -F 'UI pointer drawn before mouse move' "$log" ||
		{ [ -f "$msg" ] && grep -F 'UI pointer drawn before mouse move' "$msg"; }; then
		echo "$name drew the menu pointer before the mouse moved." >&2
		exit 1
	fi
}

require_pointer_hidden() {
	local log=$1 msg=$2 name=$3
	if ! grep -F 'UI pointer hidden' "$log" &&
		{ [ ! -f "$msg" ] || ! grep -F 'UI pointer hidden' "$msg"; }; then
		echo "$name did not record the menu pointer as hidden." >&2
		exit 1
	fi
}

require_log_line() {
	local line=$1 log=$2 msg=$3 name=$4 what=$5
	if ! grep -F "$line" "$log" &&
		{ [ ! -f "$msg" ] || ! grep -F "$line" "$msg"; }; then
		echo "$name did not record $what." >&2
		exit 1
	fi
}

forbid_keyboard_hint() {
	local log=$1 msg=$2 name=$3
	if grep -F 'UI keyboard hint:' "$log" ||
		{ [ -f "$msg" ] && grep -F 'UI keyboard hint:' "$msg"; }; then
		echo "$name rendered a keyboard or mouse hint while the gamepad was active." >&2
		exit 1
	fi
}

forbid_stale_images() {
	local log=$1 msg=$2 name=$3
	if grep -F 'deleted while the image is still alive' "$log" "$msg"; then
		echo "$name deleted a texture that a live image still held." >&2
		exit 1
	fi
	if grep -F 'Skipping bind' "$log" "$msg"; then
		echo "$name skipped a bind because a texture was already gone." >&2
		exit 1
	fi
	if grep -F 'Attempted to use an invalid image' "$log" "$msg"; then
		echo "$name drew an image whose texture was deleted." >&2
		exit 1
	fi
}

if [ "$(uname -m)" != "aarch64" ]; then
	echo "This script must run on aarch64 (got $(uname -m))." >&2
	exit 1
fi

dnf install -y --setopt=install_weak_deps=False \
	mesa-libGL mesa-libEGL libglvnd-opengl mesa-libgbm mesa-dri-drivers libdrm \
	libXext libX11 libXrandr libXcursor libXfixes libXi \
	libxkbcommon libwayland-client libwayland-cursor libdecor \
	alsa-lib pulseaudio-libs \
	xorg-x11-server-Xvfb weston curl unzip ca-certificates python3 gcc

archive=/out/openspades-fedora44-aarch64.tar.gz
test -f "$archive"
root=/tmp/openspades-ui
rm -rf "$root"
mkdir -p "$root"
tar -xf "$archive" -C "$root"

pak=/tmp/openspades-paks
rm -rf "$pak"
mkdir -p "$pak"
curl -fL --retry 3 -o "$pak/paks.zip" \
	"https://github.com/yvt/openspades-paks/releases/download/r33/OpenSpadesDevPackage-r33.zip"
unzip -q "$pak/paks.zip" -d "$pak/unz"
test -f "$pak/unz/Nonfree/pak000-Nonfree.pak"
test -f "$pak/unz/OfficialMods/font-unifont.pak"

run_ui() {
	name=$1
	renderer=$2
	home="/tmp/ui-$name"
	rm -rf "$home"
	mkdir -p "$home/openspades/Resources"
	cp "$pak/unz/Nonfree/pak000-Nonfree.pak" "$home/openspades/Resources/"
	cp "$pak/unz/OfficialMods/font-unifont.pak" "$home/openspades/Resources/"
	# llvmpipe rejects vsync and an accelerated-only visual. The device
	# driver accepts the defaults.
	# The main screen opens OpenAL. This container has no sound device, so
	# the null driver keeps the frame loop and the GC running.
	printf 'r_renderer: %s\nr_vsync: 0\nr_allowSoftwareRendering: 1\nr_fullscreen: 0\nr_videoWidth: 1280\nr_videoHeight: 720\ncl_showStartupWindow: 0\ns_audioDriver: null\nr_ignoreGLErrors: 0\ncg_playerName: Tester\ncg_playerNameIsSet: 1\ncg_uiScale: 1\n' \
		"$renderer" >"$home/openspades/Resources/SPConfig.cfg"

	log="/tmp/openspades-ui-$name.txt"
	if [ "$name" = gl ]; then
		export OPENSPADES_RECREATE_RENDERER=1
	else
		unset OPENSPADES_RECREATE_RENDERER
	fi
	set +e
	# ./Resources is resolved from the working directory.
	cd "$root"
	xvfb-run -a -s '-screen 0 1280x720x24' \
		env XDG_DATA_HOME="$home" \
		LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
		SDL_VIDEODRIVER=x11 \
		LIBGL_ALWAYS_SOFTWARE=1 \
		GALLIUM_DRIVER=llvmpipe \
		OPENSPADES_SKIP_STARTUP=1 \
		OPENSPADES_FORCE_GC=1 \
		timeout -k 10 25 "$root/bin/openspades" >"$log" 2>&1
	code=$?
	set -e
	echo "=== $name renderer exit $code ==="
	cat "$log"
	echo "=== $name SystemMessages.log ==="
	if [ -f "$home/openspades/Resources/SystemMessages.log" ]; then
		cat "$home/openspades/Resources/SystemMessages.log"
	fi
	msg="$home/openspades/Resources/SystemMessages.log"
	if grep -F 'Fatal signal' "$log" || { [ -f "$msg" ] && grep -F 'Fatal signal' "$msg"; }; then
		echo "$name run died on a signal." >&2
		exit 1
	fi
	if ! grep -F 'Starting main screen' "$log" "$msg"; then
		echo "$name run did not reach the main screen." >&2
		exit 1
	fi
	if ! grep -F 'GC cycle finished' "$log" "$msg"; then
		echo "$name run did not finish a GC cycle." >&2
		exit 1
	fi
	if grep -F 'GL error Invalid' "$log" "$msg" || grep -F 'Ignored GL error' "$log" "$msg" ||
		grep -F 'framebuffer is incomplete' "$log" "$msg" ||
		grep -F 'Error while compiling a shader' "$log" "$msg" ||
		grep -F 'Error while linking a program' "$log" "$msg" ||
		grep -F 'is not a program object' "$log" "$msg"; then
		echo "$name run produced a GL error or an incomplete framebuffer." >&2
		exit 1
	fi
	if [ "$name" = gl ] && ! grep -F 'Test recreate renderer' "$log" "$msg"; then
		echo "gl run did not recreate the renderer." >&2
		exit 1
	fi
	if ! grep -F 'Starting Client Loop' "$log"; then
		echo "$name run did not reach the client frame loop." >&2
		exit 1
	fi
	if grep -F 'SDL text input active: yes' "$log" "$msg"; then
		echo "$name run turned on SDL text input with no field activated." >&2
		exit 1
	fi
	if ! grep -F 'SDL text input active: no' "$log" "$msg"; then
		echo "$name run did not record SDL text input as inactive." >&2
		exit 1
	fi
	if [ "$code" -ne 124 ]; then
		echo "$name run left the frame loop (exit $code)." >&2
		exit 1
	fi
	forbid_stale_images "$log" "$msg" "$name"
	forbid_pointer_before_mouse "$log" "$msg" "$name"
	require_pointer_hidden "$log" "$msg" "$name"
	echo "$name renderer stayed in the frame loop."
}

run_ui gl gl
run_ui sw sw
echo "Xvfb UI check passed for gl and sw."

# The device crash was gamepad confirm on a server row: connect clears the
# title map, then the main screen calls EndScene. OPENSPADES_CLEAR_MAP drops
# the map while the title script is still drawing. OPENSPADES_CONNECT_AFTER
# then connects from that screen, the same order as the confirm path.
home=/tmp/ui-menu-connect
rm -rf "$home"
mkdir -p "$home/openspades/Resources"
cp "$pak/unz/Nonfree/pak000-Nonfree.pak" "$home/openspades/Resources/"
cp "$pak/unz/OfficialMods/font-unifont.pak" "$home/openspades/Resources/"
	printf 'r_renderer: gl\nr_vsync: 0\nr_allowSoftwareRendering: 1\nr_fullscreen: 0\nr_videoWidth: 1280\nr_videoHeight: 720\ncl_showStartupWindow: 0\ns_audioDriver: null\nr_ignoreGLErrors: 0\ncg_uiScale: 1\n' \
	>"$home/openspades/Resources/SPConfig.cfg"
log=/tmp/openspades-ui-menu-connect.txt
set +e
cd "$root"
xvfb-run -a -s '-screen 0 1280x720x24' \
	env XDG_DATA_HOME="$home" \
	LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
	SDL_VIDEODRIVER=x11 \
	LIBGL_ALWAYS_SOFTWARE=1 \
	GALLIUM_DRIVER=llvmpipe \
	OPENSPADES_SKIP_STARTUP=1 \
	OPENSPADES_FORCE_GC=1 \
	OPENSPADES_CLEAR_MAP=1 \
	OPENSPADES_CONNECT_AFTER=127.0.0.1:32887 \
	timeout -k 10 20 "$root/bin/openspades" >"$log" 2>&1
code=$?
set -e
echo "=== menu-connect exit $code ==="
cat "$log"
msg="$home/openspades/Resources/SystemMessages.log"
echo "=== menu-connect SystemMessages.log ==="
if [ -f "$msg" ]; then
	cat "$msg"
fi
if grep -F 'Fatal signal' "$log" || { [ -f "$msg" ] && grep -F 'Fatal signal' "$msg"; }; then
	echo "menu-connect run died on a signal." >&2
	exit 1
fi
if grep -F 'Unhandled exception' "$log" || { [ -f "$msg" ] && grep -F 'Unhandled exception' "$msg"; }; then
	echo "menu-connect run hit an unhandled exception." >&2
	exit 1
fi
if ! grep -F 'Starting main screen' "$log" "$msg"; then
	echo "menu-connect run did not reach the main screen." >&2
	exit 1
fi
if ! grep -F 'Test clear map before title EndScene' "$log" "$msg"; then
	echo "menu-connect run did not clear the title map." >&2
	exit 1
fi
if ! grep -F 'EndScene with no map' "$log" "$msg"; then
	echo "menu-connect run did not take the empty-map EndScene path." >&2
	exit 1
fi
if ! grep -F 'Test connect from main screen' "$log" "$msg"; then
	echo "menu-connect run did not connect from the main screen." >&2
	exit 1
fi
if ! grep -F 'Connecting to ' "$log" "$msg"; then
	echo "menu-connect run did not start a connection." >&2
	exit 1
fi
if ! grep -F 'GC cycle finished' "$log" "$msg"; then
	echo "menu-connect run did not finish a GC cycle." >&2
	exit 1
fi
if [ "$code" -ne 124 ] && [ "$code" -ne 0 ]; then
	echo "menu-connect run failed (exit $code)." >&2
	exit 1
fi
if grep -F 'GL error Invalid' "$log" "$msg" || grep -F 'Ignored GL error' "$log" "$msg" ||
	grep -F 'framebuffer is incomplete' "$log" "$msg" ||
	grep -F 'Error while compiling a shader' "$log" "$msg" ||
	grep -F 'Error while linking a program' "$log" "$msg" ||
	grep -F 'is not a program object' "$log" "$msg"; then
	echo "menu-connect run produced a GL error or an incomplete framebuffer." >&2
	exit 1
fi
if grep -F 'SDL text input active: yes' "$log" "$msg"; then
	echo "menu-connect run turned on SDL text input with no field activated." >&2
	exit 1
fi
if ! grep -F 'SDL text input active: no' "$log" "$msg"; then
	echo "menu-connect run did not record SDL text input as inactive." >&2
	exit 1
fi
forbid_stale_images "$log" "$msg" "menu-connect"
forbid_pointer_before_mouse "$log" "$msg" "menu-connect"
require_pointer_hidden "$log" "$msg" "menu-connect"
echo "Menu connect UI check passed."

# Main screen, then a client whose map is delayed so the connect splash
# draws for several frames. During those frames a second renderer is
# finalized and an image binds a texture that was just deleted. The world
# then loads, the client returns to the main screen, and that happens twice.
home=/tmp/ui-joincycle
rm -rf "$home"
mkdir -p "$home/openspades/Resources"
cp "$pak/unz/Nonfree/pak000-Nonfree.pak" "$home/openspades/Resources/"
cp "$pak/unz/OfficialMods/font-unifont.pak" "$home/openspades/Resources/"
printf 'r_renderer: gl\nr_vsync: 0\nr_allowSoftwareRendering: 1\nr_fullscreen: 0\nr_videoWidth: 1280\nr_videoHeight: 720\ncl_showStartupWindow: 0\ns_audioDriver: null\nr_ignoreGLErrors: 0\ncg_playerName: Tester\ncg_playerNameIsSet: 1\nr_radiosity: 0\nr_water: 0\nr_hdr: 0\nr_highPrec: 0\nr_ssao: 0\ncg_uiScale: 1\n' \
	>"$home/openspades/Resources/SPConfig.cfg"
log=/tmp/openspades-ui-joincycle.txt
set +e
cd "$root"
xvfb-run -a -s '-screen 0 1280x720x24' \
	env XDG_DATA_HOME="$home" \
	LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
	SDL_VIDEODRIVER=x11 \
	LIBGL_ALWAYS_SOFTWARE=1 \
	GALLIUM_DRIVER=llvmpipe \
	OPENSPADES_SKIP_STARTUP=1 \
	OPENSPADES_MAP_DELAY=32886 \
	OPENSPADES_CONNECT_AFTER=127.0.0.1:32886 \
	timeout -k 10 120 "$root/bin/openspades" >"$log" 2>&1
code=$?
set -e
echo "=== join-cycle exit $code ==="
cat "$log"
msg="$home/openspades/Resources/SystemMessages.log"
echo "=== join-cycle SystemMessages.log ==="
if [ -f "$msg" ]; then
	cat "$msg"
fi
count_log() {
	{ grep -c -F -e "$1" "$log" "$msg" || true; } | awk -F: '{s+=$NF} END {print s+0}'
}
if grep -F 'Fatal signal' "$log" || { [ -f "$msg" ] && grep -F 'Fatal signal' "$msg"; }; then
	echo "join-cycle run died on a signal." >&2
	exit 1
fi
if grep -F 'Unhandled exception' "$log" || { [ -f "$msg" ] && grep -F 'Unhandled exception' "$msg"; }; then
	echo "join-cycle run hit an unhandled exception." >&2
	exit 1
fi
if grep -F 'Error while running a game client' "$log" "$msg"; then
	echo "join-cycle run failed inside the client." >&2
	exit 1
fi
if [ "$(count_log 'Draw2DWithoutWorld frame 5')" -lt 2 ]; then
	echo "join-cycle run did not draw five connect-splash frames twice." >&2
	exit 1
fi
if [ "$(count_log 'Foreign context renderer dropped')" -lt 1 ]; then
	echo "join-cycle run did not drop a foreign GL context." >&2
	exit 1
fi
if [ "$(count_log 'Offline world ready')" -lt 2 ]; then
	echo "join-cycle run did not reach a world twice." >&2
	exit 1
fi
if [ "$(count_log 'Main screen after disconnect')" -lt 2 ]; then
	echo "join-cycle run did not return to the main screen twice." >&2
	exit 1
fi
if ! grep -F 'Join cycle test passed' "$log" "$msg"; then
	echo "join-cycle run did not finish both cycles (exit $code)." >&2
	exit 1
fi
if grep -F 'GL error Invalid' "$log" "$msg" || grep -F 'Ignored GL error' "$log" "$msg" ||
	grep -F 'framebuffer is incomplete' "$log" "$msg" ||
	grep -F 'Error while compiling a shader' "$log" "$msg" ||
	grep -F 'Error while linking a program' "$log" "$msg" ||
	grep -F 'is not a program object' "$log" "$msg"; then
	echo "join-cycle run produced a GL error or an incomplete framebuffer." >&2
	exit 1
fi
forbid_stale_images "$log" "$msg" "join-cycle"
forbid_pointer_before_mouse "$log" "$msg" "join-cycle"
echo "Join cycle UI check passed."

# A connect is where the device GC crash happened: ConsoleScreen::AddLine
# runs while the client still holds the renderer. Nothing is listening on
# 32887. The client must log the connect and finish a GC cycle without a
# fatal signal. It may stay in the frame loop or return after the failure.
home=/tmp/ui-connect
rm -rf "$home"
mkdir -p "$home/openspades/Resources"
cp "$pak/unz/Nonfree/pak000-Nonfree.pak" "$home/openspades/Resources/"
cp "$pak/unz/OfficialMods/font-unifont.pak" "$home/openspades/Resources/"
printf 'r_renderer: gl\nr_vsync: 0\nr_allowSoftwareRendering: 1\nr_fullscreen: 0\nr_videoWidth: 1280\nr_videoHeight: 720\ncl_showStartupWindow: 0\ns_audioDriver: null\nr_ignoreGLErrors: 0\nr_radiosity: 1\nr_water: 2\nr_hdr: 0\nr_highPrec: 0\nr_ssao: 0\ncg_uiScale: 1\n' \
	>"$home/openspades/Resources/SPConfig.cfg"
log=/tmp/openspades-ui-connect.txt
set +e
cd "$root"
xvfb-run -a -s '-screen 0 1280x720x24' \
	env XDG_DATA_HOME="$home" \
	LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
	SDL_VIDEODRIVER=x11 \
	LIBGL_ALWAYS_SOFTWARE=1 \
	GALLIUM_DRIVER=llvmpipe \
	OPENSPADES_SKIP_STARTUP=1 \
	OPENSPADES_FORCE_GC=1 \
	OPENSPADES_LOAD_MAP=Maps/Title.vxl \
	timeout -k 10 40 "$root/bin/openspades" 'aos://127.0.0.1:32887' >"$log" 2>&1
code=$?
set -e
echo "=== connect renderer exit $code ==="
cat "$log"
msg="$home/openspades/Resources/SystemMessages.log"
echo "=== connect SystemMessages.log ==="
if [ -f "$msg" ]; then
	cat "$msg"
fi
if grep -F 'Fatal signal' "$log" || { [ -f "$msg" ] && grep -F 'Fatal signal' "$msg"; }; then
	echo "connect run died on a signal." >&2
	exit 1
fi
if ! grep -F 'Connecting to ' "$log" "$msg"; then
	echo "connect run did not start a connection." >&2
	exit 1
fi
if ! grep -F 'Test map loaded' "$log" "$msg"; then
	echo "connect run did not load a map." >&2
	exit 1
fi
if ! grep -F 'Creating Ray-traced Ambient Occlusion Renderer' "$log" "$msg"; then
	echo "connect run did not build the ambient occlusion renderer." >&2
	exit 1
fi
if ! grep -F 'Creating Relective Shadow Maps Renderer' "$log" "$msg"; then
	echo "connect run did not build the radiosity renderer." >&2
	exit 1
fi
# Nothing is listening, so the client throws "Disconnected: Unknown Reason"
# after the map has been drawn. A GL failure while building or drawing that
# map is the regression.
if grep -F 'GL error Invalid' "$log" "$msg" || grep -F 'GL error Out of Memory' "$log" "$msg" ||
	grep -F 'Ignored GL error' "$log" "$msg" ||
	grep -F 'framebuffer is incomplete' "$log" "$msg" ||
	grep -F 'Error while compiling a shader' "$log" "$msg" ||
	grep -F 'Error while linking a program' "$log" "$msg" ||
	grep -F 'is not a program object' "$log" "$msg"; then
	echo "connect run hit a GL error while drawing the loaded map." >&2
	exit 1
fi
if grep -F 'Disabling r_radiosity' "$log" "$msg" || grep -F 'Disabling water' "$log" "$msg"; then
	echo "connect run had to disable a renderer while loading the map." >&2
	exit 1
fi
if ! grep -F 'GC cycle finished' "$log" "$msg"; then
	echo "connect run did not finish a GC cycle." >&2
	exit 1
fi
if [ "$code" -ne 124 ] && [ "$code" -ne 0 ]; then
	echo "connect run failed (exit $code)." >&2
	exit 1
fi
forbid_stale_images "$log" "$msg" "connect"
forbid_pointer_before_mouse "$log" "$msg" "connect"
echo "Connect UI check passed."

# A real client world: one player, the map, models, the HUD, the limbo menu,
# the scoreboard, the minimap, and fonts. The frame is read back and rejected
# when it is the white screen the device showed.
home=/tmp/ui-world
rm -rf "$home"
mkdir -p "$home/openspades/Resources"
cp "$pak/unz/Nonfree/pak000-Nonfree.pak" "$home/openspades/Resources/"
cp "$pak/unz/OfficialMods/font-unifont.pak" "$home/openspades/Resources/"
printf 'r_renderer: gl\nr_vsync: 0\nr_allowSoftwareRendering: 1\nr_fullscreen: 0\nr_videoWidth: 1280\nr_videoHeight: 720\ncl_showStartupWindow: 0\ns_audioDriver: null\nr_ignoreGLErrors: 0\nr_radiosity: 0\nr_water: 1\nr_hdr: 0\nr_highPrec: 0\nr_ssao: 0\nr_softParticles: 1\nr_modelShadows: 1\ncg_uiScale: 1\n' \
	>"$home/openspades/Resources/SPConfig.cfg"
log=/tmp/openspades-ui-world.txt
set +e
cd "$root"
xvfb-run -a -s '-screen 0 1280x720x24' \
	env XDG_DATA_HOME="$home" \
	LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
	SDL_VIDEODRIVER=x11 \
	LIBGL_ALWAYS_SOFTWARE=1 \
	GALLIUM_DRIVER=llvmpipe \
	OPENSPADES_SKIP_STARTUP=1 \
	OPENSPADES_OFFLINE_WORLD=1 \
	OPENSPADES_LOAD_MAP=Maps/Title.vxl \
	timeout -k 10 90 "$root/bin/openspades" 'aos://127.0.0.1:32887' >"$log" 2>&1
code=$?
set -e
echo "=== world renderer exit $code ==="
cat "$log"
msg="$home/openspades/Resources/SystemMessages.log"
echo "=== world SystemMessages.log ==="
if [ -f "$msg" ]; then
	cat "$msg"
fi
if grep -F 'Fatal signal' "$log" || { [ -f "$msg" ] && grep -F 'Fatal signal' "$msg"; }; then
	echo "world run died on a signal." >&2
	exit 1
fi
if ! grep -F 'Offline world ready' "$log" "$msg"; then
	echo "world run did not build an offline world." >&2
	exit 1
fi
if ! grep -F -e '------ World Loaded ------' "$log" "$msg"; then
	echo "world run did not load the world." >&2
	exit 1
fi
if ! grep -F 'Gfx/Limbo/BigMenuItem.png' "$log" "$msg"; then
	echo "world run did not draw the limbo menu." >&2
	exit 1
fi
if ! grep -F 'In-game frame accepted' "$log" "$msg"; then
	echo "world run did not accept the in-game frame." >&2
	exit 1
fi
if grep -F 'GL error Invalid' "$log" "$msg" || grep -F 'GL error Out of Memory' "$log" "$msg" ||
	grep -F 'Ignored GL error' "$log" "$msg" ||
	grep -F 'framebuffer is incomplete' "$log" "$msg" ||
	grep -F 'Error while compiling a shader' "$log" "$msg" ||
	grep -F 'Error while linking a program' "$log" "$msg" ||
	grep -F 'is not a program object' "$log" "$msg" ||
	grep -F 'In-game frame is mostly white' "$log" "$msg" ||
	grep -F 'TexSubImage2D out of range' "$log" "$msg"; then
	echo "world run hit a GL error, a shader error, or a white frame." >&2
	exit 1
fi
if [ "$code" -ne 124 ] && [ "$code" -ne 137 ] && [ "$code" -ne 0 ]; then
	echo "world run failed (exit $code)." >&2
	exit 1
fi
forbid_stale_images "$log" "$msg" "world"
forbid_pointer_before_mouse "$log" "$msg" "world"
echo "In-game world UI check passed."

# Headless Weston gives SDL a real Wayland socket and an EGL context, so
# glewInit takes the no-GLX path that the Pocket hits.
runtime=/tmp/xdg-wayland
rm -rf "$runtime"
mkdir -p "$runtime"
chmod 700 "$runtime"
export XDG_RUNTIME_DIR="$runtime"
unset DISPLAY
weston --backend=headless --socket=wayland-0 --width=1280 --height=720 \
	>/tmp/weston.log 2>&1 &
weston_pid=$!
ready=0
for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do
	if [ -S "$runtime/wayland-0" ]; then
		ready=1
		break
	fi
	sleep 0.25
done
if [ "$ready" -ne 1 ]; then
	echo "Weston did not create a Wayland socket." >&2
	cat /tmp/weston.log >&2 || true
	kill "$weston_pid" >/dev/null 2>&1 || true
	exit 1
fi

home=/tmp/ui-wayland
rm -rf "$home"
mkdir -p "$home/openspades/Resources"
cp "$pak/unz/Nonfree/pak000-Nonfree.pak" "$home/openspades/Resources/"
cp "$pak/unz/OfficialMods/font-unifont.pak" "$home/openspades/Resources/"
	printf 'r_renderer: gl\nr_vsync: 0\nr_allowSoftwareRendering: 1\nr_fullscreen: 0\nr_videoWidth: 1280\nr_videoHeight: 720\ncl_showStartupWindow: 0\ns_audioDriver: null\nr_ignoreGLErrors: 0\ncg_uiScale: 1\n' \
	>"$home/openspades/Resources/SPConfig.cfg"
log=/tmp/openspades-ui-wayland.txt
set +e
cd "$root"
env XDG_RUNTIME_DIR="$runtime" \
	WAYLAND_DISPLAY=wayland-0 \
	XDG_DATA_HOME="$home" \
	LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
	SDL_VIDEODRIVER=wayland \
	LIBGL_ALWAYS_SOFTWARE=1 \
	GALLIUM_DRIVER=llvmpipe \
	OPENSPADES_SKIP_STARTUP=1 \
	OPENSPADES_FORCE_GC=1 \
	timeout -k 10 25 "$root/bin/openspades" >"$log" 2>&1
code=$?
set -e
echo "=== wayland renderer exit $code ==="
cat "$log"
echo "=== wayland SystemMessages.log ==="
msg="$home/openspades/Resources/SystemMessages.log"
if [ -f "$msg" ]; then
	cat "$msg"
fi
if grep -F 'Fatal signal' "$log" || { [ -f "$msg" ] && grep -F 'Fatal signal' "$msg"; }; then
	echo "Wayland run died on a signal." >&2
	exit 1
fi
if ! grep -F 'SDL video driver: wayland' "$log" "$msg"; then
	echo "Wayland run did not use the Wayland SDL driver." >&2
	exit 1
fi
if ! grep -F 'GLEW init returned code 4' "$log" "$msg"; then
	echo "Wayland run did not hit GLEW_ERROR_NO_GLX_DISPLAY." >&2
	exit 1
fi
if ! grep -F 'starting SDLGLDevice' "$log" "$msg"; then
	echo "Wayland run did not construct the GL device." >&2
	exit 1
fi
if ! grep -F 'Starting main screen' "$log" "$msg"; then
	echo "Wayland run did not reach the main screen." >&2
	exit 1
fi
if ! grep -F 'GC cycle finished' "$log" "$msg"; then
	echo "Wayland run did not finish a GC cycle." >&2
	exit 1
fi
if ! grep -F 'Starting Client Loop' "$log" "$msg"; then
	echo "Wayland run did not reach the first frame." >&2
	exit 1
fi
if [ "$code" -ne 124 ]; then
	echo "Wayland run left the frame loop (exit $code)." >&2
	exit 1
fi
if grep -F 'GL error Invalid' "$log" "$msg" || grep -F 'Ignored GL error' "$log" "$msg" ||
	grep -F 'framebuffer is incomplete' "$log" "$msg" ||
	grep -F 'Error while compiling a shader' "$log" "$msg" ||
	grep -F 'Error while linking a program' "$log" "$msg" ||
	grep -F 'is not a program object' "$log" "$msg"; then
	echo "wayland run produced a GL error or an incomplete framebuffer." >&2
	exit 1
fi
if grep -F 'SDL text input active: yes' "$log" "$msg"; then
	echo "Wayland run turned on SDL text input with no field activated." >&2
	exit 1
fi
if ! grep -F 'SDL text input active: no' "$log" "$msg"; then
	echo "Wayland run did not record SDL text input as inactive." >&2
	exit 1
fi
forbid_stale_images "$log" "$msg" "wayland"
forbid_pointer_before_mouse "$log" "$msg" "wayland"
require_pointer_hidden "$log" "$msg" "wayland"
echo "Wayland UI check passed."

# The device launches via openspades.sh, shows the startup window, then the
# main screen. That second context is where a leftover startup renderer used
# to delete the menu's textures. Do not set OPENSPADES_SKIP_STARTUP.
home=/tmp/ui-launcher
rm -rf "$home"
mkdir -p "$home/openspades/Resources"
cp "$pak/unz/Nonfree/pak000-Nonfree.pak" "$home/openspades/Resources/"
cp "$pak/unz/OfficialMods/font-unifont.pak" "$home/openspades/Resources/"
printf 'r_renderer: gl\nr_vsync: 0\nr_allowSoftwareRendering: 1\nr_fullscreen: 0\nr_videoWidth: 1280\nr_videoHeight: 720\ncl_showStartupWindow: 1\ns_audioDriver: null\nr_ignoreGLErrors: 0\ncg_playerName: Tester\ncg_playerNameIsSet: 1\ncg_uiScale: 1\n' \
	>"$home/openspades/Resources/SPConfig.cfg"
log=/tmp/openspades-ui-launcher.txt
set +e
cd "$root"
env XDG_RUNTIME_DIR="$runtime" \
	WAYLAND_DISPLAY=wayland-0 \
	XDG_DATA_HOME="$home" \
	LIBGL_ALWAYS_SOFTWARE=1 \
	GALLIUM_DRIVER=llvmpipe \
	OPENSPADES_FULLSCREEN=0 \
	OPENSPADES_WIDTH=1280 \
	OPENSPADES_HEIGHT=720 \
	OPENSPADES_AUTO_START=1 \
	OPENSPADES_MAP_DELAY=32886 \
	OPENSPADES_CONNECT_AFTER=127.0.0.1:32886 \
	OPENSPADES_FPS_LOG=1 \
	timeout -k 10 180 "$root/openspades.sh" >"$log" 2>&1
code=$?
set -e
kill "$weston_pid" >/dev/null 2>&1 || true
echo "=== launcher exit $code ==="
cat "$log"
msg="$home/openspades/Resources/SystemMessages.log"
echo "=== launcher SystemMessages.log ==="
if [ -f "$msg" ]; then
	cat "$msg"
fi
if grep -F 'Fatal signal' "$log" || { [ -f "$msg" ] && grep -F 'Fatal signal' "$msg"; }; then
	echo "launcher run died on a signal." >&2
	exit 1
fi
if grep -F 'SDL_GL_MakeCurrent failed' "$log" "$msg"; then
	echo "launcher run failed to bind a renderer's own context." >&2
	exit 1
fi
if grep -F 'Unhandled exception' "$log" "$msg" || grep -F 'Error while running a game client' "$log" "$msg"; then
	echo "launcher run hit a script exception." >&2
	exit 1
fi
if ! grep -F 'Starting startup window' "$log" "$msg"; then
	echo "launcher run did not show the startup window." >&2
	exit 1
fi
if ! grep -F 'Auto-starting past the startup window' "$log" "$msg"; then
	echo "launcher run did not leave the startup window." >&2
	exit 1
fi
if ! grep -F 'Starting main screen' "$log" "$msg"; then
	echo "launcher run did not reach the main screen." >&2
	exit 1
fi
if ! grep -F 'Collected script objects before window teardown' "$log" "$msg"; then
	echo "launcher run tore the window down before collecting the startup UI." >&2
	exit 1
fi
if ! grep -F 'Foreign context renderer dropped' "$log" "$msg"; then
	echo "launcher run did not exercise a second GL context." >&2
	exit 1
fi
if ! grep -F 'Draw2DWithoutWorld frame 5' "$log" "$msg"; then
	echo "launcher run did not draw a loading frame with text." >&2
	exit 1
fi
if ! grep -F 'Main screen after disconnect' "$log" "$msg"; then
	echo "launcher run did not return to the main screen." >&2
	exit 1
fi
if ! grep -F 'Join cycle test passed' "$log" "$msg"; then
	echo "launcher run did not finish the join cycle (exit $code)." >&2
	exit 1
fi
if ! grep -E 'FPS stats session avg [0-9]+\.[0-9] fps, 1% low [0-9]+\.[0-9] fps, frametime p50 [0-9]+\.[0-9][0-9] p95 [0-9]+\.[0-9][0-9] p99 [0-9]+\.[0-9][0-9] ms, frames [0-9]+' "$log" "$msg"; then
	echo "launcher run did not log an FPS session summary." >&2
	exit 1
fi
if ! grep -F 'FPS stats clock: steady_clock' "$log" "$msg"; then
	echo "launcher run did not use the high-resolution frame clock." >&2
	exit 1
fi
if ! grep -F 'Frame pacing:' "$log" "$msg"; then
	echo "launcher run did not log the swap interval and refresh rate." >&2
	exit 1
fi
if ! grep -F 'Phase map-decode' "$log" "$msg"; then
	echo "launcher run did not time map decode." >&2
	exit 1
fi
if ! grep -F 'Phase terrain-renderer' "$log" "$msg"; then
	echo "launcher run did not time terrain renderer setup." >&2
	exit 1
fi
if ! grep -F 'Phase first-frame' "$log" "$msg"; then
	echo "launcher run did not time the first world frames." >&2
	exit 1
fi
if ! grep -F 'Display size:' "$log" "$msg"; then
	echo "launcher run did not log window and drawable size." >&2
	exit 1
fi
if ! grep -E 'Join load total [0-9]+\.[0-9][0-9] ms' "$log" "$msg"; then
	echo "launcher run did not log join load time." >&2
	exit 1
fi
if grep -F 'GL error Invalid' "$log" "$msg" || grep -F 'Ignored GL error' "$log" "$msg"; then
	echo "launcher run produced a GL error." >&2
	exit 1
fi
forbid_stale_images "$log" "$msg" "launcher"
forbid_pointer_before_mouse "$log" "$msg" "launcher"
require_pointer_hidden "$log" "$msg" "launcher"
echo "Launcher UI check passed."

# Game Mode does not run Plasma, Steam's shortcut cwd is not the archive,
# and Steam can pass LD_PRELOAD / LD_LIBRARY_PATH into the shortcut. This
# pass starts in /tmp, points Wayland at a missing socket, marks the session
# as Gamescope, and preloads a library that exits 97 only inside bin/openspades.
# Xvfb supplies DISPLAY. The launcher must drop the preload, select x11, and
# reach the main screen.
cat >/tmp/steam-preload-abort.c <<'EOF'
#include <stdio.h>
#include <string.h>
#include <unistd.h>
__attribute__((constructor)) static void abort_if_game(void) {
	char buf[512];
	FILE *f = fopen("/proc/self/cmdline", "rb");
	size_t n;
	size_t i;
	if (!f)
		return;
	n = fread(buf, 1, sizeof buf - 1, f);
	fclose(f);
	buf[n] = 0;
	for (i = 0; i < n; i++) {
		if (buf[i] == 0)
			buf[i] = ' ';
	}
	if (strstr(buf, "/bin/openspades"))
		_exit(97);
}
EOF
gcc -shared -fPIC -o /tmp/steam-preload-abort.so /tmp/steam-preload-abort.c
mkdir -p /tmp/steam-decoy-libs
steam_home=/tmp/ui-steam-launch
steam_runtime=/tmp/ui-steam-runtime
rm -rf "$steam_home" "$steam_runtime"
mkdir -p "$steam_home/openspades/Resources" "$steam_runtime"
cp "$pak/unz/Nonfree/pak000-Nonfree.pak" "$steam_home/openspades/Resources/"
cp "$pak/unz/OfficialMods/font-unifont.pak" "$steam_home/openspades/Resources/"
printf 'r_renderer: gl\nr_vsync: 0\nr_allowSoftwareRendering: 1\nr_fullscreen: 0\nr_videoWidth: 1280\nr_videoHeight: 720\ncl_showStartupWindow: 0\ns_audioDriver: null\nr_ignoreGLErrors: 0\ncg_playerName: Tester\ncg_playerNameIsSet: 1\ncg_uiScale: 1\n' \
	>"$steam_home/openspades/Resources/SPConfig.cfg"
printf 'DISPLAY=:1\nGAMESCOPE_WAYLAND_DISPLAY=wayland-gamescope\n' \
	>"$steam_runtime/gamescope-environment"
steam_log=/tmp/openspades-ui-steam.txt
set +e
cd /tmp
xvfb-run -a -s '-screen 0 1280x720x24' \
	env XDG_RUNTIME_DIR="$steam_runtime" \
	XDG_DATA_HOME="$steam_home" \
	XDG_CURRENT_DESKTOP=gamescope \
	XDG_SESSION_TYPE=wayland \
	WAYLAND_DISPLAY=wayland-missing \
	LD_PRELOAD=/tmp/steam-preload-abort.so \
	LD_LIBRARY_PATH=/tmp/steam-decoy-libs \
	SteamAppId=0 \
	SteamGameId=4242 \
	LIBGL_ALWAYS_SOFTWARE=1 \
	GALLIUM_DRIVER=llvmpipe \
	OPENSPADES_SKIP_STARTUP=1 \
	OPENSPADES_FULLSCREEN=0 \
	OPENSPADES_WIDTH=1280 \
	OPENSPADES_HEIGHT=720 \
	timeout -k 10 120 "$root/openspades.sh" >"$steam_log" 2>&1
steam_code=$?
set -e
echo "=== steam-like launcher exit $steam_code ==="
cat "$steam_log"
steam_msg="$steam_home/openspades/Resources/SystemMessages.log"
steam_launch_log="$steam_home/openspades/launcher.log"
echo "=== steam-like launcher.log ==="
if [ -f "$steam_launch_log" ]; then
	cat "$steam_launch_log"
fi
if [ "$steam_code" -eq 97 ]; then
	echo "steam-like launch leaked LD_PRELOAD into the game." >&2
	exit 1
fi
if [ "$steam_code" -ne 124 ]; then
	echo "steam-like launch left the frame loop (exit $steam_code)." >&2
	exit 1
fi
if [ ! -f "$steam_launch_log" ]; then
	echo "steam-like launch did not write launcher.log." >&2
	exit 1
fi
if ! grep -F 'Cleared LD_PRELOAD and LD_LIBRARY_PATH' "$steam_launch_log"; then
	echo "steam-like launch did not record clearing Steam library injection." >&2
	exit 1
fi
if ! grep -F 'LD_PRELOAD: unset' "$steam_launch_log"; then
	echo "steam-like launch still had LD_PRELOAD set for the game." >&2
	exit 1
fi
if ! grep -F "LD_LIBRARY_PATH: $root/lib" "$steam_launch_log"; then
	echo "steam-like launch did not replace LD_LIBRARY_PATH with the archive lib directory." >&2
	exit 1
fi
if ! grep -F 'launch cwd: /tmp' "$steam_launch_log"; then
	echo "steam-like launch did not record the foreign working directory." >&2
	exit 1
fi
if ! grep -F "cwd: $root" "$steam_launch_log"; then
	echo "steam-like launch did not cd to the archive." >&2
	exit 1
fi
if ! grep -F 'Gamescope session with DISPLAY. Using x11 (Xwayland).' "$steam_launch_log"; then
	echo "steam-like launch did not select the Xwayland driver." >&2
	exit 1
fi
if ! grep -F 'SDL_VIDEODRIVER: x11' "$steam_launch_log"; then
	echo "steam-like launch did not record SDL_VIDEODRIVER=x11." >&2
	exit 1
fi
if ! grep -F 'milestone: SDL init ok' "$steam_launch_log"; then
	echo "steam-like launch did not record SDL init." >&2
	exit 1
fi
if ! grep -F 'milestone: window created' "$steam_launch_log"; then
	echo "steam-like launch did not record window creation." >&2
	exit 1
fi
if ! grep -F 'milestone: first frame swapped' "$steam_launch_log"; then
	echo "steam-like launch did not record the first presented frame." >&2
	exit 1
fi
if ! grep -F 'milestone: STEAM_GAME 4242' "$steam_launch_log"; then
	echo "steam-like launch did not set the Gamescope window id." >&2
	exit 1
fi
if ! grep -F 'Starting main screen' "$steam_log" "$steam_msg"; then
	echo "steam-like launch did not reach the main screen." >&2
	exit 1
fi
if grep -F 'SDL_GL_MakeCurrent failed' "$steam_log" "$steam_msg"; then
	echo "steam-like launch failed to bind a renderer's own context." >&2
	exit 1
fi
if grep -F 'Fatal signal' "$steam_log" || { [ -f "$steam_msg" ] && grep -F 'Fatal signal' "$steam_msg"; }; then
	echo "steam-like launch died on a signal." >&2
	exit 1
fi
echo "Steam-like launcher check passed."

# 1920x1080 controller screens. Both passes stay at cg_uiScale 2.
# The before pass sets OPENSPADES_UI_KEY_HINTS so the keyboard strings
# are still drawn. The after pass treats the tour as a gamepad and
# must not render those strings.
check_png_size() {
	local file=$1
	python3 - "$file" <<'PY'
import struct, sys
path = sys.argv[1]
data = open(path, "rb").read(24)
if data[:8] != b"\x89PNG\r\n\x1a\n":
    raise SystemExit(path + " is not a png")
w, h = struct.unpack(">II", data[16:24])
if (w, h) != (1920, 1080):
    raise SystemExit("%s is %dx%d, expected 1920x1080" % (path, w, h))
PY
}

run_ui_tour() {
	local label=$1
	local mode=$2
	local shots=$3
	local before=$4
	local home="/tmp/ui-tour-$label"
	rm -rf "$home"
	mkdir -p "$home/openspades/Resources" "$shots"
	cp "$pak/unz/Nonfree/pak000-Nonfree.pak" "$home/openspades/Resources/"
	cp "$pak/unz/OfficialMods/font-unifont.pak" "$home/openspades/Resources/"
	local ui_scale=2
	printf 'r_renderer: gl\nr_vsync: 0\nr_allowSoftwareRendering: 1\nr_fullscreen: 0\nr_videoWidth: 1920\nr_videoHeight: 1080\ncl_showStartupWindow: %s\ns_audioDriver: null\nr_ignoreGLErrors: 0\ncg_playerName: Tester\ncg_playerNameIsSet: 1\nr_radiosity: 0\nr_water: 0\nr_hdr: 0\nr_highPrec: 0\nr_ssao: 0\nr_softParticles: 0\ncg_uiScale: %s\n' \
		"$([ "$mode" = startup ] && echo 1 || echo 0)" \
		"$ui_scale" \
		>"$home/openspades/Resources/SPConfig.cfg"
	local log="/tmp/openspades-ui-tour-$label.txt"
	local -a extra=()
	if [ "$before" = before ]; then
		extra+=(OPENSPADES_UI_KEY_HINTS=1)
	fi
	if [ "$mode" != startup ]; then
		extra+=(OPENSPADES_SKIP_STARTUP=1)
	fi
	if [ "$mode" = world ]; then
		extra+=(OPENSPADES_OFFLINE_WORLD=1 OPENSPADES_LOAD_MAP=Maps/Title.vxl)
	fi
	local -a args=()
	if [ "$mode" = world ]; then
		args+=('aos://127.0.0.1:32887')
	fi
	set +e
	cd "$root"
	xvfb-run -a -s '-screen 0 1920x1080x24' \
		env XDG_DATA_HOME="$home" \
		LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
		SDL_VIDEODRIVER=x11 \
		LIBGL_ALWAYS_SOFTWARE=1 \
		GALLIUM_DRIVER=llvmpipe \
		OPENSPADES_UI_TOUR="$mode" \
		OPENSPADES_UI_SHOTS="$shots" \
		"${extra[@]}" \
		timeout -k 20 240 "$root/bin/openspades" "${args[@]}" >"$log" 2>&1
	local code=$?
	set -e
	echo "=== ui tour $label exit $code ==="
	cat "$log"
	local msg="$home/openspades/Resources/SystemMessages.log"
	echo "=== ui tour $label SystemMessages.log ==="
	if [ -f "$msg" ]; then
		cat "$msg"
	fi
	if grep -F 'Fatal signal' "$log" || { [ -f "$msg" ] && grep -F 'Fatal signal' "$msg"; }; then
		echo "ui tour $label died on a signal." >&2
		exit 1
	fi
	if grep -F 'Unhandled exception' "$log" || { [ -f "$msg" ] && grep -F 'Unhandled exception' "$msg"; }; then
		echo "ui tour $label hit an unhandled exception." >&2
		exit 1
	fi
	local -a logs=("$log")
	if [ -f "$msg" ]; then
		logs+=("$msg")
	fi
	if grep -F 'GL error Invalid' "${logs[@]}" || grep -F 'Ignored GL error' "${logs[@]}" ||
		grep -F 'framebuffer is incomplete' "${logs[@]}" ||
		grep -F 'Error while compiling a shader' "${logs[@]}" ||
		grep -F 'Error while linking a program' "${logs[@]}" ||
		grep -F 'is not a program object' "${logs[@]}"; then
		echo "ui tour $label produced a GL error." >&2
		exit 1
	fi
	if ! grep -F 'UI tour passed' "${logs[@]}"; then
		echo "ui tour $label did not finish (exit $code)." >&2
		exit 1
	fi
	if [ "$code" -ne 0 ]; then
		echo "ui tour $label failed (exit $code)." >&2
		exit 1
	fi
	forbid_stale_images "$log" "$msg" "ui tour $label"
	forbid_pointer_before_mouse "$log" "$msg" "ui tour $label"
	require_pointer_hidden "$log" "$msg" "ui tour $label"
	require_log_line "UI gamepad active: yes" "$log" "$msg" "ui tour $label" \
		"that a gamepad was the active input"
	if [ "$before" = before ]; then
		require_log_line "UI keyboard hints: shown" "$log" "$msg" "ui tour $label" \
			"that keyboard hints were still drawn"
	else
		require_log_line "UI keyboard hints: hidden" "$log" "$msg" "ui tour $label" \
			"that keyboard hints were hidden"
		forbid_keyboard_hint "$log" "$msg" "ui tour $label"
	fi
	local name
	local expect
	case "$mode" in
		startup) expect="startup-graphics startup-audio" ;;
		menu) expect="main-menu server-browser setup-game setup-controls setup-controller" ;;
		world) expect="limbo-team limbo-weapon scoreboard hud-reload pause chat-log chat-say hud-spectate controller-test" ;;
		*) echo "unknown tour mode $mode" >&2; exit 1 ;;
	esac
	for name in $expect; do
		local file="$shots/$name.png"
		if [ ! -s "$file" ]; then
			echo "ui tour $label did not write $file" >&2
			exit 1
		fi
		check_png_size "$file"
		echo "ui tour $label shot $name.png"
	done
}

if [ -d /shots ]; then
	run_ui_tour before-startup startup /shots/before before
	run_ui_tour before-menu menu /shots/before before
	run_ui_tour before-world world /shots/before before
	run_ui_tour after-startup startup /shots/after after
	run_ui_tour after-menu menu /shots/after after
	run_ui_tour after-world world /shots/after after
	echo "1080p controller UI shots are in /shots/before and /shots/after."
else
	echo "OPENSPADES_UI_SHOTS mount /shots is missing; not capturing UI shots." >&2
	exit 1
fi
