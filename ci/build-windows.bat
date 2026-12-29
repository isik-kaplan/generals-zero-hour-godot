@echo off
rem Builds the engine library for Windows. Run in the root of the repository, with godot-cpp and vcpkg beside gx.
set ROOT=%CD%
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set VS=%%i
call "%VS%\VC\Auxiliary\Build\vcvarsall.bat" x64 || exit /b 11
set VCPKG_ROOT=%ROOT%\vcpkg
set VCPKG_DISABLE_METRICS=1
set VCPKG_DEFAULT_BINARY_CACHE=%ROOT%\vcpkg-cache
if not exist vcpkg-cache mkdir vcpkg-cache
if not exist vcpkg\vcpkg.exe call vcpkg\bootstrap-vcpkg.bat -disableMetrics || exit /b 12
cd /d "%ROOT%\godot-cpp"
if not exist build\bin\libgodot-cpp*.lib (
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DGODOTCPP_TARGET=template_release -DGODOTCPP_API_VERSION=4.7 -DGODOTCPP_USE_STATIC_CPP=OFF || exit /b 15
  cmake --build build || exit /b 16
)
cd /d "%ROOT%\gx"
cmake --preset win64 -DVCPKG_INSTALL_OPTIONS=--x-buildtrees-root=C:/vb -DSAGE_UPDATE_CHECK=OFF -DSAGE_USE_NGMP=OFF -DRTS_BUILD_OPTION_FFMPEG=ON -DVCPKG_MANIFEST_FEATURES=ffmpeg -DRTS_BUILD_OPTION_LTO=OFF -DRTS_BUILD_GENERALS=OFF -DRTS_BUILD_GODOT=ON -DRTS_GAMEMEMORY_ENABLE=OFF || exit /b 13
cmake --build build\win64 --config RelWithDebInfo --target zhe_godot test_lockstep || exit /b 14
rem The Visual C++ runtime goes into the package, so that players need not install it.
mkdir "%ROOT%\runtime" 2>nul
copy "%VCToolsRedistDir%x64\Microsoft.VC143.CRT\*.dll" "%ROOT%\runtime\" >nul || exit /b 17
