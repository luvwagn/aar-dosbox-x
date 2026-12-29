# DOSBox-X for AAR.
#
# 1. upstream/dosbox-x is the `aar-main-ai` branch of the fork
#    github.com/luvwagn/dosbox-x: DOSBox-X plus our changes, one commit each
#    (hooks behind C_AAR, build fixes, and optimisations meant for upstream).
# 2. tools/automake_sources.py turns its Makefile.am files into one
#    CMake OBJECT library per directory, so upstream's own source lists
#    drive this build.
# 3. Everything compiles against sdl-aar and platform/dosbox-x/config.h, and
#    links into an AAR app whose aar_main calls DOSBox-X's main.

if(NOT DOSBOX_X_ROOT)
  set(DOSBOX_X_ROOT ${CMAKE_SOURCE_DIR}/upstream/dosbox-x)   # -DDOSBOX_X_ROOT=...: another checkout (an older one, to compare)
endif()
if(NOT EXISTS ${DOSBOX_X_ROOT}/src/dosbox.cpp)
  message(FATAL_ERROR "upstream/dosbox-x is empty: run git submodule update --init")
endif()

set(_gen ${CMAKE_BINARY_DIR}/generated/dosbox-x-sources.cmake)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/generated)  # a fresh build directory
execute_process(
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/automake_sources.py ${DOSBOX_X_ROOT} ${_gen}
  RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
  message(FATAL_ERROR "Reading DOSBox-X's Makefile.am files failed")
endif()
include(${_gen})

# Built-in Z: drive programs of 32 KiB and more (4DOS, MPXPLAY, DOS4GW...,
# 3.8 MB) live in a "builtin" directory beside the executable instead of
# inside it (the fork's vfile commits, tools/builtin_blobs.py): an AAR image is limited to
# 16 MB. On by default for every target, so host tests cover it; copy
# build/<dir>/builtin next to the executable when you move it.
option(AAR_BUILTINS_ON_DISK "Keep large built-in Z: programs in builtin/ beside the executable" ON)
if(AAR_BUILTINS_ON_DISK)
  set(_blobs_cpp ${CMAKE_BINARY_DIR}/generated/builtin_blobs.cpp)
  set(_blobs_txt ${CMAKE_BINARY_DIR}/generated/builtin_blobs.txt)
  execute_process(
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/builtin_blobs.py
            ${DOSBOX_X_ROOT} 32768 ${CMAKE_BINARY_DIR} ${_blobs_cpp} ${_blobs_txt}
    RESULT_VARIABLE _rc OUTPUT_VARIABLE _out)
  if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "tools/builtin_blobs.py failed")
  endif()
  message(STATUS "${_out}")
  file(STRINGS ${_blobs_txt} _moved)
  foreach(_src ${_moved})
    set_source_files_properties(${DOSBOX_X_ROOT}/src/builtin/${_src} PROPERTIES HEADER_FILE_ONLY ON)
  endforeach()
  target_sources(dbx_builtin PRIVATE ${_blobs_cpp})
endif()

# FluidSynth: DOSBox-X's Windows MIDI code calls it unconditionally, so the
# Windows host build links it; elsewhere it is left out.
if(NOT WIN32)
  set_target_properties(dbx_libs_fluidsynth PROPERTIES EXCLUDE_FROM_ALL ON)
  list(REMOVE_ITEM DOSBOX_X_OBJECT_LIBS dbx_libs_fluidsynth)
endif()

foreach(lib ${DOSBOX_X_OBJECT_LIBS})
  target_include_directories(${lib} BEFORE PRIVATE
    ${CMAKE_SOURCE_DIR}/platform/dosbox-x   # our config.h
    ${CMAKE_SOURCE_DIR}/platform
    ${DOSBOX_X_ROOT}/include
    ${DOSBOX_X_ROOT}/vs/zlib)                # the bundled zlib, not the host's
  # C_AAR is in config.h too; on the command line it also reaches the
  # headers some files include before config.h (the no-thread guards).
  target_compile_definitions(${lib} PRIVATE HAVE_CONFIG_H C_AAR=1 "RESDIR=\"/resources\"")
  # sdl-aar's include path, rename header and the AAR headers; aarpc adds
  # platform/posix on the Amiga
  target_link_libraries(${lib} PRIVATE aarsdl aarpc)
  if(NOT AAR_TARGET STREQUAL "host")
    target_compile_definitions(${lib} PRIVATE DOSBOX_AAR_IMAGE=1)
    target_compile_options(${lib} PRIVATE
      "$<$<COMPILE_LANGUAGE:C,CXX>:--include=${CMAKE_SOURCE_DIR}/platform/dosbox-x/aar_image.h>"
      # int32_t is long on arm-none-eabi, int everywhere DOSBox-X is usually
      # built. Same size and representation, but C++ (and C from GCC 14)
      # refuses int* where int32_t* is wanted; -fpermissive lets those
      # pointer conversions through as warnings rather than patching dozens
      # of upstream lines.
      "$<$<COMPILE_LANGUAGE:C,CXX>:-fpermissive>")
  endif()
  set_target_properties(${lib} PROPERTIES CXX_STANDARD 14 CXX_EXTENSIONS ON
                                          C_STANDARD 11 C_EXTENSIONS ON)
  target_compile_options(${lib} PRIVATE -w)  # upstream's warnings are upstream's
endforeach()

# Amiga images are compiled for size (-Os), except the code that runs for
# every emulated instruction, memory access, frame or sample: the CPU and FPU
# cores, memory and paging, VGA, rendering and the common sound devices. That
# saves about 1.8 MB of the 16 MB the image may have.
option(AAR_SIZE_OPT "Compile all but DOSBox-X's hot paths with -Os (Amiga images)" ON)
if(AAR_SIZE_OPT AND NOT AAR_TARGET STREQUAL "host")
  foreach(lib ${DOSBOX_X_OBJECT_LIBS})
    if(NOT lib MATCHES "^dbx_(cpu|fpu)$")
      target_compile_options(${lib} PRIVATE -Os)  # after the profile's -O2, so it wins
    endif()
  endforeach()
  file(GLOB _hot
    ${DOSBOX_X_ROOT}/src/hardware/vga*.cpp
    ${DOSBOX_X_ROOT}/src/hardware/memory.cpp
    ${DOSBOX_X_ROOT}/src/hardware/mixer.cpp
    ${DOSBOX_X_ROOT}/src/hardware/pic.cpp
    ${DOSBOX_X_ROOT}/src/hardware/timer.cpp
    ${DOSBOX_X_ROOT}/src/hardware/sblaster.cpp
    ${DOSBOX_X_ROOT}/src/hardware/adlib.cpp
    ${DOSBOX_X_ROOT}/src/hardware/dbopl.cpp
    ${DOSBOX_X_ROOT}/src/hardware/nukedopl.cpp
    ${DOSBOX_X_ROOT}/src/hardware/gus.cpp
    ${DOSBOX_X_ROOT}/src/gui/render*.cpp
    ${DOSBOX_X_ROOT}/src/ints/int10_char.cpp
    ${DOSBOX_X_ROOT}/src/ints/int10_put_pixel.cpp)
  set_source_files_properties(${_hot} PROPERTIES COMPILE_OPTIONS -O2)
endif()

# Amiga images are position independent: without hidden visibility every
# global is reached through the GOT (an extra load per access), also from the
# C helpers the recompiler calls for each emulated instruction. Nothing is
# exported from the image but its entry point, which keeps its own attribute.
option(AAR_HIDDEN_VISIBILITY "Compile DOSBox-X with -fvisibility=hidden (Amiga images)" ON)
option(AAR_HIDDEN_DECLS "Also hide the globals a file only declares (pc-relative instead of GOT access)" ON)
if(AAR_HIDDEN_VISIBILITY AND NOT AAR_TARGET STREQUAL "host")
  foreach(lib ${DOSBOX_X_OBJECT_LIBS})
    target_compile_options(${lib} PRIVATE -fvisibility=hidden)
    if(AAR_HIDDEN_DECLS)
      target_compile_definitions(${lib} PRIVATE DOSBOX_AAR_HIDDEN_DECLS=1)
    endif()
  endforeach()
endif()

# DOSBox-X's main() becomes dosbox_x_main(); platform/aar_main.cpp is the
# AAR entry point and calls it.
set_source_files_properties(${DOSBOX_X_ROOT}/src/gui/sdlmain.cpp
  PROPERTIES COMPILE_DEFINITIONS "main=dosbox_x_main")

# zlib, from the copy bundled with DOSBox-X (zip mounts, save states).
set(_zlib adler32 compress crc32 deflate gzclose gzlib gzread gzwrite infback
          inffast inflate inftrees trees uncompr zutil)
list(TRANSFORM _zlib PREPEND ${DOSBOX_X_ROOT}/vs/zlib/)
list(TRANSFORM _zlib APPEND .c)
add_library(dbx_zlib STATIC ${_zlib})
target_compile_options(dbx_zlib PRIVATE -w)
if(NOT WIN32)
  target_compile_definitions(dbx_zlib PRIVATE Z_HAVE_UNISTD_H)  # read, write, lseek
endif()

# libpng, the reading half, from the copy bundled with DOSBox-X: the startup
# logo is a PNG (built in, or the user's own: "logo" in [dosbox]).
set(_png png pngerror pngget pngmem pngpread pngread pngrio pngrtran pngrutil pngset pngtrans)
if(AAR_TARGET STREQUAL "host")
  # png.c and pngset.c name functions of the writing half; an Amiga image drops
  # the code that calls them, a host link needs them.
  list(APPEND _png pngwio pngwrite pngwtran pngwutil)
endif()
list(TRANSFORM _png PREPEND ${DOSBOX_X_ROOT}/vs/libpng/)
list(TRANSFORM _png APPEND .c)
add_library(dbx_png STATIC ${_png})
target_include_directories(dbx_png PUBLIC ${DOSBOX_X_ROOT}/vs/libpng PRIVATE ${DOSBOX_X_ROOT}/vs/zlib)
target_compile_definitions(dbx_png PRIVATE PNG_ARM_NEON_OPT=0)  # its NEON sources are not built
target_compile_options(dbx_png PRIVATE -w)
target_link_libraries(dbx_png PRIVATE dbx_zlib)
target_include_directories(dbx_ints BEFORE PRIVATE ${DOSBOX_X_ROOT}/vs/libpng)  # bios.cpp

# The network behind the NE2000 (aar-run's NET switch lets it out).
option(AAR_SLIRP "NE2000 through libslirp" ON)
if(WIN32)
  set(AAR_SLIRP OFF)
endif()
if(AAR_SLIRP)
  include(${CMAKE_SOURCE_DIR}/cmake/slirp.cmake)
  target_link_libraries(dbx_misc PRIVATE dbx_slirp)
  foreach(lib ${DOSBOX_X_OBJECT_LIBS})
    target_compile_definitions(${lib} PRIVATE C_SLIRP=1)
  endforeach()
endif()

# Glue for features this build leaves out (platform/dosbox-x).
add_library(dbx_aar_glue OBJECT ${CMAKE_SOURCE_DIR}/platform/dosbox-x/serial_none.cpp)
target_include_directories(dbx_aar_glue PRIVATE ${DOSBOX_X_ROOT}/src/hardware/serialport)
if(NOT AAR_TARGET STREQUAL "host")
  # Amiga stand-ins: file dialogs report "cancelled", and PhysicsFS (archive
  # mounts) gets an AAR platform layer. The fork's "platform branches for Amiga images" commit selects them.
  target_sources(dbx_aar_glue PRIVATE
    ${CMAKE_SOURCE_DIR}/platform/dosbox-x/tinyfd_aar.c
    ${CMAKE_SOURCE_DIR}/platform/dosbox-x/physfs_platform_aar.c)
  target_include_directories(dbx_aar_glue PRIVATE
    ${DOSBOX_X_ROOT}/src/libs/tinyfiledialogs ${DOSBOX_X_ROOT}/src/libs/physfs)
  target_compile_definitions(dbx_aar_glue PRIVATE DOSBOX_AAR_IMAGE=1 C_AAR=1)
  target_link_libraries(dbx_aar_glue PRIVATE aarpc)
endif()
list(APPEND DOSBOX_X_OBJECT_LIBS dbx_aar_glue)

# Cross-compiling for Windows from Linux: DOSBox-X includes some Windows SDK
# headers with capitals (Shellapi.h) that MinGW ships in lower case. Windows
# itself does not care; on Linux, give the compiler both spellings.
if(WIN32 AND CMAKE_CROSSCOMPILING)
  set(_alias_dir ${CMAKE_BINARY_DIR}/generated/win-header-case)
  file(MAKE_DIRECTORY ${_alias_dir})
  foreach(h Shellapi Shlwapi Commdlg ShlObj Shlobj Winsock2)
    string(TOLOWER ${h} _lower)
    file(WRITE ${_alias_dir}/${h}.h "#include <${_lower}.h>\n")
  endforeach()
  foreach(lib ${DOSBOX_X_OBJECT_LIBS})
    target_include_directories(${lib} AFTER PRIVATE ${_alias_dir})
  endforeach()
endif()

# Windows host builds: iconv declarations for DOSBox-X's own Win32 iconv.
if(WIN32)
  foreach(lib ${DOSBOX_X_OBJECT_LIBS})
    target_include_directories(${lib} AFTER PRIVATE ${CMAKE_SOURCE_DIR}/platform/dosbox-x/win32)
  endforeach()
endif()

set(_objs)
foreach(lib ${DOSBOX_X_OBJECT_LIBS})
  list(APPEND _objs $<TARGET_OBJECTS:${lib}>)
endforeach()
aar_app(dosbox-x SOURCES ${CMAKE_SOURCE_DIR}/platform/aar_main.cpp ${CMAKE_SOURCE_DIR}/platform/aar_remote.cpp ${_objs}
        NOTE ${CMAKE_SOURCE_DIR}/platform/dosbox-x/aar_note.c)
target_link_libraries(dosbox-x PRIVATE aarpc aarsdl dbx_png dbx_zlib)
if(AAR_SLIRP)
  target_link_libraries(dosbox-x PRIVATE dbx_slirp aarpc)
endif()
if(WIN32)
  # Windows system libraries DOSBox-X's Windows code uses (MIDI, IME, shell).
  target_sources(dosbox-x PRIVATE ${CMAKE_SOURCE_DIR}/platform/dosbox-x/win32/win32_guids.cpp)
  target_link_libraries(dosbox-x PRIVATE winmm imm32 shlwapi shell32 comdlg32
                        ole32 uuid gdi32 version setupapi ws2_32 iphlpapi dsound)
endif()
set_target_properties(dosbox-x PROPERTIES LINKER_LANGUAGE CXX OUTPUT_NAME dosbox-x-aar)

if(NOT AAR_TARGET STREQUAL "host")
  # The image to copy to the Amiga: no symbols or debug information (the
  # 16 MB AAR limit is on the file), checked again. dosbox-x-aar.elf keeps
  # them for debugging.
  add_custom_command(TARGET dosbox-x POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} --strip-all $<TARGET_FILE:dosbox-x> ${CMAKE_BINARY_DIR}/dosbox-x-aar
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/upstream/aar/tools/aar-check
            --profile ${AAR_PROFILE} ${CMAKE_BINARY_DIR}/dosbox-x-aar
    COMMENT "Stripped image: dosbox-x-aar"
    VERBATIM)
  return()  # emulator tests run on the host runner; Amiga images run on the card
endif()

# Emulator test: boot, run DOS commands, exit on a stop request.
add_test(NAME dosbox_boot_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dosbox/boot_test.py $<TARGET_FILE:dosbox-x>)
# The same on the recompiler, through the AAR code-region hooks in the fork.
add_test(NAME dosbox_dynrec_test
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dosbox/boot_test.py $<TARGET_FILE:dosbox-x> --dynamic)
set_tests_properties(dosbox_boot_test dosbox_dynrec_test PROPERTIES LABELS "emulator" TIMEOUT 900)
if(TARGET aarbench)
  add_test(NAME dosbox_bench
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/bench/run_bench.py
            $<TARGET_FILE:dosbox-x> ${CMAKE_BINARY_DIR}/AARBENCH.COM)
  set_tests_properties(dosbox_bench PROPERTIES LABELS "bench" TIMEOUT 1800)
endif()
if(TARGET flagtest)
  add_test(NAME dosbox_cpu_flags
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/cpu/run_flagtest.py
            $<TARGET_FILE:dosbox-x> ${CMAKE_BINARY_DIR}/flagtest)
  set_tests_properties(dosbox_cpu_flags PROPERTIES LABELS "cpu" TIMEOUT 1800)
  add_test(NAME dosbox_cpu_strings
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/paging/run_pftest.py
            $<TARGET_FILE:dosbox-x> ${CMAKE_BINARY_DIR}/STRTEST.COM)
  set_tests_properties(dosbox_cpu_strings PROPERTIES LABELS "cpu" TIMEOUT 900)
  add_test(NAME dosbox_cpu_386ops
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/paging/run_pftest.py
            $<TARGET_FILE:dosbox-x> ${CMAKE_BINARY_DIR}/OP386.COM)
  set_tests_properties(dosbox_cpu_386ops PROPERTIES LABELS "cpu" TIMEOUT 900)
  foreach(mode real pm pg)
    add_test(NAME dosbox_fuzz_${mode}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/fuzz/drcfuzz.py run
              $<TARGET_FILE:dosbox-x> 1 30 --mode ${mode} --cases 300)
    set_tests_properties(dosbox_fuzz_${mode} PROPERTIES LABELS "fuzz" TIMEOUT 900)
  endforeach()
endif()
if(CMAKE_CROSSCOMPILING_EMULATOR)
  list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
  set_tests_properties(dosbox_boot_test dosbox_dynrec_test PROPERTIES
    ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
endif()
