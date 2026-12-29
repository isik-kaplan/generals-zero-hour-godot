set(WWLIB_SRC
    always.h
    argv.cpp
    argv.h
    b64pipe.cpp
    b64pipe.h
    b64straw.cpp
    b64straw.h
    base64.cpp
    base64.h
    bittype.h
    BSEARCH.h
    buff.cpp
    BUFF.h
    bufffile.cpp
    bufffile.h
    chunkio.cpp
    chunkio.h
    cpudetect.cpp
    cpudetect.h
    crc.cpp
    CRC.h
    cstraw.cpp
    cstraw.h
    FastAllocator.cpp
    FastAllocator.h
    ffactory.cpp
    ffactory.h
    hash.cpp
    hash.h
    hashcalc.h
    hashtemplate.h
    INDEX.h
    ini.cpp
    INI.h
    inisup.h
    iostruct.h
    jshell.cpp
    LISTNODE.h
    mempool.h
    mmsys.h
    mpsc_intrusive_queue.h
    multilist.cpp
    multilist.h
    mutex.cpp
    mutex.h
    nstrdup.cpp
    nstrdup.h
    pipe.cpp
    PIPE.h
    Point.h
    ramfile.cpp
    RAMFILE.h
    random.cpp
    RANDOM.h
    rawfile.cpp
    RAWFILE.h
    readline.cpp
    readline.h
    realcrc.cpp
    realcrc.h
    ref_ptr.h
    refcount.cpp
    refcount.h
    sharebuf.h
    simplevec.h
    SLIST.h
    slnode.cpp
    SLNODE.h
    stimer.cpp
    stimer.h
    straw.cpp
    STRAW.h
    strtok_r.cpp
    strtok_r.h
    systimer.cpp
    systimer.h
    TARGA.cpp
    TARGA.h
    textfile.cpp
    textfile.h
    trect.h
    trim.cpp
    trim.h
    uarray.h
    vector.cpp
    Vector.h
    widestring.cpp
    widestring.h
    win.h
    WWCommon.h
    WWDefines.h
    wwfile.cpp
    WWFILE.h
    wwstring.cpp
    wwstring.h
    xpipe.cpp
    XPIPE.h
    xstraw.cpp
    XSTRAW.h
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
