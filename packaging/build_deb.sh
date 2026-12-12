#!/usr/bin/env bash
# Build OpenSPH (MIT, Pavel Sevecek) and OpenSPH Studio (studio/, a Dear ImGui
# front end) from source and package them as spacesim_<version>_amd64.deb for
# Ubuntu 24.04 / Linux Mint 22 (amd64).
#
# Usage: packaging/build_deb.sh [WORK_DIR]
#   WORK_DIR  where the source is cloned and built (default: ./_work)
# Output:     ./spacesim_${VERSION}_amd64.deb (repository root)
set -euo pipefail

PKG=spacesim
VERSION=1.2.0
ARCH=amd64
UPSTREAM_URL=https://gitlab.com/sevecekp/sph.git
UPSTREAM_COMMIT=c2141cf57c4ef8ed908ed0ceac9382c4522e2298
IMGUI_URL=https://github.com/ocornut/imgui.git
IMGUI_TAG=v1.91.5

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/.." && pwd)
WORK=$(realpath -m "${1:-$ROOT/_work}")
SRC=$WORK/opensph
IMGUI=$WORK/imgui-$IMGUI_TAG
BUILD=$WORK/build
STAGE=$WORK/pkgroot
OUT=$ROOT/${PKG}_${VERSION}_${ARCH}.deb

# 1. Source, pinned to a known commit.
if [ ! -d "$SRC/.git" ]; then
    git clone --filter=blob:none "$UPSTREAM_URL" "$SRC"
fi
git -C "$SRC" fetch --depth 1 origin "$UPSTREAM_COMMIT" 2>/dev/null || true
git -C "$SRC" checkout -q --force "$UPSTREAM_COMMIT"
if [ ! -d "$IMGUI" ]; then
    git clone --depth 1 --branch "$IMGUI_TAG" "$IMGUI_URL" "$IMGUI"
fi

# 2. Portable flags: upstream builds Release with -march=native, which would
#    make the package crash on CPUs older than the build machine.
#    x86-64-v2 keeps the SSE4.1 the code requires.
sed -i 's/-march=native -mtune=native/-march=x86-64-v2 -mtune=generic/' "$SRC/CMakeLists.txt"
# Build OpenSPH Studio as part of the OpenSPH tree so it links the same core library.
grep -q 'STUDIO_DIR' "$SRC/CMakeLists.txt" ||
    echo 'add_subdirectory(${STUDIO_DIR} studio)' >> "$SRC/CMakeLists.txt"

# 3. Build.
cmake -S "$SRC" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release \
      -DSPH_VERSION="$VERSION" -DWITH_TBB=ON -DWITH_HDF5=ON \
      -DSTUDIO_DIR="$ROOT/studio" -DIMGUI_DIR="$IMGUI" \
      -DCMAKE_SKIP_RPATH=ON   # HDF5 is in the default library path; no RUNPATH
cmake --build "$BUILD" -j"$(nproc)"

# 4. Stage the package tree.
rm -rf "$STAGE"
install -d "$STAGE/DEBIAN" "$STAGE/usr/bin" \
           "$STAGE/usr/share/doc/$PKG" "$STAGE/usr/share/applications"
for exe in opensph opensph-cli opensph-info opensph-studio; do
    bin=$(find "$BUILD" -type f -name "$exe" -perm -u+x | head -1)
    [ -n "$bin" ] || { echo "missing build output: $exe" >&2; exit 1; }
    install -m 0755 -s "$bin" "$STAGE/usr/bin/$exe"
done
ln -s opensph-studio "$STAGE/usr/bin/spacesim"
install -m 0644 "$HERE/spacesim.desktop" "$HERE/opensph-studio.desktop" "$STAGE/usr/share/applications/"

{
    echo "Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/"
    echo "Upstream-Name: OpenSPH"
    echo "Source: $UPSTREAM_URL (commit $UPSTREAM_COMMIT)"
    echo
    echo "Files: *"
    echo "Copyright: 2018 Pavel Sevecek"
    echo "License: MIT"
    sed 's/^$/./; s/^/ /' "$SRC/LICENSE"
    echo
    echo "Files: usr/bin/opensph-studio"
    echo "Copyright: 2014-2024 Omar Cornut (Dear ImGui, statically linked)"
    echo "License: MIT"
    sed 's/^$/./; s/^/ /' "$IMGUI/LICENSE.txt"
} > "$STAGE/usr/share/doc/$PKG/copyright"
printf '%s (%s) noble; urgency=medium\n\n  * Package OpenSPH commit %s with OpenSPH Studio (sandbox editor,\n    trajectory preview, replay timeline, body-follow camera).\n\n -- %s  %s\n' \
    "$PKG" "$VERSION" "${UPSTREAM_COMMIT:0:12}" "spacesim packager <packager@localhost>" \
    "$(date -R)" | gzip -9n > "$STAGE/usr/share/doc/$PKG/changelog.gz"

# 5. Control file, with runtime dependencies computed from the binaries.
mkdir -p "$WORK/shlibs/debian"
: > "$WORK/shlibs/debian/control"
DEPENDS=$(cd "$WORK/shlibs" && dpkg-shlibdeps -O "$STAGE"/usr/bin/opensph* 2>/dev/null \
          | sed -n 's/^shlibs:Depends=//p')
SIZE=$(du -sk --exclude=DEBIAN "$STAGE" | cut -f1)
cat > "$STAGE/DEBIAN/control" <<EOF
Package: $PKG
Version: $VERSION
Architecture: $ARCH
Maintainer: spacesim packager <packager@localhost>
Installed-Size: $SIZE
Depends: $DEPENDS, fonts-dejavu-core
Section: science
Priority: optional
Homepage: https://gitlab.com/sevecekp/sph
Description: OpenSPH simulation suite with the OpenSPH Studio interface
 OpenSPH is a library and graphical application for smoothed-particle
 hydrodynamics (SPH) and N-body simulations, specialised for asteroid
 impacts. Built from upstream source (MIT licence, Pavel Sevecek).
 .
 OpenSPH Studio is a real-time interface for it: pick a scenario, or build
 your own in the sandbox by dragging asteroids, icy bodies, iron bodies and
 planets into the scene, setting their velocities and previewing their
 trajectories and impacts. Runs are shown live in an OpenGL view with glow
 and lit-sphere rendering, colour maps, a replay timeline and a camera that
 can follow any body.
 .
 This package is OpenSPH, not the commercial SpaceSim program. It provides
 opensph-studio (also as spacesim), opensph (classic editor), opensph-cli
 and opensph-info.
EOF

# 6. Build the .deb.
dpkg-deb --root-owner-group --build "$STAGE" "$OUT"
echo "built $OUT"
