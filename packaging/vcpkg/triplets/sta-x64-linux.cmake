# The libraries of the Linux AppImage: linked into the program (static), so the AppImage carries no copies of
# them, and built as Release only (the AppImage never uses a debug build).
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CMAKE_SYSTEM_NAME Linux)
set(VCPKG_BUILD_TYPE release)
