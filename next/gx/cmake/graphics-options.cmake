# Where the Direct3D 8 headers come from. Nothing of Direct3D is linked: Godot draws.
# Included before d3d8-headers.cmake and config-build.cmake.

include_guard(GLOBAL)

set(DXVK_NATIVE_TARBALL_URL "https://github.com/doitsujin/dxvk/releases/download/v2.6/dxvk-native-2.6-steamrt-sniper.tar.gz")

# Windows takes the headers from min-dx8-sdk
if(WIN32 AND NOT DEFINED SAGE_USE_DX8)
    set(SAGE_USE_DX8 ON CACHE BOOL "Use the native DirectX 8 SDK headers/libs (Windows only)")
else()
    option(SAGE_USE_DX8 "Use the native DirectX 8 SDK headers/libs (Windows only)" OFF)
endif()
