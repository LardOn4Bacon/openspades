#!/bin/bash
# Build OpenSpades inside Fedora 44 aarch64 and stage a relocatable tree.
# The non-free paks are never downloaded and never copied into the output.
set -euo pipefail

if [ "$(uname -m)" != "aarch64" ]; then
	echo "This script must run on aarch64 (got $(uname -m))." >&2
	exit 1
fi

export CMAKE_POLICY_VERSION_MINIMUM=3.5

dnf install -y --setopt=install_weak_deps=False \
	gcc-c++ cmake pkgconf-pkg-config make \
	glew-devel openssl-devel libcurl-devel \
	SDL2-devel SDL2_image-devel freealut-devel \
	freetype-devel opus-devel opusfile-devel \
	libjpeg-turbo-devel \
	libXext-devel libXinerama-devel libXft-devel \
	wayland-devel wayland-protocols-devel libxkbcommon-devel libdecor-devel \
	libdrm-devel mesa-libgbm-devel mesa-libEGL-devel \
	pulseaudio-libs-devel alsa-lib-devel \
	ImageMagick zip unzip patchelf binutils file which curl ca-certificates \
	ShellCheck

# The rear-button helper is shell. Check it before the compile.
bash /src/tools/rp6-rear-buttons-test.sh

# Fedora 44's SDL2 package is sdl2-compat. It dlopens SDL3 and does not
# contain the Wayland or KMSDRM drivers. Build SDL 2.32 with both.
sdl_ver=2.32.10
curl -fL --retry 3 -o /tmp/SDL2.tar.gz \
	"https://github.com/libsdl-org/SDL/releases/download/release-${sdl_ver}/SDL2-${sdl_ver}.tar.gz"
rm -rf "/tmp/SDL2-${sdl_ver}" /tmp/sdl2-build
tar -xzf /tmp/SDL2.tar.gz -C /tmp
cmake -S "/tmp/SDL2-${sdl_ver}" -B /tmp/sdl2-build \
	-DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_INSTALL_PREFIX=/usr/local \
	-DSDL_SHARED=ON \
	-DSDL_STATIC=OFF \
	-DSDL_TEST=OFF \
	-DSDL_TESTS=OFF \
	-DSDL_WAYLAND=ON \
	-DSDL_KMSDRM=ON \
	-DSDL_X11=ON \
	-DSDL_OPENGL=ON \
	-DSDL_OPENGLES=ON \
	-DSDL_VULKAN=OFF \
	-DSDL_PIPEWIRE=OFF \
	-DSDL_PULSEAUDIO=ON \
	-DSDL_ALSA=ON \
	-DSDL_JACK=OFF
cmake --build /tmp/sdl2-build -j"$(nproc)"
cmake --install /tmp/sdl2-build
export SDL2DIR=/usr/local
export CMAKE_PREFIX_PATH=/usr/local
export PKG_CONFIG_PATH="/usr/local/lib64/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"

cat >/tmp/sdl-drivers.c <<'EOF'
#include <SDL.h>
#include <stdio.h>
#include <string.h>
int main(void) {
	int n = SDL_GetNumVideoDrivers();
	int wayland = 0, kms = 0;
	for (int i = 0; i < n; i++) {
		const char *name = SDL_GetVideoDriver(i);
		puts(name);
		if (strcmp(name, "wayland") == 0)
			wayland = 1;
		if (strcmp(name, "KMSDRM") == 0)
			kms = 1;
	}
	return wayland && kms ? 0 : 1;
}
EOF
gcc -o /tmp/sdl-drivers /tmp/sdl-drivers.c \
	-I/usr/local/include/SDL2 -L/usr/local/lib64 -Wl,-rpath,/usr/local/lib64 -lSDL2
echo "SDL 2.32 video drivers:"
/tmp/sdl-drivers
if strings /usr/local/lib64/libSDL2-2.0.so.0 | grep -q 'Failed loading SDL3'; then
	echo "Installed SDL is still sdl2-compat." >&2
	exit 1
fi

if ! command -v convert >/dev/null 2>&1 && command -v magick >/dev/null 2>&1; then
	printf '#!/bin/sh\nexec magick "$@"\n' >/usr/local/bin/convert
	chmod +x /usr/local/bin/convert
fi

src=/tmp/openspades-src
rm -rf "$src"
mkdir -p "$src"
# The workflow mounts the repo read-only at /src.
cp -a /src/. "$src/"
cd "$src"

cmake -S . -B build \
	-DCMAKE_BUILD_TYPE=Release \
	-DCMAKE_PREFIX_PATH=/usr/local \
	-DCMAKE_POSITION_INDEPENDENT_CODE=ON \
	-DOPENSPADES_NONFREE_RESOURCES=OFF \
	-DOPENSPADES_YSR=OFF \
	-DCMAKE_INSTALL_PREFIX=/usr

cmake --build build -j"$(nproc)"

if [ ! -x build/bin/openspades-as-smoke ]; then
	echo "openspades-as-smoke was not built" >&2
	exit 1
fi
echo "Running AngelScript smoke test"
./build/bin/openspades-as-smoke
if [ ! -x build/bin/openspades-gamepad-choice ]; then
	echo "openspades-gamepad-choice was not built" >&2
	exit 1
fi
echo "Running gamepad choice test"
./build/bin/openspades-gamepad-choice
if [ ! -x build/bin/openspades-gyro-aim ]; then
	echo "openspades-gyro-aim was not built" >&2
	exit 1
fi
echo "Running gyro aim test"
./build/bin/openspades-gyro-aim
if [ ! -x build/bin/openspades-flick-stick ]; then
	echo "openspades-flick-stick was not built" >&2
	exit 1
fi
echo "Running flick stick test"
./build/bin/openspades-flick-stick
if [ ! -x build/bin/openspades-control-layout ]; then
	echo "openspades-control-layout was not built" >&2
	exit 1
fi
echo "Running control layout test"
./build/bin/openspades-control-layout
if [ ! -x build/bin/openspades-fps-stats ]; then
	echo "openspades-fps-stats was not built" >&2
	exit 1
fi
echo "Running fps stats test"
./build/bin/openspades-fps-stats

link_txt=$(find build -path '*OpenSpades.dir/link.txt' | head -1)
if [ -z "$link_txt" ] || ! grep -q '/usr/local/lib64/libSDL2' "$link_txt"; then
	echo "OpenSpades was not linked to /usr/local SDL 2.32." >&2
	if [ -n "$link_txt" ]; then
		grep SDL2 "$link_txt" >&2 || true
	fi
	exit 1
fi

cmake --install build --prefix /tmp/os-install

stage=/tmp/os-stage
rm -rf "$stage"
mkdir -p "$stage/bin" "$stage/lib" "$stage/Resources"

bin=/tmp/os-install/games/openspades
if [ ! -x "$bin" ]; then
	echo "Installed binary not found at $bin" >&2
	find /tmp/os-install -type f -print >&2
	exit 1
fi
cp "$bin" "$stage/bin/openspades"
file "$stage/bin/openspades" | grep -q 'ARM aarch64'

res=/tmp/os-install/share/games/openspades/Resources
cp -a "$res"/. "$stage/Resources/"
if [ -d /tmp/os-install/share/icons ]; then
	mkdir -p "$stage/share"
	cp -a /tmp/os-install/share/icons "$stage/share/"
fi

if find "$stage" -type f \( -name 'pak000-Nonfree.pak' -o -name 'font-unifont.pak' \) | grep -q .; then
	echo "Build staged a non-free pak. Refusing to package it." >&2
	exit 1
fi

# Bundle every shared library the binary needs that Armada's immutable
# image cannot be assumed to have. cp must dereference: Fedora's soname
# paths are symlinks (libGLEW.so.2.2 -> libGLEW.so.2.2.0). Copying the
# symlink left a dangling libGLEW.so.2.2 in the archive, and the device
# reported "cannot open shared object file" because it does not ship GLEW.
#
# Left for the device on purpose, so the freedreno driver is used and the
# Fedora 44 C++ runtime is not duplicated:
#   glibc, libstdc++ / libgcc_s (same major; this build is Fedora 44)
#   libGL, libEGL, libOpenGL, libGLX, libGLdispatch, libdrm, libgbm
#   X11 / xcb / Wayland / xkbcommon (KDE Plasma on the image)
# openal-soft is installed by Armada and is dlopen'd, not linked.
is_system_lib() {
	case "$(basename "$1")" in
	libc.so.* | libm.so.* | libdl.so.* | libpthread.so.* | librt.so.* | libresolv.so.* | libutil.so.* | libgcc_s.so.* | libstdc++.so.* | libcrypt.so.* | ld-linux*)
		return 0
		;;
	libGL.so* | libGLdispatch.so* | libGLX.so* | libOpenGL.so* | libEGL.so* | libdrm.so* | libgbm.so* | libglapi.so* | libvulkan.so*)
		return 0
		;;
	libX11.so* | libXext.so* | libXinerama.so* | libXft.so* | libXrandr.so* | libXcursor.so* | libXfixes.so* | libXi.so* | libXrender.so* | libXss.so* | libxcb*.so* | libXau.so* | libXdmcp.so*)
		return 0
		;;
	libwayland*.so* | libxkbcommon.so* | libdecor*.so*)
		return 0
		;;
	*)
		return 1
		;;
	esac
}

copy_lib() {
	local lib="$1" real soname dest
	[ -n "$lib" ] && [ -e "$lib" ] || return 0
	if is_system_lib "$lib"; then
		return 0
	fi
	real=$(readlink -f "$lib")
	[ -f "$real" ] || return 0
	if is_system_lib "$real"; then
		return 0
	fi
	soname=$(readelf -d "$real" | awk '/SONAME/ { print $NF }' | tr -d '[]' || true)
	if [ -z "$soname" ]; then
		soname=$(basename "$real")
	fi
	if is_system_lib "$soname"; then
		return 0
	fi
	dest="$stage/lib/$soname"
	if [ -f "$dest" ] && [ ! -L "$dest" ]; then
		return 0
	fi
	rm -f "$dest"
	cp -L -- "$real" "$dest"
	chmod a+rX "$dest"
}

bundle_from() {
	local target="$1" lib
	[ -f "$target" ] || return 0
	while IFS= read -r lib; do
		copy_lib "$lib"
	done < <(ldd "$target" | awk '/=> \// { print $3 }')
}

before=0
for _ in 1 2 3 4 5 6 7 8; do
	bundle_from "$stage/bin/openspades"
	for lib in "$stage/lib"/*; do
		[ -f "$lib" ] || continue
		bundle_from "$lib"
	done
	after=$(find "$stage/lib" -type f | wc -l)
	if [ "$after" = "$before" ]; then
		break
	fi
	before=$after
done

if find "$stage/lib" -type l | grep -q .; then
	echo "lib/ still contains symlinks; the device cannot follow them." >&2
	find "$stage/lib" -type l -ls >&2
	exit 1
fi
if [ ! -f "$stage/lib/libGLEW.so.2.2" ] || [ -L "$stage/lib/libGLEW.so.2.2" ]; then
	echo "libGLEW.so.2.2 was not bundled as a real file." >&2
	exit 1
fi
if strings "$stage/lib/libSDL2-2.0.so.0" | grep -q 'Failed loading SDL3'; then
	echo "The staged SDL2 is sdl2-compat, which has no Wayland or KMSDRM driver." >&2
	exit 1
fi

patchelf --set-rpath '$ORIGIN/../lib' "$stage/bin/openspades"
for lib in "$stage/lib"/*; do
	[ -f "$lib" ] || continue
	patchelf --set-rpath '$ORIGIN' "$lib"
done
if ! readelf -d "$stage/bin/openspades" | grep -F -q '$ORIGIN/../lib'; then
	echo "openspades is missing RPATH \$ORIGIN/../lib" >&2
	exit 1
fi

# Every DT_NEEDED entry is either a device library or a real file in lib/.
while IFS= read -r needed; do
	[ -n "$needed" ] || continue
	if is_system_lib "$needed"; then
		continue
	fi
	if [ ! -f "$stage/lib/$needed" ] || [ -L "$stage/lib/$needed" ]; then
		echo "Missing bundled dependency $needed" >&2
		exit 1
	fi
done < <(readelf -d "$stage/bin/openspades" | awk '/NEEDED/ { print $NF }' | tr -d '[]')

echo "Bundled shared libraries:"
find "$stage/lib" -type f -printf '%f\n' | sort | tee "$stage/BUNDLED-LIBS.txt"

# Optional extras produced by later packaging commits. Missing files are fine.
if [ -f "$src/packaging/armada/openspades.sh" ]; then
	cp "$src/packaging/armada/openspades.sh" "$stage/openspades.sh"
	chmod +x "$stage/openspades.sh"
fi
if [ -f "$src/tools/rp6-rear-buttons.sh" ]; then
	mkdir -p "$stage/tools"
	cp "$src/tools/rp6-rear-buttons.sh" "$stage/tools/rp6-rear-buttons.sh"
	chmod +x "$stage/tools/rp6-rear-buttons.sh"
fi
if [ -f "$src/packaging/armada/user-config.cfg" ]; then
	cp "$src/packaging/armada/user-config.cfg" "$stage/user-config.cfg"
fi
if [ -f "$src/packaging/SIDELOAD.md" ]; then
	cp "$src/packaging/SIDELOAD.md" "$stage/SIDELOAD.md"
fi
if [ -f "$src/packaging/CONTROLS.md" ]; then
	cp "$src/packaging/CONTROLS.md" "$stage/CONTROLS.md"
fi

if [ ! -x "$stage/openspades.sh" ]; then
	cat >"$stage/run.sh" <<'EOF'
#!/bin/sh
# Minimal launcher. Later packaging adds pak download and a desktop entry.
ROOT=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
cd "$ROOT"
export LD_LIBRARY_PATH="$ROOT/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
exec "$ROOT/bin/openspades" "$@"
EOF
	chmod +x "$stage/run.sh"
fi

cat >"$stage/README.txt" <<'EOF'
OpenSpades Fedora 44 aarch64 build.
Built with the in-repo paks only. pak000-Nonfree.pak and font-unifont.pak
are not in this archive. Launch with ./openspades.sh from this directory.
Shared libraries the image may not have (including GLEW) are real files in lib/.
Mesa libGL / libEGL are not bundled; the device driver is used.
Extract this tree into its own directory. See SIDELOAD.md.
EOF

mkdir -p /out
tar -C "$stage" -czf /out/openspades-fedora44-aarch64.tar.gz .
echo "Wrote /out/openspades-fedora44-aarch64.tar.gz"
# head closes the pipe early. With pipefail that is exit 141 even after a good archive.
tar -tzf /out/openspades-fedora44-aarch64.tar.gz | head -40 || true
