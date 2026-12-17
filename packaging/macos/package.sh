#!/bin/bash
# Makes the ScanTailor Alternative package for Macs with Apple Silicon: a self-contained app in a zip, ready to
# attach to a GitHub release. Run it on a Mac that has the Homebrew packages from README.md:
#
#   packaging/macos/package.sh
#
# It writes only the build folder "build-package" and the output folder "dist-macos" in the source folder.
# Nothing is installed or changed elsewhere.
#
# Without an Apple developer account the app gets an ad-hoc signature, which names no developer. macOS then
# blocks the app the first time it is opened; users allow it once (see the read-me text below).

set -euo pipefail

script_dir="$(cd "$(dirname "$0")" && pwd)"
source_dir="$(cd "$script_dir/../.." && pwd)"
build_dir="$source_dir/build-package"
out_dir="$source_dir/dist-macos"
work_dir="$(mktemp -d -t sta-package)"
trap 'rm -rf "$work_dir"' EXIT

fail() {
  echo "package: $*" >&2
  exit 1
}

step() {
  echo
  echo "== $*"
}

find_macdeployqt() {
  local candidate
  candidate="$(command -v macdeployqt || true)"
  if [ -n "$candidate" ]; then
    echo "$candidate"
    return
  fi
  for formula in qtbase qttools; do
    candidate="$(brew --prefix "$formula")/bin/macdeployqt"
    if [ -x "$candidate" ]; then
      echo "$candidate"
      return
    fi
  done
}

# Every Mach-O file (program, libraries, plugins) in a folder, one per line.
list_macho_files() {
  find "$1" -type f -print0 | while IFS= read -r -d '' file; do
    if file -b "$file" | grep -q "Mach-O"; then
      echo "$file"
    fi
  done
}

# The run-path folders of a Mach-O file, with @loader_path and @executable_path filled in.
rpaths_of() {
  local file="$1" executable_dir="$2"
  local loader_dir
  loader_dir="$(dirname "$file")"
  otool -l "$file" | awk '/cmd LC_RPATH/ { wanted = 1 } wanted && $1 == "path" { print $2; wanted = 0 }' |
    sed -e "s#^@loader_path#$loader_dir#" -e "s#^@executable_path#$executable_dir#"
}

# The libraries a Mach-O file loads, without its own name.
dependencies_of() {
  local own_id
  own_id="$(otool -D "$1" | sed -n 2p)"
  otool -L "$1" | tail -n +2 | sed -E 's/^[[:space:]]+//; s/ \(compatibility version.*$//' | grep -vxF "${own_id:-//none//}" || true
}

# Checks that every library the app loads is inside the app or part of macOS, the way the system loader
# finds them. A library from Homebrew would make the app run on this Mac only.
check_bundle() {
  local app="$1"
  local app_real executable executable_dir executable_rpaths problems=0
  app_real="$(cd "$app" && pwd -P)"
  executable="$app/Contents/MacOS/$(/usr/libexec/PlistBuddy -c "Print :CFBundleExecutable" "$app/Contents/Info.plist")"
  executable_dir="$(dirname "$executable")"
  executable_rpaths="$(rpaths_of "$executable" "$executable_dir")"
  list_macho_files "$app" >"$work_dir/machos.txt"
  while IFS= read -r file; do
    local loader_dir own_rpaths
    loader_dir="$(dirname "$file")"
    own_rpaths="$(rpaths_of "$file" "$executable_dir")"
    if ! lipo -archs "$file" | grep -qw arm64; then
      echo "  not for Apple Silicon: ${file#"$app"/}"
      problems=$((problems + 1))
    fi
    while IFS= read -r dependency; do
      local resolved=""
      case "$dependency" in
        "" | /System/* | /usr/lib/*)
          continue
          ;;
        @executable_path/*)
          resolved="$executable_dir/${dependency#@executable_path/}"
          ;;
        @loader_path/*)
          resolved="$loader_dir/${dependency#@loader_path/}"
          ;;
        @rpath/*)
          while IFS= read -r rpath; do
            if [ -n "$rpath" ] && [ -e "$rpath/${dependency#@rpath/}" ]; then
              resolved="$rpath/${dependency#@rpath/}"
              break
            fi
          done <<<"$own_rpaths
$executable_rpaths"
          ;;
      esac
      if [ -z "$resolved" ] || [ ! -e "$resolved" ]; then
        echo "  ${file#"$app"/} needs $dependency, which is not in the app"
        problems=$((problems + 1))
        continue
      fi
      case "$(cd "$(dirname "$resolved")" && pwd -P)/" in
        "$app_real"/*) ;;
        *)
          echo "  ${file#"$app"/} loads $resolved from outside the app"
          problems=$((problems + 1))
          ;;
      esac
    done < <(dependencies_of "$file")
  done <"$work_dir/machos.txt"
  [ "$problems" -eq 0 ]
}

# The Homebrew package (formula) a bundled library or plugin came from, or nothing.
formula_of() {
  local name="$1" brew_prefix="$2" candidate real
  # GCC's runtime libraries (for OpenBLAS) are in lib/gcc/<version>.
  for candidate in "$brew_prefix"/opt/*/lib/"$name" "$brew_prefix"/opt/*/share/qt/plugins/*/"$name" \
    "$brew_prefix"/opt/*/lib/gcc/*/"$name"; do
    if [ -e "$candidate" ]; then
      real="$(cd "$(dirname "$candidate")" && pwd -P)"
      echo "$real" | sed -n 's#.*/Cellar/\([^/]*\)/.*#\1#p'
      return
    fi
  done
}

# One field of "brew info --json=v2" output; a license can be a structure ("any of"), printed as JSON.
formula_field() {
  /usr/bin/python3 -c '
import json, sys
value = json.load(open(sys.argv[1]))["formulae"][0].get(sys.argv[2])
print(value if isinstance(value, str) else json.dumps(value) if value else "unknown")
' "$1" "$2"
}

# The licenses of STA and of every Homebrew package whose files the app contains.
collect_licenses() {
  local app="$1" brew_prefix="$2" licenses="$3"
  local listing="$licenses/DEPENDENCIES.txt"
  mkdir -p "$licenses/dependencies"
  cp "$source_dir/LICENSE" "$licenses/STA-GPL-3.txt"
  find "$app/Contents/Frameworks" "$app/Contents/PlugIns" -mindepth 1 -maxdepth 2 \( -name "*.dylib" -o -name "*.framework" \) |
    while IFS= read -r item; do
      local name formula
      name="$(basename "$item")"
      formula="$(formula_of "$name" "$brew_prefix")"
      if [ -n "$formula" ]; then
        echo "$formula"
      else
        echo "  no Homebrew package found for $name" >&2
      fi
    done | sort -u >"$work_dir/formulas.txt"
  {
    echo "ScanTailor Alternative is licensed under the GNU GPL version 3 (STA-GPL-3.txt)."
    echo "The app contains these libraries from Homebrew (https://brew.sh); their license files are in"
    echo "the folder \"dependencies\" where the Homebrew package has them."
    echo
  } >"$listing"
  while IFS= read -r formula; do
    local keg info version license homepage copied=0
    keg="$(cd "$brew_prefix/opt/$formula" && pwd -P)"
    version="$(basename "$keg")"
    info="$work_dir/$formula.json"
    brew info --json=v2 --formula "$formula" >"$info"
    license="$(formula_field "$info" license)"
    homepage="$(formula_field "$info" homepage)"
    mkdir -p "$licenses/dependencies/$formula"
    for found in "$keg"/LICENSE* "$keg"/LICENCE* "$keg"/COPYING* "$keg"/COPYRIGHT* "$keg"/NOTICE* "$keg"/LICENSES \
      "$keg"/share/doc/*/LICENSE* "$keg"/share/doc/*/COPYING*; do
      if [ -e "$found" ]; then
        cp -R "$found" "$licenses/dependencies/$formula/"
        copied=$((copied + 1))
      fi
    done
    # Homebrew's Qt and GLib packages have no license file. Qt's is the one its installer ships (GPL 3 and
    # LGPL 3); GLib is "LGPL 2.1 or later", so the LGPL 3 text applies to it.
    if [ "$copied" -eq 0 ]; then
      case "$formula:$license" in
        qt*)
          cp "$script_dir/licenses/Qt-LICENSE.txt" "$licenses/dependencies/$formula/"
          ;;
        *LGPL*)
          cp "$script_dir/licenses/LGPL-3.0.txt" "$licenses/dependencies/$formula/"
          ;;
        *)
          rmdir "$licenses/dependencies/$formula"
          echo "  $formula: no license file in the Homebrew package; listed with its license name only" >&2
          ;;
      esac
    fi
    echo "$formula $version: $license, $homepage" >>"$listing"
  done <"$work_dir/formulas.txt"
}

# The newest macOS version any file in the app was built for: the app needs at least that version.
minimum_macos() {
  list_macho_files "$1" | while IFS= read -r file; do
    otool -l "$file" | awk '/cmd LC_BUILD_VERSION/ { b = 1 } b && $1 == "minos" { print $2; b = 0 }
      /cmd LC_VERSION_MIN_MACOSX/ { v = 1 } v && $1 == "version" { print $2; v = 0 }'
  done | sort -t. -k1,1n -k2,2n -k3,3n | tail -1
}

write_read_me() {
  local file="$1" version="$2" macos="$3"
  cat >"$file" <<EOF
ScanTailor Alternative $version for Macs with Apple Silicon (M1 or newer), macOS $macos or newer.

Installing: drag "ScanTailor Alternative" into the Applications folder.

The first time: this app has no signature from an Apple developer account, so macOS blocks it.
1. Open the app. macOS says it cannot check it for malicious software. Click Done.
2. Open System Settings, Privacy & Security. Near the bottom it names ScanTailor Alternative.
   Click Open Anyway and confirm with your password or Touch ID.
After that the app opens normally.

Licenses: the folder "licenses" (also inside the app, in Contents/Resources/licenses).
Source code: https://github.com/sasvdk/scantailor-alternative
EOF
}

step "Checking this Mac"
[ "$(uname -s)" = Darwin ] || fail "this script runs on macOS only"
[ "$(uname -m)" = arm64 ] || fail "this script makes the Apple Silicon package; this Mac is $(uname -m)"
command -v brew >/dev/null || fail "Homebrew is not installed (see README.md)"
brew_prefix="$(brew --prefix)"
opencv_dir="$(brew --prefix opencv@4)/lib/cmake/opencv4"
[ -d "$opencv_dir" ] || fail "OpenCV 4 is not installed: brew install opencv@4"
macdeployqt="$(find_macdeployqt)"
[ -n "$macdeployqt" ] || fail "macdeployqt not found; it comes with Homebrew's Qt (brew install qtbase qttools)"
echo "Homebrew: $brew_prefix"
echo "macdeployqt: $macdeployqt"

step "Building (Release) in $build_dir"
cmake -S "$source_dir" -B "$build_dir" -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=OFF \
  -DCMAKE_OSX_ARCHITECTURES=arm64 -DOpenCV_DIR="$opencv_dir" -Wno-dev >"$work_dir/configure.log" 2>&1 ||
  {
    tail -30 "$work_dir/configure.log"
    fail "cmake could not set up the build"
  }
cmake --build "$build_dir"
built_app="$build_dir/scantailor-advanced.app"
[ -d "$built_app" ] || fail "the build made no $built_app"
version="$(/usr/libexec/PlistBuddy -c "Print :CFBundleShortVersionString" "$built_app/Contents/Info.plist")"

name="ScanTailor-Alternative-$version-macos-arm64"
stage="$out_dir/$name"
zip="$out_dir/$name.zip"
if [ -e "$stage" ] || [ -e "$zip" ]; then
  echo "replacing the earlier $name in $out_dir"
  rm -rf "$stage" "$zip"
fi
mkdir -p "$stage"
app="$stage/ScanTailor Alternative.app"
ditto "$built_app" "$app"

step "Copying Qt and the other libraries into the app (macdeployqt)"
"$macdeployqt" "$app" -verbose=1 -libpath="$brew_prefix/lib" -always-overwrite >"$work_dir/macdeployqt.log" 2>&1 ||
  {
    tail -30 "$work_dir/macdeployqt.log"
    fail "macdeployqt failed"
  }
# macdeployqt checks the signature after changing the libraries, which breaks it; the app is signed below.
grep -i "error" "$work_dir/macdeployqt.log" | grep -vi "codesign\|invalid signature" | sed 's/^/  macdeployqt: /' || true
# Run paths into Homebrew would let the app find Homebrew's libraries on this Mac only.
list_macho_files "$app" | while IFS= read -r file; do
  otool -l "$file" | awk '/cmd LC_RPATH/ { wanted = 1 } wanted && $1 == "path" { print $2; wanted = 0 }' |
    while IFS= read -r rpath; do
      case "$rpath" in
        /*) install_name_tool -delete_rpath "$rpath" "$file" 2>/dev/null || true ;;
      esac
    done
done
# Homebrew's libraries find each other through @rpath, and their run paths pointed into Homebrew (removed
# above). The system loader also searches the program's own run paths, so the program names the app's
# library folder.
executable="$app/Contents/MacOS/$(/usr/libexec/PlistBuddy -c "Print :CFBundleExecutable" "$app/Contents/Info.plist")"
if ! otool -l "$executable" | grep -q "path @executable_path/../Frameworks ("; then
  install_name_tool -add_rpath "@executable_path/../Frameworks" "$executable"
fi

step "Checking that the app needs nothing from Homebrew"
check_bundle "$app" || fail "the app still needs files from outside it (listed above)"
echo "every library is inside the app or part of macOS"

step "Adding licenses and the read-me"
collect_licenses "$app" "$brew_prefix" "$stage/licenses"
ditto "$stage/licenses" "$app/Contents/Resources/licenses"
macos="$(minimum_macos "$app")"
[ -n "$macos" ] || fail "could not read which macOS version the app needs"
/usr/libexec/PlistBuddy -c "Set :LSMinimumSystemVersion $macos" "$app/Contents/Info.plist"
write_read_me "$stage/Read me first.txt" "$version" "$macos"

step "Signing (ad hoc, no developer account)"
xattr -cr "$app"
codesign --force --deep --sign - "$app"
codesign --verify --deep --strict "$app" || fail "the signature does not verify"
echo "signature verifies"

step "Packing $name.zip"
(cd "$out_dir" && ditto -c -k --sequesterRsrc --keepParent "$name" "$name.zip")
# The zip must give back a working app: frameworks need their symbolic links, the signature its files.
mkdir "$work_dir/unpacked"
ditto -x -k "$zip" "$work_dir/unpacked"
unpacked_app="$work_dir/unpacked/$name/ScanTailor Alternative.app"
codesign --verify --deep --strict "$unpacked_app" || fail "the app from the zip does not verify"
check_bundle "$unpacked_app" || fail "the app from the zip needs files from outside it"

step "Done"
echo "package:     $zip"
echo "size:        $(du -h "$zip" | cut -f1)"
echo "sha256:      $(shasum -a 256 "$zip" | cut -d' ' -f1)"
echo "version:     $version"
echo "needs:       macOS $macos or newer, Apple Silicon"
echo "libraries:   $(tr '\n' ' ' <"$work_dir/formulas.txt")"
