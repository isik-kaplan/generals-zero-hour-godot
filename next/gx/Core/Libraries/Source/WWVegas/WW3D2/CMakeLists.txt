set(WW3D2_SRC
    coltest.h
    coltype.h
    formconv.cpp
    formconv.h
    light.cpp
    light.h
    mesh.h
    hostrender.cpp
    hostrender.h
    render2dsentence.cpp
    render2dsentence.h
    rendobj.cpp
    rendobj.h
    robjlist.h
    surfaceclass.cpp
    surfaceclass.h
    texture.cpp
    texture.h
    texturefilter.cpp
    texturefilter.h
    w3d_file.h
    ww3d.cpp
    ww3d.h
    ww3dformat.cpp
    ww3dformat.h
)

add_library(corei_ww3d2 INTERFACE)

target_sources(corei_ww3d2 INTERFACE ${WW3D2_SRC})

# GeneralsX @build fbraz 11/02/2026 BenderAI - Enable FreeType text rendering on Linux/macOS
target_compile_definitions(corei_ww3d2 INTERFACE
    $<$<PLATFORM_ID:Linux,Darwin,Emscripten>:SAGE_USE_FREETYPE>
    $<$<PLATFORM_ID:Linux,Darwin>:SAGE_USE_FONTCONFIG>
)

target_include_directories(corei_ww3d2 INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

if (MSVC AND NOT IS_VS6_BUILD)
    target_link_libraries(corei_ww3d2 INTERFACE
        comsuppw
    )
endif()

# GeneralsX @build fbraz 11/02/2026 BenderAI - FreeType2 for Unix text rendering (Linux + macOS Phase 5)
if(UNIX)
    find_package(Freetype REQUIRED)
endif()
if(UNIX AND NOT EMSCRIPTEN)
    # GeneralsX @build felipebraz 20/06/2025 fontconfig needed on macOS too (render2dsentence.cpp uses Locate_Font_FontConfig)
    find_package(Fontconfig REQUIRED)
endif()
if(APPLE)
    # GeneralsX @build felipebraz 24/02/2026 fontconfig static lib (vcpkg) links iconv; must be explicit on macOS
    find_package(Iconv REQUIRED)
endif()

target_link_libraries(corei_ww3d2 INTERFACE
    core_wwlib
    core_wwmath
    corei_platform
    core_gx_perf_stats
    d3d8_headers
    $<$<PLATFORM_ID:Linux,Darwin,Emscripten>:Freetype::Freetype>
    $<$<PLATFORM_ID:Linux>:Fontconfig::Fontconfig>
    $<$<PLATFORM_ID:Darwin>:Fontconfig::Fontconfig>
    $<$<PLATFORM_ID:Darwin>:Iconv::Iconv>
)
