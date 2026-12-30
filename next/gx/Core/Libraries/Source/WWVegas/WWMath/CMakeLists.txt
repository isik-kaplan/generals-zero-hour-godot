set(WWMATH_SRC
    aabox.h
    aaplane.h
    castres.h
    colmath.cpp
    colmath.h
    colmathaabox.cpp
    colmathaabox.h
    colmathaabtri.cpp
    colmathfrustum.cpp
    colmathfrustum.h
    colmathinlines.h
    colmathline.cpp
    colmathline.h
    colmathobbobb.cpp
    colmathobbtri.cpp
    colmathplane.cpp
    colmathplane.h
    curve.cpp
    curve.h
    frustum.cpp
    frustum.h
    lineseg.cpp
    lineseg.h
    lookuptable.cpp
    lookuptable.h
    matrix3.cpp
    matrix3.h
    matrix3d.cpp
    matrix3d.h
    matrix4.cpp
    matrix4.h
    #normalcone.h
    obbox.h
    plane.h
    quat.cpp
    quat.h
    rect.h
    sphere.h
    tri.cpp
    tri.h
    vector2.h
    vector2i.h
    vector3.h
    Vector3i.h
    vector4.h
    wwmath.cpp
    wwmath.h
)

add_library(core_wwmath STATIC)
set_target_properties(core_wwmath PROPERTIES OUTPUT_NAME wwmath)

target_sources(core_wwmath PRIVATE ${WWMATH_SRC})

target_link_libraries(core_wwmath PRIVATE
    core_wwcommon
    corei_always
)

target_link_libraries(core_wwmath PUBLIC
    gamemath
)

target_link_libraries(core_wwmath PUBLIC
    gamemath
)

# @todo Test its impact and see what to do with the legacy functions.
#add_compile_definitions(core_wwmath PUBLIC ALLOW_TEMPORARIES) # Enables legacy math with "temporaries"
