add_subdirectory(Precompiled)

add_library(depsi_always INTERFACE)
target_link_libraries(depsi_always INTERFACE
    deps_precompiled # Gives force included headers. Link early.
    deps_config
)

add_subdirectory(Utility)
add_subdirectory(ICU)

if (WIN32)
    add_subdirectory(DbgHelp)
else()
    add_library(deps_dbghelp INTERFACE)
    target_include_directories(deps_dbghelp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/DbgHelp)
    target_sources(deps_dbghelp INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/DbgHelp/DbgHelpGuard.cpp)
endif()
