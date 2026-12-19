# Libraries for the release builds

`vcpkg.json` lists the libraries STA needs besides Qt (OpenCV 4 core and imgproc with SIMD, libtiff, libpng,
libjpeg-turbo, zlib, Boost), all at one fixed vcpkg version (`builtin-baseline`), so every release build gets
exactly the same versions. The triplets say how they are built:

- `sta-x64-windows`: DLLs with the dynamic Microsoft runtime and MSVC 14.44, like Qt 6.8.3's msvc2022_64
  package; Boost static. The same triplet the Windows release has always used.
- `sta-x64-linux`: static libraries, Release only, linked into the program in the AppImage.

Install with the vcpkg of that exact commit:

```
vcpkg install --x-manifest-root=packaging/vcpkg --overlay-triplets=packaging/vcpkg/triplets --triplet=<triplet> --host-triplet=<triplet> --x-install-root=<folder>
```

The release workflow (`.github/workflows/release.yml`) does this; the packages are made by
`packaging/windows/package.ps1` and `packaging/linux/appimage.sh`.
