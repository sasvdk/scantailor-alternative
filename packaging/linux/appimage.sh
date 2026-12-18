#!/bin/bash
# Makes the Linux AppImage of ScanTailor Alternative from a finished Release build: one file that runs on Linux
# systems with the glibc of the build machine or newer. Used by the release workflow (in an Ubuntu 22.04
# container); also runs on any x86_64 Linux with the tools below.
#
#   packaging/linux/appimage.sh <build folder> <vcpkg installed folder>/sta-x64-linux <output folder>
#
# The build must be configured with -DPORTABLE_VERSION=OFF (an AppImage cannot write next to itself; settings go
# to ~/.config) and -DCMAKE_INSTALL_PREFIX=/usr. Needs on PATH: linuxdeploy and linuxdeploy-plugin-qt, and in
# QMAKE the qmake of the Qt the build used. The libraries from vcpkg are linked into the program, so only Qt and
# the system libraries Qt needs are copied in; glibc, OpenGL, X11, fontconfig and freetype come from the user's
# system (linuxdeploy's standard exclude list).
#
# Writes only <output folder>/ScanTailor-Alternative-<version>-x86_64.AppImage.

set -euo pipefail

fail() {
  echo "appimage: $*" >&2
  exit 1
}

step() {
  echo
  echo "== $*"
}

[ $# -eq 3 ] || fail "usage: appimage.sh <build folder> <vcpkg installed triplet folder> <output folder>"
script_dir="$(cd "$(dirname "$0")" && pwd)"
source_dir="$(cd "$script_dir/../.." && pwd)"
build_dir="$(cd "$1" && pwd)"
libraries="$(cd "$2" && pwd)"
mkdir -p "$3"
out_dir="$(cd "$3" && pwd)"
[ -n "${QMAKE:-}" ] && [ -x "$QMAKE" ] || fail "QMAKE must name the qmake of the Qt the build used"
command -v linuxdeploy >/dev/null || fail "linuxdeploy is not on PATH"
command -v linuxdeploy-plugin-qt >/dev/null || fail "linuxdeploy-plugin-qt is not on PATH"

version="$(sed -n 's/^#define VERSION "\(.*\)"$/\1/p' "$source_dir/version.h.in")"
[ -n "$version" ] || fail "no VERSION in version.h.in"
appimage="$out_dir/ScanTailor-Alternative-$version-x86_64.AppImage"
[ ! -e "$appimage" ] || fail "$appimage exists already"
work_dir="$(mktemp -d)"
trap 'rm -rf "$work_dir"' EXIT
appdir="$work_dir/AppDir"

step "Installing the build into the AppDir"
DESTDIR="$appdir" cmake --install "$build_dir"
[ -x "$appdir/usr/bin/scantailor-advanced" ] || fail "the build installed no usr/bin/scantailor-advanced"

step "Adding the licenses"
doc="$appdir/usr/share/doc/scantailor-alternative"
mkdir -p "$doc/dependencies"
cp "$source_dir/LICENSE" "$doc/STA-GPL-3.txt"
cp "$source_dir/packaging/macos/licenses/Qt-LICENSE.txt" "$doc/Qt-LICENSE.txt"
for copyright in "$libraries"/share/*/copyright; do
  port="$(basename "$(dirname "$copyright")")"
  cp "$copyright" "$doc/dependencies/$port.txt"
done
echo "$(find "$doc/dependencies" -type f | wc -l) dependency licenses"

step "Copying Qt into the AppDir and packing the AppImage (linuxdeploy)"
qt_libs="$("$QMAKE" -query QT_INSTALL_LIBS)"
# linuxdeploy and its Qt plugin are AppImages themselves; unpacking them avoids needing FUSE.
export APPIMAGE_EXTRACT_AND_RUN=1
export LDAI_OUTPUT="$appimage"
LD_LIBRARY_PATH="$qt_libs${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" linuxdeploy --appdir "$appdir" --plugin qt \
  --desktop-file "$appdir/usr/share/applications/scantailor-advanced.desktop" \
  --icon-file "$appdir/usr/share/icons/hicolor/scalable/apps/scantailor-advanced.svg" \
  --output appimage
[ -f "$appimage" ] || fail "linuxdeploy made no $appimage"
chmod +x "$appimage"

step "Checking that every library is in the AppImage or on every Linux system"
(cd "$work_dir" && "$appimage" --appimage-extract >/dev/null)
unpacked="$work_dir/squashfs-root"
missing="$(find "$unpacked/usr" -type f \( -name '*.so*' -o -path '*/bin/*' \) -exec sh -c \
  'file -b "$1" | grep -q ELF && LD_LIBRARY_PATH="$2/usr/lib" ldd "$1" | sed -n "s#^[[:space:]]*\([^ ]*\) => not found#$1 needs \1#p"' \
  _ {} "$unpacked" \; | sed "s#$unpacked/##")"
[ -z "$missing" ] || fail "libraries that are neither in the AppImage nor found on this system:
$missing"
echo "every library is found"

step "Starting it (10 seconds on a virtual screen, with the shipped X11 platform plugin)"
set +e
HOME="$work_dir/home" timeout --kill-after=5 10 xvfb-run -a "$appimage"
status=$?
set -e
# 124: still running when timeout stopped it, which is what a working program does.
[ "$status" -eq 124 ] || fail "the AppImage stopped by itself (exit code $status)"
echo "starts"

step "Done"
echo "AppImage: $appimage"
echo "size:     $(du -h "$appimage" | cut -f1)"
echo "sha256:   $(sha256sum "$appimage" | cut -d' ' -f1)"
echo "needs:    glibc $(ldd --version | head -1 | awk '{print $NF}') or newer, x86_64"
