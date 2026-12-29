#!/bin/bash
# Builds the engine library for macOS (Apple silicon) or Linux (x86-64). Run in the root of the repository, with godot-cpp and vcpkg beside gx.
set -eo pipefail
R=$PWD; export VCPKG_ROOT="$R/vcpkg" VCPKG_DISABLE_METRICS=1 VCPKG_DEFAULT_BINARY_CACHE="$R/vcpkg-cache" CLICOLOR=0
mkdir -p "$VCPKG_DEFAULT_BINARY_CACHE"; [ -x vcpkg/vcpkg ] || ./vcpkg/bootstrap-vcpkg.sh -disableMetrics
if [ "$(uname)" = Darwin ]; then P=macos-vulkan; X=(-DVCPKG_OVERLAY_TRIPLETS="$R/triplets" -DSAGE_USE_MOLTENVK=OFF -DRTS_BUILD_OPTION_SAGE_PATCH=OFF); C=(-DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0)
else P=linux64-deploy; X=(-DCMAKE_POSITION_INDEPENDENT_CODE=ON); C=(-DCMAKE_POSITION_INDEPENDENT_CODE=ON); fi
if ! ls godot-cpp/build/bin/libgodot-cpp* >/dev/null 2>&1; then
  cmake -S godot-cpp -B godot-cpp/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DGODOTCPP_TARGET=template_release -DGODOTCPP_API_VERSION=4.7 "${C[@]}"
  cmake --build godot-cpp/build
fi
cd gx
cmake --preset $P "${X[@]}" -DVCPKG_INSTALL_OPTIONS=--clean-after-build -DSAGE_GFX_DXVK=OFF -DSAGE_UPDATE_CHECK=OFF -DSAGE_USE_NGMP=OFF -DRTS_BUILD_OPTION_FFMPEG=ON -DVCPKG_MANIFEST_FEATURES=ffmpeg \
  -DRTS_BUILD_OPTION_LTO=OFF -DRTS_GAMEMEMORY_ENABLE=OFF -DRTS_BUILD_GODOT=ON -DRTS_BUILD_GENERALS=OFF -DRTS_BUILD_CORE_TOOLS=OFF -DRTS_BUILD_ZEROHOUR_TOOLS=OFF
cmake --build build/$P --target zhe_godot
