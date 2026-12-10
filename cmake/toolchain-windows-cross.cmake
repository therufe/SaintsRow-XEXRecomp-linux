# Cross-compile the Windows build from Linux with Clang, LLD and the MSVC CRT and Windows SDK that
# tools/setup-windows-cross.sh unpacks with xwin.
#
#   tools/setup-windows-cross.sh          # once, writes out/toolchain/bin
#   cmake --preset windows-cross
#   cmake --build out/build/windows-cross
#
# The build tools (xex_recomp, xex_symbols) are Windows executables like on a native build, so commands that run
# them during the build go through Wine (CMAKE_CROSSCOMPILING_EMULATOR).

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(XEX_CROSS_TOOLCHAIN_BIN "${CMAKE_CURRENT_LIST_DIR}/../out/toolchain/bin")
if(NOT EXISTS "${XEX_CROSS_TOOLCHAIN_BIN}/clang++")
    message(FATAL_ERROR
        "The Windows cross toolchain wrappers are missing. Run tools/setup-windows-cross.sh first.")
endif()

set(CMAKE_C_COMPILER "${XEX_CROSS_TOOLCHAIN_BIN}/clang")
set(CMAKE_CXX_COMPILER "${XEX_CROSS_TOOLCHAIN_BIN}/clang++")
set(CMAKE_LINKER "${XEX_CROSS_TOOLCHAIN_BIN}/lld-link.exe")
set(CMAKE_RC_COMPILER llvm-rc)

# xwin's unpacked CRT has the release runtime; the game builds against the release CRT in every configuration
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL" CACHE STRING "")

# xex_recomp writes the recompiled code during the build; it is a Windows executable
find_program(XEX_WINE NAMES wine wine64)
if(XEX_WINE)
    set(CMAKE_CROSSCOMPILING_EMULATOR "${XEX_WINE}")
endif()
