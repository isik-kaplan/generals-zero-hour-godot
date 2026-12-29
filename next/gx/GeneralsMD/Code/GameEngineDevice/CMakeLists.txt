set(GAMEENGINEDEVICE_SRC
    Source/HostEngine.cpp
    Include/W3DDevice/GameClient/W3DAssetManager.h
    Include/W3DDevice/GameClient/W3DBridgeBuffer.h
    Include/W3DDevice/GameClient/W3DDynamicLight.h
    Include/W3DDevice/GameClient/W3DFileSystem.h
    Include/W3DDevice/GameClient/W3DGameClient.h
    Include/W3DDevice/GameClient/W3DInGameUI.h
    Include/W3DDevice/GameClient/W3DScene.h
    Include/W3DDevice/GameLogic/W3DGameLogic.h
    Include/W3DDevice/GameLogic/W3DGhostObject.h
    Include/W3DDevice/GameLogic/W3DTerrainLogic.h
    Source/W3DDevice/GameClient/W3DAssetManager.cpp
    Source/W3DDevice/GameClient/W3DBridgeBuffer.cpp
    Source/W3DDevice/GameClient/W3DDynamicLight.cpp
    Source/W3DDevice/GameClient/W3DFileSystem.cpp
    Source/W3DDevice/GameClient/W3DGameClient.cpp
    Source/W3DDevice/GameClient/W3DInGameUI.cpp
    Source/W3DDevice/GameClient/W3DScene.cpp
    Source/W3DDevice/GameLogic/W3DGameLogic.cpp
    Source/W3DDevice/GameLogic/W3DGhostObject.cpp
    Source/W3DDevice/GameLogic/W3DTerrainLogic.cpp
)

add_library(z_gameenginedevice STATIC)

target_sources(z_gameenginedevice PRIVATE ${GAMEENGINEDEVICE_SRC})

target_include_directories(z_gameenginedevice PUBLIC
    Include
)

target_precompile_headers(z_gameenginedevice PRIVATE
    [["Precompiled/BasePrecomp.h"]] # Must be first
    [["Common/STLTypedefs.h"]]
    [["Common/SubsystemInterface.h"]]
    [["WWLib/INI.h"]]
    [["WWLib/WWCommon.h"]]
    [["PchCompat.h"]] # TheSuperHackers @build 08/02/2026 Platform-safe windows.h wrapper
)

target_link_libraries(z_gameenginedevice PRIVATE
    corei_gameenginedevice_private
    zi_always
    zi_main
)

target_link_libraries(z_gameenginedevice PUBLIC
    corei_gameenginedevice_public
    z_gameengine
)

# Audio driver linking (OpenAL / MiniAudio) is now provided by corei_audio_driver_public via corei_gameenginedevice_public.


