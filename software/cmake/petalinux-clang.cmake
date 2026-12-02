# Source the matching PetaLinux SDK environment first. Requires host Clang 14.
# Yocto keeps target GCC runtimes and C++ headers in the target sysroot.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)
if(NOT DEFINED ENV{OECORE_TARGET_SYSROOT} OR NOT DEFINED ENV{OECORE_NATIVE_SYSROOT})
    message(FATAL_ERROR "Source the PetaLinux SDK environment-setup script first")
endif()
set(CMAKE_SYSROOT "$ENV{OECORE_TARGET_SYSROOT}")
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(ZYBO_SDK_TRIPLE "arm-xilinx-linux-gnueabi" CACHE STRING "SDK GCC target (-dumpmachine)")
set(CMAKE_C_COMPILER_TARGET "${ZYBO_SDK_TRIPLE}")
set(CMAKE_CXX_COMPILER_TARGET "${ZYBO_SDK_TRIPLE}")
set(CMAKE_C_COMPILER_EXTERNAL_TOOLCHAIN "$ENV{OECORE_NATIVE_SYSROOT}/usr")
set(CMAKE_CXX_COMPILER_EXTERNAL_TOOLCHAIN "$ENV{OECORE_NATIVE_SYSROOT}/usr")
set(CMAKE_C_FLAGS_INIT "-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard")
set(CMAKE_CXX_FLAGS_INIT "-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard")
find_program(ZYBO_SDK_GCC NAMES "${ZYBO_SDK_TRIPLE}-gcc"
    PATHS "$ENV{OECORE_NATIVE_SYSROOT}/usr/bin/${ZYBO_SDK_TRIPLE}"
    NO_DEFAULT_PATH REQUIRED)
execute_process(COMMAND "${ZYBO_SDK_GCC}" -dumpfullversion
    OUTPUT_VARIABLE ZYBO_SDK_GCC_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${ZYBO_SDK_GCC}" "--sysroot=${CMAKE_SYSROOT}"
    -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -print-libgcc-file-name
    OUTPUT_VARIABLE ZYBO_SDK_LIBGCC OUTPUT_STRIP_TRAILING_WHITESPACE
    COMMAND_ERROR_IS_FATAL ANY)
get_filename_component(ZYBO_SDK_RUNTIME_DIR "${ZYBO_SDK_LIBGCC}" DIRECTORY)
get_filename_component(ZYBO_SDK_BIN_DIR "${ZYBO_SDK_GCC}" DIRECTORY)
set(ZYBO_SDK_CXX_INCLUDE "${CMAKE_SYSROOT}/usr/include/c++/${ZYBO_SDK_GCC_VERSION}")
if(NOT EXISTS "${ZYBO_SDK_RUNTIME_DIR}/crtbegin.o" OR
   NOT EXISTS "${ZYBO_SDK_CXX_INCLUDE}/${ZYBO_SDK_TRIPLE}/bits/c++config.h")
    message(FATAL_ERROR "SDK target GCC runtimes or C++ development headers are missing")
endif()
# Clang cannot infer Yocto's split native/target directories from --gcc-toolchain.
# Keep target headers, startup objects and libraries entirely within this SDK.
string(APPEND CMAKE_CXX_FLAGS_INIT " -nostdinc++"
    " -isystem \"${ZYBO_SDK_CXX_INCLUDE}\""
    " -isystem \"${ZYBO_SDK_CXX_INCLUDE}/${ZYBO_SDK_TRIPLE}\""
    " -isystem \"${ZYBO_SDK_CXX_INCLUDE}/backward\"")
set(_sdk_link_flags "-B\"${ZYBO_SDK_RUNTIME_DIR}/\" -B\"${ZYBO_SDK_BIN_DIR}/\" -L\"${ZYBO_SDK_RUNTIME_DIR}\"")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${_sdk_link_flags}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${_sdk_link_flags}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${_sdk_link_flags}")
set(CMAKE_FIND_ROOT_PATH "${CMAKE_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
