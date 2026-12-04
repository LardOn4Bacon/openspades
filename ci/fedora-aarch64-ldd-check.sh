#!/bin/bash
# Prove the staged tree loads without the build container's -devel packages.
# Runs in a fresh fedora:44 image. Installs only the libraries this package
# deliberately does not bundle, which Armada's Fedora 44 image provides:
# glibc and libstdc++ (already in the base), GLVND/Mesa, and X11/Wayland.
# GLEW, SDL2, freetype, opus, curl, jpeg, and png are not installed here.
set -euo pipefail

if [ "$(uname -m)" != "aarch64" ]; then
	echo "This script must run on aarch64 (got $(uname -m))." >&2
	exit 1
fi

# libOpenGL.so.0 is libglvnd-opengl. mesa-libGL pulls libglvnd-glx
# (libGLX.so.0) and not that package.
# Fedora's SDL2 is sdl2-compat, which dlopens SDL3. Armada installs
# sdl2-compat, so the device has SDL3. It is not a DT_NEEDED entry.
dnf install -y --setopt=install_weak_deps=False \
	mesa-libGL mesa-libEGL libglvnd-opengl mesa-libgbm libdrm \
	SDL3 \
	libXext libX11 libXrandr libXcursor libXfixes libXi \
	libxkbcommon libwayland-client libwayland-cursor libdecor \
	alsa-lib pulseaudio-libs binutils

if rpm -q glew >/dev/null 2>&1; then
	echo "The check image installed glew. It must resolve GLEW from the archive." >&2
	exit 1
fi

archive=/out/openspades-fedora44-aarch64.tar.gz
test -f "$archive"
root=/tmp/openspades-ldd
rm -rf "$root"
mkdir -p "$root"
tar -xf "$archive" -C "$root"

if [ ! -x "$root/bin/openspades" ] || [ ! -f "$root/lib/libGLEW.so.2.2" ]; then
	echo "Archive is missing bin/openspades or lib/libGLEW.so.2.2" >&2
	exit 1
fi
if [ -L "$root/lib/libGLEW.so.2.2" ]; then
	echo "libGLEW.so.2.2 is still a symlink." >&2
	exit 1
fi
if find "$root/lib" -type l | grep -q .; then
	echo "Archive lib/ contains symlinks." >&2
	find "$root/lib" -type l -ls >&2
	exit 1
fi

# Same library path the launcher exports.
export LD_LIBRARY_PATH="$root/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

echo "ldd bin/openspades"
ldd "$root/bin/openspades" | tee /tmp/openspades-ldd.txt
if grep -F 'not found' /tmp/openspades-ldd.txt; then
	echo "Unresolved libraries in bin/openspades" >&2
	exit 1
fi
if ! grep -F "libGLEW.so.2.2 => $root/lib/libGLEW.so.2.2" /tmp/openspades-ldd.txt >/dev/null; then
	echo "libGLEW.so.2.2 did not resolve inside the archive." >&2
	exit 1
fi

for lib in "$root/lib"/*; do
	[ -f "$lib" ] || continue
	if ! out=$(ldd "$lib"); then
		echo "ldd failed on $lib" >&2
		exit 1
	fi
	if printf '%s\n' "$out" | grep -F 'not found'; then
		echo "Unresolved libraries in $lib" >&2
		exit 1
	fi
done

# Past dynamic linking. No display is available; a video-init failure is fine.
# A missing .so is not.
cd "$root"
export SDL_VIDEODRIVER=dummy
export SDL_AUDIODRIVER=dummy
set +e
timeout 25 "$root/bin/openspades" > /tmp/openspades-run.txt 2>&1
code=$?
set -e
echo "openspades exit code: $code"
cat /tmp/openspades-run.txt
if grep -F "error while loading shared libraries" /tmp/openspades-run.txt; then
	echo "The binary failed to load a shared library." >&2
	exit 1
fi
# SquareFontBig.png is not in the in-repo paks. The launcher downloads it
# inside pak000-Nonfree.pak on the device, so a missing-font abort here is expected.
if grep -F "Failed to build at least one of the scripts" /tmp/openspades-run.txt; then
	echo "AngelScript failed to build the menu scripts." >&2
	exit 1
fi
echo "Clean Fedora 44 link check passed."
