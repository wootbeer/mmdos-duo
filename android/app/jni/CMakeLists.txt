# The game as libmain.so, with SDL2 built from source (app/jni/SDL, see ../../fetch-sdl.sh).
cmake_minimum_required(VERSION 3.16)
project(mmdos-duo-android C)
set(ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../..)
add_subdirectory(SDL)
file(GLOB GAME_SRC ${ROOT}/game/mm1/*.c ${ROOT}/game/mm3/*.c ${ROOT}/game/shared/*.c)
file(GLOB ENGINE_SRC ${ROOT}/engine/*.c ${ROOT}/engine/display/*.c ${ROOT}/engine/audio/*.c)
# the touch controls: descore's touch module (GPLv3, see ../../README.md), drawn by TouchControlsView.java
add_library(main SHARED ${ROOT}/platform/main.c ${ROOT}/platform/render.c ${ROOT}/platform/gl_api.c ${ROOT}/platform/sound.c ${ROOT}/platform/menu.c
            ${ROOT}/platform/android_touch.c ${CMAKE_CURRENT_SOURCE_DIR}/descore/descore_touch.c ${ENGINE_SRC} ${GAME_SRC})
file(STRINGS ${ROOT}/VERSION MMDOS_VERSION LIMIT_COUNT 1)
target_compile_definitions(main PRIVATE DESCORE_TOUCH_NO_GL MMDOS_VERSION="${MMDOS_VERSION}")
target_compile_options(main PRIVATE -O2 -w)
target_link_libraries(main SDL2 SDL2main GLESv2 m)
