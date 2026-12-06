# The game as libmain.so, with SDL2 built from source (app/jni/SDL, see ../../fetch-sdl.sh).
cmake_minimum_required(VERSION 3.16)
project(mmdos-duo-android C)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
add_subdirectory(SDL)
file(GLOB GAME_SRC ${ROOT}/game/mm1/*.c ${ROOT}/game/mm3/*.c ${ROOT}/game/shared/*.c)
add_library(main SHARED ${ROOT}/client/main.c ${ROOT}/client/render.c ${ROOT}/client/gl_api.c ${ROOT}/client/sound.c ${ROOT}/client/menu.c ${ROOT}/rig/machine.c ${ROOT}/rig/nocpu.c ${ROOT}/rig/exepack.c ${ROOT}/rig/pc.c ${ROOT}/rig/lift.c ${GAME_SRC})
target_compile_options(main PRIVATE -O2 -w)
target_link_libraries(main SDL2 SDL2main GLESv2 m)
