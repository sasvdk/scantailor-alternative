# ScanTailor Alternative

ScanTailor Alternative (STA) is an interactive post-processing tool for scanned pages: it splits,
deskews, crops and cleans up scans of books and magazines and turns them into clean output pages,
ready for a PDF or a comic book file. It is based on
[ScanTailor Advanced](https://github.com/ScanTailor-Advanced/scantailor-advanced) and adds its own
tools for working with old, yellowed paper and magazine scans.

**Download:** see [Releases](../../releases) for the Windows build (64-bit, Windows 10 and 11).
Unzip it anywhere and run `scantailor.exe`; it needs no installation.

**Requirements:** 64-bit Windows 10 or 11. Windows 7 and 8 are not supported: STA is built on Qt 6,
which needs Windows 10. On Windows 7 it stops at once with "The procedure entry point
CreateDXGIFactory2 could not be located in the DLL dxgi.dll".

## What STA adds

- **Deskew Frame view:** place a frame on the text block; the top edge sets the rotation and the
  sides set the oblique (shear). Automatic oblique detection, and Deskew values right in Select
  Content.
- **Fill zones with paper texture:** repair torn corners, stains and specks with texture taken
  from the paper around them, so repairs keep the look of the original page. Fill presets on
  number keys, Ctrl-click to remove a speck, fill outside a rectangle.
- **Paper restoration:** convert yellowed paper to grayscale with adjustable tone and white point,
  clean the paper between printed areas, level presets.
- **Comic book files:** build a CBR or CBZ with covers, file names from patterns, and ComicInfo.xml
  (series, volume, number, year, month, day, publisher).
- **Import PDF**, a project info window, a preview mode, drag and drop in the thumbnails, and a
  "White on black pages" filter.
- **A reworked interface:** a new home screen, one panel style in all stages, light and dark
  schemes with teal accents, hotkeys, keyboard Tab order that follows the screen.
- **Faster:** pages appear sharp at once, faster page turning and stage switches, background
  rendering.
- **Languages:** English, German, Spanish, French, Italian, Japanese, Korean, Polish, Portuguese
  and Russian.

Projects keep the ScanTailor Advanced file format; STA adds a few elements that other versions
ignore. The full list of changes is in `RELEASE-NOTES.md` in each release.

## Building

STA is built and released for 64-bit Windows. It needs:

- CMake 3.16 or later and a C++17 compiler (MSVC 2022 is used for the releases);
- Qt 6 (6.8 is used for the releases) with the Svg and PDF modules;
- Boost (headers; the unit test framework when tests are built), libjpeg, libpng, libtiff, zlib;
- OpenCV (core and imgproc).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<Qt 6 folder>
cmake --build build --config Release
```

Add `-DBUILD_TESTS=OFF` to leave out the tests and check programs. `TESTING.md` describes them.
The Qt 5 build, the Debian and Flatpak packaging and the cross-build script of ScanTailor Advanced
were removed in 1.0.100: they no longer matched this program.

## Building on macOS and Linux

The sources are written for these systems too, but **this has not been tested on a Mac or a Linux
machine yet**; expect to fix a few things. Install the same dependencies as above, for example:

```
# Debian / Ubuntu
sudo apt install cmake ninja-build libboost-dev libboost-test-dev libtiff-dev libpng-dev libjpeg-dev zlib1g-dev libopencv-dev
# Debian / Ubuntu 24.04 or newer, system Qt 6 instead of the Qt installer (the Qt PDF development package
# qt6-pdf-dev is required: without its headers the build fails)
sudo apt install qt6-base-dev qt6-svg-dev qt6-pdf-dev qt6-tools-dev qt6-l10n-tools
# macOS (Homebrew)
brew install cmake ninja boost libtiff libpng jpeg-turbo zlib opencv@4 qtbase qtsvg qttools qtwebengine
```

and Qt 6.8 or newer with the Svg and PDF modules (on Linux from the Qt installer, `aqtinstall` or your
system; on macOS use Homebrew's Qt as above, because `opencv@4` installs it anyway and two Qt versions clash).
STA needs OpenCV 4: Homebrew's `opencv` is OpenCV 5, so use `opencv@4` and add
`-DOpenCV_DIR=$(brew --prefix opencv@4)/lib/cmake/opencv4` to the first cmake line. Then:

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=<Qt 6 folder>
cmake --build build
ctest --test-dir build        # with QT_QPA_PLATFORM=offscreen
```

For a build that only your own computer runs, `-DENABLE_NATIVE_ARCH=ON` optimizes release builds
for its processor (`-march=native`, GCC and Clang). Do not use it for packages: on a processor
without the same instructions the program stops with "Illegal instruction".

On macOS the build makes `scantailor-advanced.app` (Info.plist, icon and translations are inside).
`PORTABLE_VERSION` is off there by default, because a settings folder inside the app would break
its code signature; add `-DPORTABLE_VERSION=OFF` on other systems for the same effect. The Qt
libraries are not copied into the app by the build: run `macdeployqt build/scantailor-advanced.app`
afterwards (add `-dmg` for a disk image). On macOS the texts show the Command and Option keys
where they say Ctrl and Alt.

To make a package for other Macs with Apple Silicon, run `packaging/macos/package.sh` on a Mac with the
Homebrew packages above. It builds in `build-package`, copies Qt and the other libraries into the app,
checks that the app needs nothing from Homebrew, adds the licenses, signs it ad hoc and writes
`dist-macos/ScanTailor-Alternative-<version>-macos-arm64.zip`. Without an Apple developer account the
app names no developer, so macOS blocks it the first time: users allow it once in System Settings,
Privacy & Security, Open Anyway (the zip's "Read me first.txt" says how). The app runs on the macOS
version of the Mac that made it and newer, because Homebrew's libraries are built for that version.

## License and credits

STA is free software under the GNU General Public License v3 (see `LICENSE`). It builds on the
work of Joseph Artsimovich (ScanTailor), the ScanTailor Featured, Enhanced and Universal authors,
and 4lex4 and the ScanTailor Advanced contributors. Their copyright notices are kept in the source
files.

For the history of the program and the features inherited from it, see the
[ScanTailor Advanced README](https://github.com/ScanTailor-Advanced/scantailor-advanced#readme).
