# mmdos-duo: the SDL2 program (mmdos-duo: platform/ on engine/) and the test rig (rig).
#   cmake -B build-cmake && cmake --build build-cmake
# Windows: SDL2 from vcpkg (cmake -DCMAKE_TOOLCHAIN_FILE=.../vcpkg.cmake) or the SDL2 development
# zip (-DSDL2_DIR=path/to/SDL2/cmake), or build with MSYS2 MinGW. Needs Python 3 for the generated
# tables of converted routines.
cmake_minimum_required(VERSION 3.16)
project(mmdos-duo C)
set(CMAKE_C_STANDARD 11)
# MSVC: the C runtime linked in, so the program needs no Visual C++ redistributable (only SDL2.dll)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
find_package(Python3 REQUIRED COMPONENTS Interpreter)

file(GLOB GAME_SRC CONFIGURE_DEPENDS game/mm1/*.c game/mm3/*.c game/shared/*.c)
list(FILTER GAME_SRC EXCLUDE REGEX "lifted\\.c$")
set(LIFTED ${CMAKE_CURRENT_SOURCE_DIR}/game/mm1/lifted.c ${CMAKE_CURRENT_SOURCE_DIR}/game/mm3/lifted.c)
add_custom_command(
  OUTPUT ${LIFTED}
  COMMAND ${Python3_EXECUTABLE} tools/gen_lifted.py mm1
  COMMAND ${Python3_EXECUTABLE} tools/gen_lifted.py mm3
  DEPENDS ${GAME_SRC} tools/gen_lifted.py game/mm1/costs.txt game/mm3/costs.txt
  WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
# the engine (no SDL): its machine (cpu, clock, image, dos, ports, display, files, lift), which the
# rig runs the games on too, with its 8086 interpreter and checker; the game modules, the scene,
# the context, sound and music
set(MACHINE engine/cpu.c engine/clock.c engine/image.c engine/exepack.c engine/dos.c engine/ports.c
    engine/display/display.c engine/files.c engine/osfile.c engine/lift.c)
file(GLOB ENGINE_SRC CONFIGURE_DEPENDS engine/*.c engine/display/*.c engine/audio/*.c)

if(MSVC)
  add_compile_options(/W3 /wd4244 /wd4267 /D_CRT_SECURE_NO_WARNINGS)
else()
  add_compile_options(-Wall)
endif()

add_executable(rig rig/main.c rig/cpu.c rig/verify.c ${MACHINE} ${GAME_SRC} ${LIFTED})
# the rig builds the @lift wrappers and the register calls (game/x86.h), which its verifier checks
target_compile_definitions(rig PRIVATE GAME_LIFT=1)
if(NOT WIN32)
  target_link_libraries(rig m)
endif()

find_package(SDL2 CONFIG)
if(NOT SDL2_FOUND)
  find_package(PkgConfig)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(SDL2 IMPORTED_TARGET sdl2)
  endif()
endif()
if(TARGET SDL2::SDL2 OR TARGET PkgConfig::SDL2)
  set(PLATFORM platform/main.c platform/render.c platform/gl_api.c platform/sound.c platform/menu.c)
  add_executable(mmdos-duo WIN32 ${PLATFORM} ${ENGINE_SRC} ${GAME_SRC} ${LIFTED})
  if(TARGET SDL2::SDL2)
    if(TARGET SDL2::SDL2main)
      target_link_libraries(mmdos-duo SDL2::SDL2main)
    endif()
    target_link_libraries(mmdos-duo SDL2::SDL2)
  else()
    target_link_libraries(mmdos-duo PkgConfig::SDL2)
  endif()
  if(NOT WIN32)
    # the game's own stack is a second thread here (engine/fiber.c; Windows uses fibers)
    set(THREADS_PREFER_PTHREAD_FLAG ON)
    find_package(Threads REQUIRED)
    target_link_libraries(mmdos-duo m Threads::Threads)
  endif()
  # portable by default: settings, saves and the log next to the program (platform/portable.txt);
  # Linux: a libSDL2-2.0.so.0 next to the program comes first (the packages carry the Steam
  # Runtime's), else the system's
  if(UNIX AND NOT APPLE AND NOT ANDROID)
    set_target_properties(mmdos-duo PROPERTIES BUILD_RPATH "\$ORIGIN" INSTALL_RPATH "\$ORIGIN")
  endif()
  # on Windows SDL2.dll goes there too, so the program starts from its folder
  add_custom_command(TARGET mmdos-duo POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/platform/portable.txt $<TARGET_FILE_DIR:mmdos-duo>)
  if(WIN32 AND TARGET SDL2::SDL2)
    get_target_property(SDL2_KIND SDL2::SDL2 TYPE)
    if(SDL2_KIND STREQUAL "SHARED_LIBRARY")
      add_custom_command(TARGET mmdos-duo POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:SDL2::SDL2> $<TARGET_FILE_DIR:mmdos-duo>)
    endif()
  endif()
else()
  message(WARNING "SDL2 not found: only the test rig is built")
endif()
