set(WW3D2_SRC
    aabtree.cpp
    aabtree.h
    aabtreebuilder.cpp
    aabtreebuilder.h
    agg_def.cpp
    agg_def.h
    #animobj.cpp
    #animobj.h
    #assetmgr.cpp
    #assetmgr.h
    assetstatus.cpp
    assetstatus.h
    boxrobj.cpp
    boxrobj.h
    #camera.cpp
    #camera.h
    #classid.h # unused
    colorspace.h
    coltest.cpp
    coltest.h
    coltype.h
    composite.cpp
    composite.h
    #dazzle.cpp
    #dazzle.h
    #ddsfile.cpp
    #ddsfile.h
    #decalmsh.cpp
    #decalmsh.h
    dx8fvf.cpp
    dx8fvf.h
    font3d.cpp
    font3d.h
    formconv.cpp
    formconv.h
    # GeneralsX @build fbraz 10/02/2026 BenderAI - FramGrab uses Windows-only VFW/AVI APIs (Phase 3 out-of-scope)
    #FramGrab.cpp
    #framgrab.h
    hanim.cpp
    hanim.h
    #hanimmgr.cpp
    #hanimmgr.h
    hcanim.cpp
    hcanim.h
    #hlod.cpp
    #hlod.h
    hmdldef.cpp
    hmdldef.h
    #hmorphanim.cpp
    #hmorphanim.h
    hrawanim.cpp
    hrawanim.h
    htree.cpp
    htree.h
    #htreemgr.cpp
    #htreemgr.h
    intersec.cpp
    intersec.h
    intersec.inl
    inttest.h
    light.cpp
    light.h
    #lightenvironment.cpp
    #lightenvironment.h
    line3d.cpp
    line3d.h
    #linegrp.cpp
    #linegrp.h
    mapper.cpp
    mapper.h
    matinfo.cpp
    matinfo.h
    #mesh.cpp # Coldwake/models/mesh.cpp instead
    mesh.h
    #meshbuild.cpp
    #meshbuild.h
    meshgeometry.cpp
    meshgeometry.h
    #meshmatdesc.cpp
    #meshmatdesc.h
    meshmdl.cpp
    meshmdl.h
    meshmdlio.cpp
    motchan.cpp
    motchan.h
    #nullrobj.cpp
    #nullrobj.h
    #part_buf.cpp
    #part_buf.h
    pivot.cpp
    pivot.h
    predlod.cpp
    predlod.h
    proto.cpp
    proto.h
    #render2d.cpp
    #render2d.h
    hostrender.cpp
    hostrender.h
    render2dsentence.cpp
    render2dsentence.h
    rendobj.cpp
    rendobj.h
    #rinfo.cpp
    #rinfo.h
    robjlist.h
    #scene.cpp
    #scene.h
    segline.cpp
    segline.h
    seglinerenderer.cpp
    seglinerenderer.h
    shader.cpp
    shader.h
    snappts.cpp
    snapPts.h
    surfaceclass.cpp
    surfaceclass.h
    #textdraw.cpp # unused
    texture.cpp
    texture.h
    texturefilter.cpp
    texturefilter.h
    vertmaterial.cpp
    vertmaterial.h
    w3d_file.h
    w3d_obsolete.h
    w3d_util.cpp
    w3d_util.h
    w3derr.h
    w3dexclusionlist.cpp
    w3dexclusionlist.h
    ww3d.cpp
    ww3d.h
    ww3dformat.cpp
    ww3dformat.h
)

if(WIN32)
    list(APPEND WW3D2_SRC
    )
endif()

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
