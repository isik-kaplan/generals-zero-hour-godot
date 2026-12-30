# The engine as a Godot extension, the headless match player and the relay.
# The networking core, its sockets and the replay files, also apart from the engine's headers.
set(ZHE_NET_DIR "${CMAKE_SOURCE_DIR}/../net")
set(ZHE_TICKET ${ZHE_NET_DIR}/ticket.cpp ${ZHE_NET_DIR}/monocypher/monocypher.c ${ZHE_NET_DIR}/monocypher/monocypher-ed25519.c)
add_library(zhe_net OBJECT zhe_link.cpp zhe_replay.cpp zhe_view.cpp ${ZHE_NET_DIR}/lockstep.cpp ${ZHE_NET_DIR}/match_host.cpp ${ZHE_NET_DIR}/room.cpp ${ZHE_TICKET})
target_include_directories(zhe_net PRIVATE ${ZHE_NET_DIR})
target_link_libraries(zhe_net PRIVATE core_compression) # for zlib, whose names clash with the engine's headers
set_target_properties(zhe_net PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_features(zhe_net PRIVATE cxx_std_17)

add_executable(relay ${ZHE_NET_DIR}/relay.cpp ${ZHE_NET_DIR}/lockstep.cpp)
add_executable(server ${ZHE_NET_DIR}/server.cpp ${ZHE_NET_DIR}/room.cpp ${ZHE_NET_DIR}/match_host.cpp ${ZHE_NET_DIR}/lockstep.cpp ${ZHE_TICKET})
add_executable(test_lockstep ${ZHE_NET_DIR}/test_lockstep.cpp ${ZHE_NET_DIR}/lockstep.cpp)
set_target_properties(relay server test_lockstep PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_features(relay PRIVATE cxx_std_17)
target_compile_features(server PRIVATE cxx_std_17)
target_compile_features(test_lockstep PRIVATE cxx_std_17)

# Replays name the program's version, which stands in version.cpp only.
set(ZHE_VERSION_FILE "${CMAKE_SOURCE_DIR}/Core/GameEngine/Source/Common/version.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ZHE_VERSION_FILE}")
file(STRINGS "${ZHE_VERSION_FILE}" ZHE_VERSION REGEX "define COLDWAKE_VERSION")
string(REGEX REPLACE ".*\"([0-9.]+)\".*" "\\1" ZHE_VERSION "${ZHE_VERSION}")
set_source_files_properties(zhe_stats.cpp PROPERTIES COMPILE_DEFINITIONS "ZHE_VERSION=\"${ZHE_VERSION}\"")

function(zhe_link_engine target)
    target_include_directories(${target} PRIVATE
        ${ZHE_NET_DIR}
        ${CMAKE_SOURCE_DIR}/GeneralsMD/Code/GameEngine/Include/Precompiled
        ${CMAKE_SOURCE_DIR}/Core/GameEngine/Include/Precompiled)
    if(WIN32)
        target_link_libraries(${target} PRIVATE comctl32 dxguid imm32 winmm ws2_32)
    endif()
    target_link_libraries(${target} PRIVATE d3dx8 z_gameengine z_gameenginedevice zi_always)
    if(MSVC)
        target_link_options(${target} PRIVATE "/NODEFAULTLIB:libci.lib")
    endif()
endfunction()

# Plays a real match without a window or Godot, for testing.
add_executable(match_test match_test.cpp zhe_api.cpp zhe_app.cpp zhe_lab.cpp zhe_checks.cpp zhe_looks.cpp zhe_effects.cpp zhe_network.cpp zhe_orders.cpp zhe_stats.cpp zhe_viewgame.cpp $<TARGET_OBJECTS:zhe_net>)
zhe_link_engine(match_test)
add_executable(app_test app_test.cpp zhe_api.cpp zhe_app.cpp zhe_lab.cpp zhe_checks.cpp zhe_looks.cpp zhe_effects.cpp zhe_network.cpp zhe_orders.cpp zhe_stats.cpp zhe_viewgame.cpp $<TARGET_OBJECTS:zhe_net>)
zhe_link_engine(app_test)
# The files without a game. Only on request: cmake --build <folder> --target files_test, then files_test <empty folder>
add_executable(files_test EXCLUDE_FROM_ALL ${CMAKE_SOURCE_DIR}/Coldwake/files/files_test.cpp zhe_api.cpp zhe_app.cpp zhe_lab.cpp zhe_checks.cpp zhe_looks.cpp zhe_effects.cpp zhe_network.cpp zhe_orders.cpp zhe_stats.cpp zhe_viewgame.cpp $<TARGET_OBJECTS:zhe_net>)
zhe_link_engine(files_test)
target_include_directories(files_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/Coldwake)

# The extension. Only its entry point is exported, so nothing in here can clash with Godot.
set(GODOTCPP_DIR "${CMAKE_SOURCE_DIR}/../godot-cpp" CACHE PATH "godot-cpp, already built in its build folder")
file(GLOB GODOTCPP_LIB "${GODOTCPP_DIR}/build/bin/libgodot-cpp*")

if(NOT GODOTCPP_LIB)
    message(STATUS "godot-cpp is not built, skipping the Godot extension")
    return()
endif()

# Compiled on its own, because the engine's headers define macros that break Godot's.
add_library(zhe_binding OBJECT zhe_godot.cpp)
target_include_directories(zhe_binding PRIVATE "${GODOTCPP_DIR}/include" "${GODOTCPP_DIR}/build/gen/include" "${GODOTCPP_DIR}/gdextension")
target_compile_definitions(zhe_binding PRIVATE THREADS_ENABLED)
set_target_properties(zhe_binding PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
target_compile_features(zhe_binding PRIVATE cxx_std_17)

add_library(zhe_godot SHARED zhe_api.cpp zhe_app.cpp zhe_lab.cpp zhe_checks.cpp zhe_looks.cpp zhe_effects.cpp zhe_network.cpp zhe_orders.cpp zhe_stats.cpp zhe_viewgame.cpp $<TARGET_OBJECTS:zhe_net> $<TARGET_OBJECTS:zhe_binding>)
zhe_link_engine(zhe_godot)
target_link_libraries(zhe_godot PRIVATE ${GODOTCPP_LIB})
if(MSVC)
    target_compile_definitions(zhe_binding PRIVATE WINDOWS_ENABLED TYPED_METHOD_BIND NOMINMAX)
endif()
if(APPLE)
    target_compile_definitions(zhe_binding PRIVATE MACOS_ENABLED UNIX_ENABLED)
    target_link_options(zhe_godot PRIVATE "-Wl,-exported_symbols_list,${CMAKE_CURRENT_SOURCE_DIR}/exports-mac.txt")
endif()
if(UNIX AND NOT APPLE)
    target_compile_definitions(zhe_binding PRIVATE LINUX_ENABLED UNIX_ENABLED)
    target_link_options(zhe_godot PRIVATE "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports-linux.map")
endif()
