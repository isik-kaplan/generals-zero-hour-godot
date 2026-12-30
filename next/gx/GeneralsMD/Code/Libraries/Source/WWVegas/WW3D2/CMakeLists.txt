set(WW3D2_SRC
    camera.cpp
    camera.h
    scene.cpp
    scene.h
)

# Coldwake: 3D models, then pictures and text
list(APPEND WW3D2_SRC
    ${CMAKE_SOURCE_DIR}/Coldwake/models/mesh.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/models/line.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/models/material.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/models/mesh_load.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/models/clip.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/models/figure.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/models/skeleton.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/models/box.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/models/store.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/flat/font.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/flat/shapes.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/flat/text.cpp
    ${CMAKE_SOURCE_DIR}/Coldwake/flat/texture.cpp
)

add_library(z_ww3d2 STATIC)
set_target_properties(z_ww3d2 PROPERTIES OUTPUT_NAME ww3d2)

target_sources(z_ww3d2 PRIVATE ${WW3D2_SRC})

target_include_directories(z_ww3d2 PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    ${CMAKE_SOURCE_DIR}/Coldwake
)

target_compile_definitions(z_ww3d2 PRIVATE
    $<$<BOOL:${IS_VS6_BUILD}>:WINVER=0x0500>
)

# GeneralsX @build fbraz 03/02/2026 Disable PCH on Linux (fighter19 pattern)
# PCH causes header ordering issues with CompatLib wrapper headers on Linux
# Windows builds keep PCH for performance (VC6/Win32 compatibility)
if(WIN32)
    target_precompile_headers(z_ww3d2 PRIVATE
        [["Precompiled/BasePrecomp.h"]] # Must be first
        [["WWLib/always.h"]]
        [["Utility/STLUtils.h"]]
        [["WWLib/win.h"]]
        [["WWLib/WWCommon.h"]]
        [["WWLib/wwstring.h"]]
        <windows.h>
    )
endif()

target_link_libraries(z_ww3d2 PRIVATE
    core_wwdebug
    corei_ww3d2
    z_wwcommon
    zi_always
    d3d8lib  # Provides d3d8.h headers (Windows SDK or DXVK)
)
