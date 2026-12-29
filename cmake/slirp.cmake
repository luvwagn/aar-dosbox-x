# libslirp 4.7.0 (third_party/libslirp, with Debian's fix for CVE-2026-9539),
# the user-mode network behind the NE2000. Without GLib: platform/slirp has
# the few functions it uses. Changes to its files are marked "dosbox-x-aar".
# vmstate.c, state.c and stream.c (saving a machine) are not needed: removed.
set(_slirp ${CMAKE_SOURCE_DIR}/third_party/libslirp)
file(GLOB _slirp_src ${_slirp}/*.c)
add_library(dbx_slirp STATIC ${_slirp_src}
  ${CMAKE_SOURCE_DIR}/platform/slirp/slirp_support.c
  ${CMAKE_SOURCE_DIR}/platform/slirp/slirp_dns.c)
target_include_directories(dbx_slirp PRIVATE ${CMAKE_SOURCE_DIR}/platform/slirp ${_slirp}
                                     PUBLIC ${CMAKE_SOURCE_DIR}/platform/slirp/include)
target_link_libraries(dbx_slirp PUBLIC aarpc)
target_compile_options(dbx_slirp PRIVATE -w -Os --include=${CMAKE_SOURCE_DIR}/platform/slirp/aar_slirp.h)
if(NOT AAR_TARGET STREQUAL "host")
  target_compile_options(dbx_slirp PRIVATE -fvisibility=hidden)
endif()
set_target_properties(dbx_slirp PROPERTIES C_STANDARD 11 C_EXTENSIONS ON)
