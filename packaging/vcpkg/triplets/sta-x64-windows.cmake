# The libraries of the Windows package. Qt's MSVC 2022 x64 package uses the dynamic Microsoft runtime.
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)
# The same compiler as STA itself (MSVC 14.44, the last Visual Studio 2022 compiler): vcpkg refuses any other.
set(VCPKG_PLATFORM_TOOLSET v143)
set(VCPKG_PLATFORM_TOOLSET_VERSION 14.44)
# STA links Boost statically (as upstream ScanTailor Advanced does).
if(PORT MATCHES "^boost-")
  set(VCPKG_LIBRARY_LINKAGE static)
endif()
