# Dynasty Warriors 3 (original Xbox), statically recompiled

cmake_minimum_required(VERSION 3.25)
project(game LANGUAGES C CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# the SDK: sdk/ here, two folders up inside the SDK's templates, a checkout beside this repository, else downloaded
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/sdk/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/sdk)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../../cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../..)
elseif(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/../XboxXBE-Recomp/cmake/XbeRecomp.cmake)
    set(SDK ${CMAKE_CURRENT_SOURCE_DIR}/../XboxXBE-Recomp)
else()
    include(FetchContent)
    FetchContent_Declare(xbe_sdk GIT_REPOSITORY https://github.com/TGP482/XboxXBE-Recomp.git GIT_TAG main)
    FetchContent_MakeAvailable(xbe_sdk)
    set(SDK ${xbe_sdk_SOURCE_DIR})
endif()
include(${SDK}/cmake/XbeRecomp.cmake)

file(GLOB XBE_HOST_SOURCES CONFIGURE_DEPENDS src/*/*.cpp)
list(FILTER XBE_HOST_SOURCES EXCLUDE REGEX "/src/game/")

# partitions as xbe_symbols wrote them into config/game.toml
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS config/game.toml)
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/config/game.toml)
    file(STRINGS config/game.toml GAME_PARTITIONS REGEX "^partitions *=")
    string(REGEX MATCH "[0-9]+" GAME_PARTITIONS "${GAME_PARTITIONS}")
endif()
# no config yet: build.bat writes it with xbe_symbols, the change reconfigures
if(NOT GAME_PARTITIONS)
    set(GAME_PARTITIONS 8)
endif()

# target name = GAME_EXE in build.bat, xbe = GAME_XBE
add_xbe_image(DW3 default.xbe game.toml ${GAME_PARTITIONS} game)

# Lua 5.4.8 (third_party/lua, MIT; the interpreter, luac and the io, os, package and debug libraries left out) for the
# players' code mods (src/game/code_mods.cpp). As C++, so an error in a script unwinds as an exception
file(GLOB LUA_SOURCES CONFIGURE_DEPENDS third_party/lua/*.c)
set_source_files_properties(${LUA_SOURCES} PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-w")
target_sources(DW3 PRIVATE ${LUA_SOURCES})
set_source_files_properties(src/game/code_mods.cpp PROPERTIES INCLUDE_DIRECTORIES "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua")

# exe icon
target_sources(DW3 PRIVATE res/dw3.rc)

# Fixed function fog distance per view unit: DW3 scales its fog distances by 1/65535 (0xE7FDD); see sdk d3d12.cpp kFixedFogScale
target_compile_definitions(DW3 PRIVATE XBE_FIXED_FOG_SCALE=1.52590219e-05f)

# Grow model triangles 0.25 console pixel so batches overlap: characters far from the world origin otherwise show
# dotted cracks between batches when upscaled; see sdk d3d12.cpp kSealSeams
target_compile_definitions(DW3 PRIVATE XBE_SEAL_SEAMS=0.25f)
