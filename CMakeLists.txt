cmake_minimum_required(VERSION 3.20)
project(aar-dosbox-x C CXX)

# Where the result runs:
#   host - the AAR host runner on a PC (Linux, or Windows with MSYS2 MinGW):
#          native code, real SDL 2 underneath, used for tests and daily work.
#   a32  - the ZZ9000 (ARMv7-A) with the AAR SDK toolchain.
#   a64  - AAR A64 platforms.                                  (not yet)
set(AAR_TARGET host CACHE STRING "host, a32 or a64")

find_package(Python3 REQUIRED COMPONENTS Interpreter)
enable_testing()

if(AAR_TARGET STREQUAL "host")
  # The host runner provides main(), the aar_* API and its tests. Only what
  # our targets link is built.
  # The runner's own tests are upstream's: not registered here, as their
  # programs are not built (EXCLUDE_FROM_ALL).
  set(_bt ${BUILD_TESTING})
  set(BUILD_TESTING OFF)
  add_subdirectory(upstream/aar/host-runner aar-host EXCLUDE_FROM_ALL)
  set(BUILD_TESTING ${_bt})
  function(aar_app name)
    cmake_parse_arguments(A "" "NOTE" "SOURCES" ${ARGN})
    aar_host_executable(${name} SOURCES ${A_SOURCES})  # AAR_NOTE is empty on a host
  endfunction()
  # The aar_* functions our libraries call come from the host runner.
  set(AAR_RUNTIME aar-host)
elseif(AAR_TARGET STREQUAL "a32" OR AAR_TARGET STREQUAL "a64")
  # An AAR image for the Amiga: configure with
  #   -DCMAKE_TOOLCHAIN_FILE=upstream/aar/cmake/aar-toolchain-${AAR_TARGET}.cmake
  # and AAR_SYSROOT_A32 / AAR_SYSROOT_A64 set to the PIC newlib sysroot.
  if(NOT AAR_PROFILE STREQUAL AAR_TARGET)
    message(FATAL_ERROR "AAR_TARGET=${AAR_TARGET} needs the aar-toolchain-${AAR_TARGET}.cmake toolchain file")
  endif()
  enable_language(ASM)
  include(${CMAKE_SOURCE_DIR}/upstream/aar/cmake/aar.cmake)
  # NOTE names the source file with the app's AAR_NOTE; tests share one.
  function(aar_app name)
    cmake_parse_arguments(A "" "NOTE" "SOURCES" ${ARGN})
    if(NOT A_NOTE)
      set(A_NOTE ${CMAKE_SOURCE_DIR}/platform/aar_note_test.c)
    endif()
    aar_add_executable(${name} SOURCES ${A_SOURCES} ${A_NOTE})
  endfunction()
  # aar_add_executable links the C library before the app's own static
  # libraries, so those libraries name it again after themselves.
  set(AAR_RUNTIME -Wl,--start-group stdc++ c gcc_eh gcc m -Wl,--end-group)
else()
  message(FATAL_ERROR "AAR_TARGET must be host, a32 or a64")
endif()

include(cmake/sdl-aar.cmake)

# Platform glue: AAR-specific pieces that DOSBox-X's patch hooks call.
add_library(aarpc STATIC platform/aar_codecache.c platform/aar_prof.c platform/posix/amigapath.c)
target_include_directories(aarpc PUBLIC ${CMAKE_SOURCE_DIR}/platform ${CMAKE_SOURCE_DIR}/upstream/aar/include)
if(NOT AAR_TARGET STREQUAL "host")
  # POSIX pieces the AAR C library lacks (<dirent.h>, <endian.h>): on the
  # Amiga only, as host builds have the real ones.
  # The SDK's own socket headers (libaar/posix) come with them.
  target_sources(aarpc PRIVATE platform/posix/dirent.c platform/posix/statvfs.c
                              platform/posix/clock.c platform/posix/unistd_aar.c
                              platform/posix/blockfs.c platform/posix/pathwrap.c
                              platform/posix/filecache.c
                              platform/posix/timezone.c)
  target_compile_definitions(aarpc PUBLIC AARPC_AMIGA_IMAGE=1)
  # "BLOCK:<name>" paths reach AAR block stores (platform/posix/blockfs.c):
  # the C library's system calls go through it first.
  # The calls that take a path get AmigaDOS paths (platform/posix/pathwrap.c).
  foreach(_sys _open _close _read _write _lseek _fstat _stat _isatty
               _unlink _rename rename _mkdir mkdir rmdir truncate ftruncate chmod utime utimes)
    target_link_options(aarpc INTERFACE "-Wl,--wrap=${_sys}")
  endforeach()
  target_include_directories(aarpc PUBLIC ${CMAKE_SOURCE_DIR}/platform/posix
                                          ${CMAKE_SOURCE_DIR}/upstream/aar/libaar/posix)
endif()
if(AAR_RUNTIME)
  target_link_libraries(aarpc PUBLIC ${AAR_RUNTIME})
  target_link_libraries(aarsdl PUBLIC ${AAR_RUNTIME})
endif()

add_subdirectory(tests)

option(AAR_BUILD_DOSBOX_X "Build DOSBox-X itself" ON)
if(AAR_BUILD_DOSBOX_X)
  include(cmake/dosbox-x.cmake)
endif()
