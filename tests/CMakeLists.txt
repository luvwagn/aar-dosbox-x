# Module tests. Each is a small AAR app that runs headless on the host
# runner (and later under QEMU and on the ZZ9000) and exits 0 on success.

set(AAR_TEST_RUN_ARGS --headless --no-gl)

function(aar_module_test name)
  cmake_parse_arguments(T "" "" "SOURCES;LIBS;RUN_ARGS" ${ARGN})
  aar_app(${name} SOURCES ${T_SOURCES})
  target_link_libraries(${name} PRIVATE ${T_LIBS})
  if(NOT AAR_TARGET STREQUAL "host")
    return()  # Amiga images: built and checked with aar-check, run on the card
  endif()
  add_test(NAME ${name} COMMAND ${name} ${AAR_TEST_RUN_ARGS} ${T_RUN_ARGS})
  set_tests_properties(${name} PROPERTIES LABELS "module" TIMEOUT 60)
  if(CMAKE_CROSSCOMPILING_EMULATOR MATCHES "qemu")
    # QEMU user mode misses code rewritten through a second mapping.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "AARPC_CODE_RWX=1")
  endif()
endfunction()

aar_module_test(sdl_keymap_test SOURCES sdl/keymap_test.c LIBS aarsdl)
aar_module_test(sdl_video_test SOURCES sdl/video_test.c LIBS aarsdl)
aar_module_test(sdl_video_async_test SOURCES sdl/video_test.c LIBS aarsdl RUN_ARGS -- async)
aar_module_test(sdl_events_test SOURCES sdl/events_test.c LIBS aarsdl)
aar_module_test(sdl_timer_audio_test SOURCES sdl/timer_audio_test.c LIBS aarsdl)
aar_module_test(platform_codecache_test SOURCES platform/codecache_test.c LIBS aarpc)
aar_module_test(platform_amigapath_test SOURCES platform/amigapath_test.c LIBS aarpc)
aar_module_test(sdl_stop_test SOURCES sdl/stop_test.c LIBS aarsdl RUN_ARGS --frames 3)

# The file layers of Amiga images against files and block stores in memory.
if(AAR_TARGET STREQUAL "host")
  foreach(t filecache blockfs)
    add_executable(platform_${t}_test platform/${t}_test.c ${CMAKE_SOURCE_DIR}/platform/aar_prof.c)
    target_include_directories(platform_${t}_test PRIVATE ${CMAKE_SOURCE_DIR}/upstream/aar/include
      ${CMAKE_SOURCE_DIR}/platform ${CMAKE_SOURCE_DIR}/platform/posix)
    add_test(NAME platform_${t}_test COMMAND platform_${t}_test)
    set_tests_properties(platform_${t}_test PROPERTIES LABELS "module" TIMEOUT 120)
  endforeach()
  target_sources(platform_blockfs_test PRIVATE ${CMAKE_SOURCE_DIR}/platform/posix/filecache.c)
endif()

# Real Amiga images on the host runner (tests/image/image_loader.c): only in a
# 32-bit ARM Linux build, which runs under qemu-arm. AAR_A32_BUILD names an
# A32 build directory; its module test images and dosbox-x-aar then run here
# too, as the exact files that go to the card.
if(AAR_TARGET STREQUAL "host" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^arm" AND CMAKE_SIZEOF_VOID_P EQUAL 4)
  aar_app(image_loader SOURCES image/image_loader.c
          ${CMAKE_SOURCE_DIR}/upstream/aar/loader/aar_load.c
          ${CMAKE_SOURCE_DIR}/upstream/aar/loader/aar_image.c)
  target_include_directories(image_loader PRIVATE ${CMAKE_SOURCE_DIR}/upstream/aar/loader
                                                  ${CMAKE_SOURCE_DIR}/upstream/aar/include)
  set(AAR_A32_BUILD "" CACHE PATH "An A32 build directory whose images to run under image_loader")
  if(AAR_A32_BUILD)
    foreach(t sdl_keymap_test sdl_video_test sdl_events_test sdl_timer_audio_test
              platform_codecache_test platform_amigapath_test sdl_stop_test)
      set(_args ${AAR_TEST_RUN_ARGS})
      if(t STREQUAL "sdl_stop_test")
        list(APPEND _args --frames 3)
      endif()
      add_test(NAME image_${t}
        COMMAND image_loader ${_args} -- ${AAR_A32_BUILD}/tests/${t}.elf)
      set_tests_properties(image_${t} PROPERTIES LABELS "image" TIMEOUT 120
        ENVIRONMENT "AARPC_CODE_RWX=1")
    endforeach()
    add_test(NAME image_sdl_video_async_test
      COMMAND image_loader ${AAR_TEST_RUN_ARGS} -- ${AAR_A32_BUILD}/tests/sdl_video_test.elf async)
    set_tests_properties(image_sdl_video_async_test PROPERTIES LABELS "image" TIMEOUT 120
      ENVIRONMENT "AARPC_CODE_RWX=1")
    # DOSBox-X itself, the image that goes to the card: the boot test on the
    # interpreter and on the ARM recompiler.
    if(EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
      add_test(NAME image_dosbox_boot_test
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dosbox/boot_test.py
                $<TARGET_FILE:image_loader> --image ${AAR_A32_BUILD}/dosbox-x-aar)
      add_test(NAME image_dosbox_dynrec_test
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dosbox/boot_test.py
                $<TARGET_FILE:image_loader> --image ${AAR_A32_BUILD}/dosbox-x-aar --dynamic)
      # A DOS disk image in an AAR block store (platform/posix/blockfs.c).
      add_test(NAME image_dosbox_block_test
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dosbox/block_test.py
                $<TARGET_FILE:image_loader> ${AAR_A32_BUILD}/dosbox-x-aar)
      # POSIX-style and AmigaDOS volume paths (platform/posix/amigapath.c).
      add_test(NAME image_dosbox_file_test
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dosbox/file_test.py
                $<TARGET_FILE:image_loader> ${AAR_A32_BUILD}/dosbox-x-aar)
      add_test(NAME image_dosbox_path_test
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dosbox/path_test.py
                $<TARGET_FILE:image_loader> ${AAR_A32_BUILD}/dosbox-x-aar)
      # The emulated clock and file dates follow the host's time zone (platform/posix/timezone.c).
      add_test(NAME image_dosbox_clock_test
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/dosbox/clock_test.py
                $<TARGET_FILE:image_loader> ${AAR_A32_BUILD}/dosbox-x-aar)
      list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
      # Segment loads in 16-bit protected mode while the descriptors change (tests/cpu/segload.asm).
      find_program(NASM_EXECUTABLE nasm)
      if(NASM_EXECUTABLE)
        add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/SEGLOAD.COM
          COMMAND ${NASM_EXECUTABLE} -f bin -o ${CMAKE_CURRENT_BINARY_DIR}/SEGLOAD.COM
                  ${CMAKE_SOURCE_DIR}/tests/cpu/segload.asm
          DEPENDS ${CMAKE_SOURCE_DIR}/tests/cpu/segload.asm VERBATIM)
        add_custom_target(segload_com ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/SEGLOAD.COM)
        add_test(NAME image_dosbox_segload_test
          COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/cpu/run_segload.py
                  $<TARGET_FILE:image_loader> ${CMAKE_CURRENT_BINARY_DIR}/SEGLOAD.COM
                  --image ${AAR_A32_BUILD}/dosbox-x-aar)
        set_tests_properties(image_dosbox_segload_test PROPERTIES LABELS "image" TIMEOUT 900
          ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
      endif()
      set_tests_properties(image_dosbox_boot_test image_dosbox_dynrec_test image_dosbox_block_test
                           image_dosbox_path_test image_dosbox_file_test image_dosbox_clock_test PROPERTIES
        LABELS "image" TIMEOUT 900
        ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
    endif()
  endif()
endif()

# AARBENCH.COM, the DOS speed test (tests/bench/aarbench.asm), when NASM is
# installed: assembled into the build directory, and run on DOSBox-X by
# tests/bench/run_bench.py (label "bench"; it prints results, and fails only
# when the benchmark does not finish).
find_program(NASM_EXECUTABLE nasm)
if(NASM_EXECUTABLE)
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/AARBENCH.COM
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${CMAKE_BINARY_DIR}/AARBENCH.COM
            ${CMAKE_CURRENT_SOURCE_DIR}/bench/aarbench.asm
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/bench/aarbench.asm
    COMMENT "Assembling AARBENCH.COM" VERBATIM)
  add_custom_target(aarbench ALL DEPENDS ${CMAKE_BINARY_DIR}/AARBENCH.COM)
  if(TARGET image_loader AND AAR_A32_BUILD AND EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
    # The speed test in the Amiga image under QEMU: the numbers say how fast
    # QEMU is, not the ZZ9000; this checks that the image runs it.
    add_test(NAME image_dosbox_bench
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/bench/run_bench.py
              $<TARGET_FILE:image_loader> ${CMAKE_BINARY_DIR}/AARBENCH.COM
              --image ${AAR_A32_BUILD}/dosbox-x-aar)
    list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
    set_tests_properties(image_dosbox_bench PROPERTIES LABELS "bench" TIMEOUT 1800
      ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
  endif()

  # PFTEST.COM (tests/paging/pftest.asm): page faults in protected mode with
  # paging, the way an operating system takes them; the recompiler must agree
  # with the normal core (label "paging").
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/PFTEST.COM
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${CMAKE_BINARY_DIR}/PFTEST.COM
            ${CMAKE_CURRENT_SOURCE_DIR}/paging/pftest.asm
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/paging/pftest.asm
    COMMENT "Assembling PFTEST.COM" VERBATIM)
  add_custom_target(pftest ALL DEPENDS ${CMAKE_BINARY_DIR}/PFTEST.COM)
  if(TARGET image_loader AND AAR_A32_BUILD AND EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
    add_test(NAME image_dosbox_paging
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/paging/run_pftest.py
              $<TARGET_FILE:image_loader> ${CMAKE_BINARY_DIR}/PFTEST.COM
              --image ${AAR_A32_BUILD}/dosbox-x-aar)
    list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
    set_tests_properties(image_dosbox_paging PROPERTIES LABELS "paging" TIMEOUT 1800
      ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
  endif()

  # Random instruction sequences, normal core against recompiler
  # (tests/fuzz/drcfuzz.py): a short run in each mode (label "fuzz"). Longer
  # ones by hand, with other seeds.
  if(TARGET image_loader AND AAR_A32_BUILD AND EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
    list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
    foreach(mode real pm pg pf)
      add_test(NAME image_dosbox_fuzz_${mode}
        COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/fuzz/drcfuzz.py run
                $<TARGET_FILE:image_loader> 1 30 --image ${AAR_A32_BUILD}/dosbox-x-aar --mode ${mode} --cases 300)
      set_tests_properties(image_dosbox_fuzz_${mode} PROPERTIES LABELS "fuzz" TIMEOUT 1800
        ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
    endforeach()
  endif()

  # Linux on the emulated machine (tests/linux): floppies made beforehand with
  # tests/linux/build.sh, named by AAR_LINUX_FLOPPIES (pgtest.img from a plain
  # build, bbtest.img and bbtest-quick.img from one with BUSYBOX=). Label
  # "linux". The whole BusyBox run is compared with bbtest.ref when that file
  # is there (run_pgtest.py --make-reference), which saves the normal core's
  # quarter of an hour.
  set(AAR_LINUX_FLOPPIES "" CACHE PATH "Directory with pgtest.img, bbtest.img, bbtest-quick.img (tests/linux/build.sh)")
  if(AAR_LINUX_FLOPPIES AND TARGET image_loader AND AAR_A32_BUILD AND EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
    list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
    set(_linux ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/linux/run_pgtest.py $<TARGET_FILE:image_loader>)
    set(_linux_tests)
    if(EXISTS ${AAR_LINUX_FLOPPIES}/pgtest.img)
      add_test(NAME image_linux_paging
        COMMAND ${_linux} ${AAR_LINUX_FLOPPIES}/pgtest.img 900 --image ${AAR_A32_BUILD}/dosbox-x-aar)
      list(APPEND _linux_tests image_linux_paging)
    endif()
    if(EXISTS ${AAR_LINUX_FLOPPIES}/bbtest-quick.img)
      add_test(NAME image_linux_modes
        COMMAND ${_linux} ${AAR_LINUX_FLOPPIES}/bbtest-quick.img 900 --image ${AAR_A32_BUILD}/dosbox-x-aar --busybox)
      list(APPEND _linux_tests image_linux_modes)
    endif()
    if(EXISTS ${AAR_LINUX_FLOPPIES}/bbtest.img)
      set(_ref)
      if(EXISTS ${AAR_LINUX_FLOPPIES}/bbtest.ref)
        set(_ref --reference ${AAR_LINUX_FLOPPIES}/bbtest.ref)
      endif()
      add_test(NAME image_linux_busybox
        COMMAND ${_linux} ${AAR_LINUX_FLOPPIES}/bbtest.img 3000 --image ${AAR_A32_BUILD}/dosbox-x-aar --busybox ${_ref})
      list(APPEND _linux_tests image_linux_busybox)
    endif()
    if(_linux_tests)
      set_tests_properties(${_linux_tests} PROPERTIES LABELS "linux" TIMEOUT 7200
        ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
    endif()
  endif()

  # STRTEST.COM (tests/cpu/strtest.asm): REP MOVS and REP STOS of every size,
  # direction and overlap; the recompiler (which does runs of them in one go)
  # must agree with the normal core (label "cpu").
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/STRTEST.COM
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${CMAKE_BINARY_DIR}/STRTEST.COM
            ${CMAKE_CURRENT_SOURCE_DIR}/cpu/strtest.asm
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/cpu/strtest.asm
    COMMENT "Assembling STRTEST.COM" VERBATIM)
  add_custom_target(strtest ALL DEPENDS ${CMAKE_BINARY_DIR}/STRTEST.COM)
  if(TARGET image_loader AND AAR_A32_BUILD AND EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
    add_test(NAME image_dosbox_cpu_strings
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/paging/run_pftest.py
              $<TARGET_FILE:image_loader> ${CMAKE_BINARY_DIR}/STRTEST.COM
              --image ${AAR_A32_BUILD}/dosbox-x-aar)
    list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
    set_tests_properties(image_dosbox_cpu_strings PROPERTIES LABELS "cpu" TIMEOUT 1800
      ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
  endif()

  # OP386.COM (tests/cpu/op386.asm): SETcc, BT/BTS/BTR/BTC, BSF/BSR, CMPXCHG
  # and XADD; the recompiler must agree with the normal core (label "cpu").
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/OP386.COM
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${CMAKE_BINARY_DIR}/OP386.COM
            ${CMAKE_CURRENT_SOURCE_DIR}/cpu/op386.asm
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/cpu/op386.asm
    COMMENT "Assembling OP386.COM" VERBATIM)
  add_custom_target(op386 ALL DEPENDS ${CMAKE_BINARY_DIR}/OP386.COM)
  if(TARGET image_loader AND AAR_A32_BUILD AND EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
    add_test(NAME image_dosbox_cpu_386ops
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/paging/run_pftest.py
              $<TARGET_FILE:image_loader> ${CMAKE_BINARY_DIR}/OP386.COM
              --image ${AAR_A32_BUILD}/dosbox-x-aar)
    list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
    set_tests_properties(image_dosbox_cpu_386ops PROPERTIES LABELS "cpu" TIMEOUT 1800
      ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
  endif()

  # IDETEST.COM (tests/disk/idetest.asm): PIO reads and writes of an IDE disk in a
  # block store, also cut short by a reset, an error and another command. The
  # image is checked sector by sector (label "image").
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/IDETEST.COM
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${CMAKE_BINARY_DIR}/IDETEST.COM
            ${CMAKE_CURRENT_SOURCE_DIR}/disk/idetest.asm
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/disk/idetest.asm
    COMMENT "Assembling IDETEST.COM" VERBATIM)
  add_custom_target(idetest ALL DEPENDS ${CMAKE_BINARY_DIR}/IDETEST.COM)
  if(TARGET image_loader AND AAR_A32_BUILD AND EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
    add_test(NAME image_dosbox_ide_pio
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/disk/run_idetest.py
              $<TARGET_FILE:image_loader> ${CMAKE_BINARY_DIR}/IDETEST.COM
              --image ${AAR_A32_BUILD}/dosbox-x-aar)
    list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
    set_tests_properties(image_dosbox_ide_pio PROPERTIES LABELS "image" TIMEOUT 900
      ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
  endif()

  # VIDTEST.COM (tests/video/vidtest.asm): the same pattern through the indexed
  # and the 32-bit output must give the same picture (label "video").
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/VIDTEST.COM
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${CMAKE_BINARY_DIR}/VIDTEST.COM
            ${CMAKE_CURRENT_SOURCE_DIR}/video/vidtest.asm
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/video/vidtest.asm
    COMMENT "Assembling VIDTEST.COM" VERBATIM)
  add_custom_target(vidtest ALL DEPENDS ${CMAKE_BINARY_DIR}/VIDTEST.COM)
  if(TARGET image_loader AND AAR_A32_BUILD AND EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
    add_test(NAME image_dosbox_video
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/video/run_vidtest.py
              $<TARGET_FILE:image_loader> ${CMAKE_BINARY_DIR}/VIDTEST.COM
              --image ${AAR_A32_BUILD}/dosbox-x-aar)
    list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
    set_tests_properties(image_dosbox_video PROPERTIES LABELS "video" TIMEOUT 1800
      ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
  endif()

  # SKIPTEST.COM (tests/video/skiptest.asm): random drawing on the S3 card, to
  # check "skip unchanged lines" (label "video").
  add_custom_command(OUTPUT ${CMAKE_BINARY_DIR}/SKIPTEST.COM
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${CMAKE_BINARY_DIR}/SKIPTEST.COM
            ${CMAKE_CURRENT_SOURCE_DIR}/video/skiptest.asm
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/video/skiptest.asm
    COMMENT "Assembling SKIPTEST.COM" VERBATIM)
  add_custom_target(skiptest ALL DEPENDS ${CMAKE_BINARY_DIR}/SKIPTEST.COM)
  if(TARGET image_loader AND AAR_A32_BUILD AND EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
    add_test(NAME image_dosbox_skiplines
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/video/run_skiptest.py
              $<TARGET_FILE:image_loader> ${CMAKE_BINARY_DIR}/SKIPTEST.COM
              --image ${AAR_A32_BUILD}/dosbox-x-aar)
    list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
    set_tests_properties(image_dosbox_skiplines PROPERTIES LABELS "video" TIMEOUT 1800
      ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
  endif()

  # FLAGT1-8.COM (tests/cpu/gen_flagtest.py): arithmetic, every conditional
  # jump and the flags, in 8, 16 and 32 bits. tests/cpu/run_flagtest.py runs it
  # on the normal core, the recompiler and the recompiler without its
  # optimisations, and the checksums must agree (label "cpu").
  set(_ft ${CMAKE_BINARY_DIR}/flagtest)
  add_custom_command(OUTPUT ${_ft}/FLAGT1.COM ${_ft}/FLAGT2.COM ${_ft}/FLAGT3.COM ${_ft}/FLAGT4.COM ${_ft}/FLAGT5.COM ${_ft}/FLAGT6.COM ${_ft}/FLAGT7.COM ${_ft}/FLAGT8.COM
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_ft}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cpu/gen_flagtest.py ${_ft}
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${_ft}/FLAGT1.COM ${_ft}/flagt1.asm
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${_ft}/FLAGT2.COM ${_ft}/flagt2.asm
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${_ft}/FLAGT3.COM ${_ft}/flagt3.asm
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${_ft}/FLAGT4.COM ${_ft}/flagt4.asm
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${_ft}/FLAGT5.COM ${_ft}/flagt5.asm
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${_ft}/FLAGT6.COM ${_ft}/flagt6.asm
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${_ft}/FLAGT7.COM ${_ft}/flagt7.asm
    COMMAND ${NASM_EXECUTABLE} -f bin -o ${_ft}/FLAGT8.COM ${_ft}/flagt8.asm
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/cpu/gen_flagtest.py
    COMMENT "Generating and assembling FLAGT1-8.COM" VERBATIM)
  add_custom_target(flagtest ALL DEPENDS ${_ft}/FLAGT1.COM)
  if(TARGET image_loader AND AAR_A32_BUILD AND EXISTS ${AAR_A32_BUILD}/dosbox-x-aar)
    add_test(NAME image_dosbox_cpu_flags
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cpu/run_flagtest.py
              $<TARGET_FILE:image_loader> ${CMAKE_BINARY_DIR}/flagtest
              --image ${AAR_A32_BUILD}/dosbox-x-aar)
    list(JOIN CMAKE_CROSSCOMPILING_EMULATOR " " _wrapper)
    set_tests_properties(image_dosbox_cpu_flags PROPERTIES LABELS "cpu" TIMEOUT 1800
      ENVIRONMENT "AAR_TEST_WRAPPER=${_wrapper};AARPC_CODE_RWX=1")
  endif()
endif()

# AARPROBE (tests/hw/aarprobe.c): measures, on real hardware, the costs that
# decide DOSBox-X's speed there. Built for every target; run by hand.
aar_app(aarprobe SOURCES hw/aarprobe.c NOTE ${CMAKE_CURRENT_SOURCE_DIR}/hw/aarprobe_note.c)
