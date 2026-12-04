#!/bin/bash
# Start the packaged binary under Xvfb and llvmpipe.
# 0.1.5-beta forces the startup window (package build 0 < 4), so the
# frame loop of that window is the UI this job can reach. The non-free
# pak is downloaded only into this container so SquareFontBig.png exists.
# It is not copied into the uploaded archive.
set -euo pipefail

if [ "$(uname -m)" != "aarch64" ]; then
	echo "This script must run on aarch64 (got $(uname -m))." >&2
	exit 1
fi

dnf install -y --setopt=install_weak_deps=False \
	mesa-libGL mesa-libEGL libglvnd-opengl mesa-libgbm mesa-dri-drivers libdrm \
	libXext libX11 libXrandr libXcursor libXfixes libXi \
	libxkbcommon libwayland-client libwayland-cursor libdecor \
	alsa-lib pulseaudio-libs \
	xorg-x11-server-Xvfb curl unzip ca-certificates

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
	printf 'r_renderer: %s\nr_vsync: 0\nr_allowSoftwareRendering: 1\ncl_showStartupWindow: 0\n' \
		"$renderer" >"$home/openspades/Resources/SPConfig.cfg"

	log="/tmp/openspades-ui-$name.txt"
	set +e
	# ./Resources is resolved from the working directory.
	cd "$root"
	xvfb-run -a -s '-screen 0 1280x720x24' \
		env XDG_DATA_HOME="$home" \
		LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
		SDL_VIDEODRIVER=x11 \
		LIBGL_ALWAYS_SOFTWARE=1 \
		GALLIUM_DRIVER=llvmpipe \
		timeout 25 "$root/bin/openspades" >"$log" 2>&1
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
	if ! grep -F 'Starting Client Loop' "$log"; then
		echo "$name run did not reach the client frame loop." >&2
		exit 1
	fi
	if [ "$code" -ne 124 ]; then
		echo "$name run left the frame loop (exit $code)." >&2
		exit 1
	fi
	echo "$name renderer stayed in the frame loop."
}

run_ui gl gl
run_ui sw sw
echo "Xvfb UI check passed for gl and sw."
