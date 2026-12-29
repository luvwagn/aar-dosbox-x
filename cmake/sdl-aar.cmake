# SDL 2 for AAR: upstream SDL sources plus the drivers in sdl-aar/.
#
# Upstream files are compiled where they are; nothing is copied or patched.
# sdl-aar/include comes first on the include path, so its SDL_config.h
# replaces SDL's. Source lists are globbed, so new upstream files in these
# directories are picked up without editing this file.

set(SDL_ROOT ${CMAKE_SOURCE_DIR}/upstream/SDL)
set(SDL_AAR_ROOT ${CMAKE_SOURCE_DIR}/sdl-aar)

# Every public SDL function is renamed to AARSDL_* (see tools/gen_sdl_rename.py).
set(AARSDL_RENAME_H ${CMAKE_BINARY_DIR}/generated/aarsdl_rename.h)
add_custom_command(
  OUTPUT ${AARSDL_RENAME_H}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/gen_sdl_rename.py ${SDL_ROOT} ${AARSDL_RENAME_H}
  DEPENDS ${SDL_ROOT}/src/dynapi/SDL_dynapi_procs.h ${CMAKE_SOURCE_DIR}/tools/gen_sdl_rename.py
  COMMENT "Generating the SDL rename header")
add_custom_target(aarsdl_rename DEPENDS ${AARSDL_RENAME_H})

set(_sdl_dirs
  src src/atomic src/audio src/cpuinfo src/dynapi src/events src/file
  src/filesystem/dummy src/joystick src/joystick/dummy src/locale src/locale/dummy src/misc
  src/misc/dummy src/stdlib src/thread src/thread/generic src/timer
  src/video src/video/yuv2rgb src/haptic src/sensor src/power src/render)
set(_sdl_sources)
foreach(d ${_sdl_dirs})
  file(GLOB _c CONFIGURE_DEPENDS ${SDL_ROOT}/${d}/*.c)
  list(APPEND _sdl_sources ${_c})
endforeach()
# Not used on AAR: X11 key tables.
list(FILTER _sdl_sources EXCLUDE REGEX "/events/imKStoUCS\\.c$")
# Replaced by sdl-aar: threaded timers cannot start without threads.
list(FILTER _sdl_sources EXCLUDE REGEX "/timer/SDL_timer\\.c$")
# Replaced by sdl-aar: SDL keeps a private environment on every platform.
list(FILTER _sdl_sources EXCLUDE REGEX "/stdlib/SDL_getenv\\.c$")

file(GLOB_RECURSE _aar_sources CONFIGURE_DEPENDS ${SDL_AAR_ROOT}/src/*.c)

add_library(aarsdl STATIC ${_sdl_sources} ${_aar_sources})
add_dependencies(aarsdl aarsdl_rename)
target_include_directories(aarsdl BEFORE
  PUBLIC ${SDL_AAR_ROOT}/include ${SDL_ROOT}/include ${CMAKE_SOURCE_DIR}/upstream/aar/include
  PRIVATE ${SDL_ROOT}/src ${SDL_AAR_ROOT}/src/video/aar)
# C and C++ only: the AAR SDK compiles its crt0.S into every app.
target_compile_options(aarsdl PUBLIC "$<$<COMPILE_LANGUAGE:C,CXX>:--include=${AARSDL_RENAME_H}>")
# SDL reads its dynamic-API switch before SDL_config.h, so it is set here as
# well: claiming the dynamic API needs dlopen, which AAR lacks, turns it off.
target_compile_definitions(aarsdl PRIVATE USING_GENERATED_CONFIG_H DYNAPI_NEEDS_DLOPEN=1)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
  # Upstream SDL is not ours to clean up; keep its warnings out of our logs.
  target_compile_options(aarsdl PRIVATE -w)
endif()
