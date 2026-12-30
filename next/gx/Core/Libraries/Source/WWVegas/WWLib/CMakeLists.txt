set(WWLIB_SRC
    always.h
    bittype.h
    chunkio.cpp
    chunkio.h
    cpudetect.h
    ffactory.cpp
    ffactory.h
    iostruct.h
    jshell.cpp
    LISTNODE.h
    mempool.h
    mpsc_intrusive_queue.h
    multilist.cpp
    multilist.h
    mutex.cpp
    mutex.h
    nstrdup.cpp
    nstrdup.h
    random.cpp
    RANDOM.h
    ref_ptr.h
    refcount.h
    simplevec.h
    strtok_r.cpp
    strtok_r.h
    TARGA.h
    trim.cpp
    trim.h
    vector.cpp
    Vector.h
    widestring.cpp
    widestring.h
    win.h
    WWCommon.h
    WWDefines.h
    WWFILE.h
    wwstring.cpp
    wwstring.h
)

list(APPEND WWLIB_SRC
    registryini.cpp
    registryini.h
)

add_library(core_wwlib STATIC)
set_target_properties(core_wwlib PROPERTIES OUTPUT_NAME wwlib)

target_sources(core_wwlib PRIVATE ${WWLIB_SRC})

target_precompile_headers(core_wwlib PRIVATE
    [["Precompiled/BasePrecomp.h"]] # Must be first
    [["WWLib/always.h"]]
    [["Utility/STLUtils.h"]]
    [["WWLib/win.h"]]
    [["WWLib/WWCommon.h"]]
    [["WWLib/wwstring.h"]]
    [["WWLib/PchCompat.h"]] # TheSuperHackers @build 08/02/2026 Platform-safe windows.h wrapper
)

target_link_libraries(core_wwlib PRIVATE
    core_wwcommon
    corei_always
)
