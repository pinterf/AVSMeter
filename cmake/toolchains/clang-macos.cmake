# ---------------------------------------------------------------------------
#  CMake toolchain: macOS (arm64 or x86_64), cross-compiled on Windows
#
#  The same toolchain as the AviSynth+ macOS build (its avisynth-build-win/toolchains/
#  clang-macos.cmake, docs: contributing/cross_macos.rst):
#  - compiler: the clang of llvm-mingw (any full clang has the Darwin target built in);
#  - linker: lld's Mach-O flavour, as ld64.lld (a hard link to llvm-mingw's ld.lld.exe under
#    that name, next to the DLLs it needs; lld picks the flavour from its file name);
#  - system headers, the C++ library (libc++) and .tbd stubs: Apple's MacOSX.sdk, not part of
#    any toolchain (Apple's licence): extract it from "Command Line Tools for Xcode".
#  The C++ library is the system libc++, the one AviSynth+ for macOS uses: AVSMeter talks to
#  AviSynth+ through its C++ interface, so both need the same C++ runtime.
#
#  One architecture per build; scripts/macos_lipo.py joins the two into a universal binary.
#  Compiles and links only: running needs a Mac.
#
#  Variables (cache or environment):
#    AVSMETER_MACOS_ARCH  arm64 (default) or x86_64 (the presets set it)
#    LLVM_MINGW_ROOT      llvm-mingw folder        (default C:/avsplus_build_deps/llvm-mingw-20261020-ucrt-x86_64)
#    MACOS_SDK            the extracted MacOSX.sdk (default C:/avsplus_build_deps/MacOSX27.2.sdk)
#    MACOS_LD             lld as ld64.lld          (default C:/avsplus_build_deps/macos-ld/ld64.lld.exe)
#
#  Usage: cmake --preset macos-arm64 && cmake --build --preset macos-arm64 (and macos-x86_64)
# ---------------------------------------------------------------------------

foreach(_var AVSMETER_MACOS_ARCH LLVM_MINGW_ROOT MACOS_SDK MACOS_LD)
  if(NOT ${_var} AND DEFINED ENV{${_var}})
    set(${_var} "$ENV{${_var}}")
  endif()
endforeach()
if(NOT AVSMETER_MACOS_ARCH)
  set(AVSMETER_MACOS_ARCH "arm64")
endif()
if(NOT LLVM_MINGW_ROOT)
  set(LLVM_MINGW_ROOT "C:/avsplus_build_deps/llvm-mingw-20261020-ucrt-x86_64")
endif()
if(NOT MACOS_SDK)
  set(MACOS_SDK "C:/avsplus_build_deps/MacOSX27.2.sdk")
endif()
if(NOT MACOS_LD)
  set(MACOS_LD "C:/avsplus_build_deps/macos-ld/ld64.lld.exe")
endif()
# Windows paths (C:\...): forward slashes, else the backslashes end up as escapes
file(TO_CMAKE_PATH "${LLVM_MINGW_ROOT}" LLVM_MINGW_ROOT)
file(TO_CMAKE_PATH "${MACOS_SDK}" MACOS_SDK)
file(TO_CMAKE_PATH "${MACOS_LD}" MACOS_LD)
set(AVSMETER_MACOS_ARCH "${AVSMETER_MACOS_ARCH}" CACHE STRING "Target architecture: arm64 or x86_64")
set(LLVM_MINGW_ROOT "${LLVM_MINGW_ROOT}" CACHE PATH "Root directory of the llvm-mingw installation (its clang is used)")
set(MACOS_SDK "${MACOS_SDK}" CACHE PATH "The extracted MacOSX.sdk")
set(MACOS_LD "${MACOS_LD}" CACHE FILEPATH "lld as ld64.lld (Mach-O linker)")

# the try_compile projects re-read this file without the cache of the outer project
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES AVSMETER_MACOS_ARCH LLVM_MINGW_ROOT MACOS_SDK MACOS_LD)

if(AVSMETER_MACOS_ARCH STREQUAL "arm64")
  set(_min "11.0")    # the first macOS on Apple silicon
elseif(AVSMETER_MACOS_ARCH STREQUAL "x86_64")
  set(_min "10.15")   # the oldest macOS with std::filesystem; AviSynth+ needs the same
else()
  message(FATAL_ERROR "AVSMETER_MACOS_ARCH must be arm64 or x86_64, not '${AVSMETER_MACOS_ARCH}'")
endif()

set(_bin "${LLVM_MINGW_ROOT}/bin")
foreach(_need "${_bin}/clang.exe" "${_bin}/clang++.exe" "${_bin}/llvm-ar.exe"
              "${MACOS_SDK}/SDKSettings.json" "${MACOS_LD}")
  if(NOT EXISTS "${_need}")
    message(FATAL_ERROR "macOS cross toolchain: missing '${_need}' (see the comment in this file)")
  endif()
endforeach()

set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_PROCESSOR ${AVSMETER_MACOS_ARCH})

set(_target "${AVSMETER_MACOS_ARCH}-apple-macos${_min}")
set(CMAKE_C_COMPILER   "${_bin}/clang.exe")
set(CMAKE_CXX_COMPILER "${_bin}/clang++.exe")
set(CMAKE_C_COMPILER_TARGET   ${_target})
set(CMAKE_CXX_COMPILER_TARGET ${_target})
set(CMAKE_AR     "${_bin}/llvm-ar.exe"     CACHE FILEPATH "")
set(CMAKE_RANLIB "${_bin}/llvm-ranlib.exe" CACHE FILEPATH "")
set(CMAKE_STRIP  "${_bin}/llvm-strip.exe"  CACHE FILEPATH "")

set(CMAKE_OSX_SYSROOT "${MACOS_SDK}" CACHE PATH "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "${_min}" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "${AVSMETER_MACOS_ARCH}" CACHE STRING "")

# The C++ library headers of the SDK, not llvm-mingw's own libc++ headers next to clang (configured
# for mingw, without Apple's availability markup: they call libc++.dylib functions older macOS lacks).
# Joined form, one argument: CMake de-duplicates compile options one by one.
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-stdlib++-isystem${MACOS_SDK}/usr/include/c++/v1>")

get_filename_component(_ld_dir "${MACOS_LD}" DIRECTORY)
# CMake's Darwin setup requires install_name_tool (unused for a plain executable). llvm-objcopy is
# llvm-install-name-tool when started under that name: AviSynth+'s setup has a hard link
# install_name_tool.exe next to ld64.lld; else any existing file will do.
if(EXISTS "${_ld_dir}/install_name_tool.exe")
  set(CMAKE_INSTALL_NAME_TOOL "${_ld_dir}/install_name_tool.exe" CACHE FILEPATH "")
else()
  set(CMAKE_INSTALL_NAME_TOOL "${_bin}/llvm-objcopy.exe" CACHE FILEPATH "")
endif()

# -fuse-ld=lld: the driver passes the lld style options (-platform_version, -arch);
# -B: it finds ld64.lld in that folder
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld -B${_ld_dir}/")

list(APPEND CMAKE_FIND_ROOT_PATH "${MACOS_SDK}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
