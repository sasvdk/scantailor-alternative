# Windows package

Everything that makes the Windows zip, so it can be made from this repository alone (on a PC or by a
GitHub Actions release workflow):

- The libraries (OpenCV, libtiff, libpng, libjpeg-turbo, zlib, Boost) come from `packaging/vcpkg`, triplet
  `sta-x64-windows`.
- `dist-manifest.txt`: every file of the package, one per line. A file that is not listed is not shipped;
  a listed file that cannot be found stops the package. A new file is added here on purpose.
- `RELEASE-NOTES.md`: the release notes that go into the zip, edited here for each release. The first line
  must be `# ScanTailor Alternative <version>` with the version in `version.h.in`.
- `licenses/qt-installer/`: Qt's license files as the Qt installer ships them (the Qt download used by
  GitHub Actions has none).
- `package.ps1` (with `PeImports.ps1`): builds the package folder and zip from an empty folder and checks
  it: exactly the manifest's files, every DLL a program or library loads is in the package or part of
  Windows, and the program starts with only its own DLLs. Run it after a Release build with
  `BUILD_TESTS=ON` (the build runs windeployqt, which makes `translations\qt_*.qm`); the comment at its top
  lists the parameters. It runs in Windows PowerShell 5.1 and PowerShell 7.
- `Enter-Msvc.ps1`: sets up MSVC 14.44 (and stops when another version would be used) for the release
  workflow; `Write-PackageChecks.ps1`: turns CTest's JUnit report into `PACKAGE-CHECKS.json`.
