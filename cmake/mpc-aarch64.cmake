# Cross-compile toolchain for MPC standalone hardware (ARM64 Linux).
# Use:  cmake -B build-mpc -DMULTIVERSE_MPC=ON -DCMAKE_TOOLCHAIN_FILE=cmake/mpc-aarch64.cmake
# If Akai's MPC plugin SDK ships its own toolchain/sysroot, point MPC_SYSROOT at it (or use the SDK's toolchain file instead).
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(MPC_TRIPLE aarch64-linux-gnu CACHE STRING "Cross compiler prefix")
set(CMAKE_C_COMPILER ${MPC_TRIPLE}-gcc)
set(CMAKE_CXX_COMPILER ${MPC_TRIPLE}-g++)

if(DEFINED ENV{MPC_SYSROOT})
    set(CMAKE_SYSROOT $ENV{MPC_SYSROOT})
endif()

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Cortex-A class cores: keep NEON on, the DSP is float-only.
set(CMAKE_CXX_FLAGS_INIT "-O2 -ffast-math -fno-finite-math-only")
