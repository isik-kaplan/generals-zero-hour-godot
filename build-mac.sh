#!/bin/bash
# Build the Zero Hour engine natively on macOS, without the DXVK graphics layer, movies or online services.
set -eo pipefail
Z="$HOME/zh-engine"; cd "$Z"
export VCPKG_ROOT="$Z/vcpkg" VCPKG_DISABLE_METRICS=1 VCPKG_DEFAULT_BINARY_CACHE="$Z/vcpkg-cache" CLICOLOR=0
mkdir -p "$VCPKG_DEFAULT_BINARY_CACHE"
export ACLOCAL_PATH="$Z/tools/autoconf-archive-2024.10.16/m4"
[ -d vcpkg/.git ] || git clone --quiet --filter=blob:none https://github.com/microsoft/vcpkg.git
[ -x vcpkg/vcpkg ] || ./vcpkg/bootstrap-vcpkg.sh -disableMetrics
cd "${TREE:-$Z}/gx" # TREE=~/zh-engine/next builds the separate copy
if [ ! -f build/macos-vulkan/build.ninja ] || [ "$1" = configure ]; then
  cmake --preset macos-vulkan -DVCPKG_OVERLAY_TRIPLETS="$Z/triplets" -DVCPKG_INSTALL_OPTIONS="--clean-after-build" -DSAGE_GFX_DXVK=OFF -DSAGE_USE_MOLTENVK=OFF -DSAGE_UPDATE_CHECK=OFF -DSAGE_USE_NGMP=OFF \
    -DRTS_BUILD_OPTION_FFMPEG=ON -DVCPKG_MANIFEST_FEATURES=ffmpeg -DRTS_BUILD_OPTION_LTO=OFF -DRTS_BUILD_OPTION_SAGE_PATCH=OFF \
    -DRTS_GAMEMEMORY_ENABLE=OFF -DRTS_BUILD_GODOT=ON -DRTS_BUILD_GENERALS=OFF -DRTS_BUILD_CORE_TOOLS=OFF -DRTS_BUILD_ZEROHOUR_TOOLS=OFF
fi
nice -n 19 cmake --build build/macos-vulkan --target $([ -n "$TREE" ] || echo z_generals) zhe_godot match_test app_test server -j ${JOBS:-6}
echo BUILD-OK
