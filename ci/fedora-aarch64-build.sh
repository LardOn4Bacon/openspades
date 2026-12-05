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
	ImageMagick zip unzip patchelf file which curl ca-certificates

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

# Bundle shared libraries that Fedora 44 provides but a handheld image may
# not have installed. Leave glibc, Mesa, and the X11/Wayland client libs to
# the device so the freedreno GL driver is the one that gets loaded.
is_system_lib() {
	case "$(basename "$1")" in
	libc.so.* | libm.so.* | libdl.so.* | libpthread.so.* | librt.so.* | libresolv.so.* | libutil.so.* | libgcc_s.so.* | libstdc++.so.* | ld-linux*)
		return 0
		;;
	libGL.so* | libGLdispatch.so* | libGLX.so* | libOpenGL.so* | libEGL.so* | libdrm.so* | libgbm.so*)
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

copy_deps() {
	local target="$1"
	ldd "$target" | awk '/=>/ { print $3 }' | while read -r lib; do
		[ -n "$lib" ] && [ -f "$lib" ] || continue
		if is_system_lib "$lib"; then
			continue
		fi
		local base
		base="$(basename "$lib")"
		if [ ! -e "$stage/lib/$base" ]; then
			cp -a "$lib" "$stage/lib/$base"
		fi
	done
}

# Repeat so dependencies of bundled libraries are copied too.
for _ in 1 2 3 4 5; do
	copy_deps "$stage/bin/openspades"
	for lib in "$stage/lib"/*; do
		[ -f "$lib" ] || continue
		copy_deps "$lib"
	done
done

if command -v patchelf >/dev/null 2>&1; then
	patchelf --set-rpath '$ORIGIN/../lib' "$stage/bin/openspades" || true
fi

# Optional extras produced by later packaging commits. Missing files are fine.
if [ -f "$src/packaging/armada/openspades.sh" ]; then
	cp "$src/packaging/armada/openspades.sh" "$stage/openspades.sh"
	chmod +x "$stage/openspades.sh"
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
are not in this archive. Run from this directory so ./Resources is found.
Mesa libGL is intentionally not bundled; the device driver is used.
This build has not been run on a Retroid Pocket 6.
EOF

mkdir -p /out
tar -C "$stage" -czf /out/openspades-fedora44-aarch64.tar.gz .
echo "Wrote /out/openspades-fedora44-aarch64.tar.gz"
# head closes the pipe early. With pipefail that is exit 141 even after a good archive.
tar -tzf /out/openspades-fedora44-aarch64.tar.gz | head -40 || true
