# Cross build of the AAR host runner for 32-bit ARM Linux (armhf), run with
# QEMU user mode. The host runner then reports the A32 profile, and DOSBox-X
# uses its ARMv7 recompiler, as on the ZZ9000. Requires (Debian/Ubuntu):
#   gcc-arm-linux-gnueabihf g++-arm-linux-gnueabihf qemu-user libsdl2-dev:armhf
#
#   cmake -S . -B build/armhf -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-armhf-linux.cmake
#   cmake --build build/armhf && ctest --test-dir build/armhf -L module
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_C_COMPILER arm-linux-gnueabihf-gcc)
set(CMAKE_CXX_COMPILER arm-linux-gnueabihf-g++)
# ARM state, as on the ZZ9000 (AAR A32 images are ARM code, not Thumb).
set(CMAKE_C_FLAGS_INIT "-marm -march=armv7-a -mfpu=neon -mfloat-abi=hard")
set(CMAKE_CXX_FLAGS_INIT "-marm -march=armv7-a -mfpu=neon -mfloat-abi=hard")
set(CMAKE_FIND_ROOT_PATH /usr/arm-linux-gnueabihf /usr/lib/arm-linux-gnueabihf)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE BOTH)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
set(ENV{PKG_CONFIG_LIBDIR} /usr/lib/arm-linux-gnueabihf/pkgconfig:/usr/share/pkgconfig)
set(CMAKE_CROSSCOMPILING_EMULATOR qemu-arm;-L;/usr/arm-linux-gnueabihf)
