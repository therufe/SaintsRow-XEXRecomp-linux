# Native Linux build: SDL3 for the window, input and audio, the Vulkan renderer, and the recompiled game
# code linked straight into the executable (no code-on-first-start DLL).
option(SAINTSROW_RUNTIME_CODE "Build the game code at the player's first start, as on Windows" OFF)

include(FetchContent)

FetchContent_Declare(tomlplusplus GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git GIT_TAG v3.4.0
    GIT_SHALLOW TRUE)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.91.0 GIT_SHALLOW TRUE)
FetchContent_Declare(vulkan_headers GIT_REPOSITORY https://github.com/KhronosGroup/Vulkan-Headers.git GIT_TAG v1.4.304
    GIT_SHALLOW TRUE)
# DXC as Microsoft releases it for Linux: SPIR-V for Vulkan, with libdxil beside it
FetchContent_Declare(dxc_linux
    URL https://github.com/microsoft/DirectXShaderCompiler/releases/download/v1.10.2611/linux_dxc_2026_11_25.x86_x64.tar.gz
    URL_HASH SHA256=71ee050836a94a9086dd8dfae37c7aa82e7bec55743f4601c3c38d6fb648f005
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_MakeAvailable(tomlplusplus imgui vulkan_headers dxc_linux)

find_package(SDL3 CONFIG REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(AVCODEC REQUIRED IMPORTED_TARGET libavcodec libavutil libavformat libswresample)

find_package(Git QUIET)
set(BUILD_INFO ${CMAKE_CURRENT_BINARY_DIR}/build_info.h)
add_custom_target(build_info
    COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${BUILD_INFO} -DGIT=${GIT_EXECUTABLE}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/build_info.cmake
    BYPRODUCTS ${BUILD_INFO}
    VERBATIM)

# xex_recomp: the PowerPC to C++ recompiler, a native Linux program here
file(GLOB XEX_RECOMP_SOURCES CONFIGURE_DEPENDS ${SDK}/tools/recomp/*.cpp ${SDK}/runtime/xex/*.cpp
    ${SDK}/runtime/kernel/crypto.cpp)
add_executable(xex_recomp ${XEX_RECOMP_SOURCES})
target_include_directories(xex_recomp PRIVATE ${SDK}/runtime ${SDK}/tools/recomp)
target_link_libraries(xex_recomp PRIVATE tomlplusplus::tomlplusplus)

# the runtime's portable part; the Windows-only units get Linux replacements under src/linux
file(GLOB XEX_RUNTIME_SOURCES CONFIGURE_DEPENDS ${SDK}/runtime/*/*.cpp)
list(FILTER XEX_RUNTIME_SOURCES EXCLUDE REGEX
    "/(runtime/app/|runtime/audio/(xaudio2|song_player)\\.cpp$|runtime/core/keystrokes\\.cpp$|runtime/gpu/(d3d11|d3d12|renderer|compiler|latency|texturedumper|vulkan|vulkan_api|shaders)\\.cpp$|runtime/xdk/(d3d9|xaudio)\\.cpp$)")

# the game's own host layer
file(GLOB SR_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/common/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/d3d/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/d3d/fsr/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/xaudio/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/game/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/src/linux/*.cpp)
list(FILTER SR_SOURCES EXCLUDE REGEX
    "/(src/d3d/d3d11|src/d3d/d3d12|src/common/cursor|src/linux/fsr_stub)\\.cpp$")

set(XEX_IMGUI_SOURCES
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)

# AMD FSR 3.1: upscaling and frame generation on Vulkan, built from the open source AMD FidelityFX SDK. The DX12
# backend's sources are left out; the shaders go to the FSR folder beside the exe and are built as SPIR-V when first
# used (src/d3d/fsr/shader_blobs.cpp).
set(FFX_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fidelityfx)
file(GLOB_RECURSE FFX_SOURCES CONFIGURE_DEPENDS ${FFX_DIR}/*.cpp)
list(FILTER FFX_SOURCES EXCLUDE REGEX "/dx12/")
add_library(fidelityfx STATIC ${FFX_SOURCES})
target_include_directories(fidelityfx PRIVATE ${FFX_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/src/d3d/fsr
    ${CMAKE_CURRENT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/src/linux/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src/linux/compat ${SDK}/runtime)
target_compile_definitions(fidelityfx PRIVATE FFX_BACKEND_VK FFX_UPSCALER FFX_FRAMEGENERATION NOMINMAX UNICODE
    _UNICODE _CRT_SECURE_NO_WARNINGS)
target_compile_options(fidelityfx PRIVATE -w -fms-extensions
    -include ${CMAKE_CURRENT_SOURCE_DIR}/src/linux/compat/ffx_prelude.h)
target_link_libraries(fidelityfx PRIVATE Vulkan::Headers)
set(FFX_VK_SOURCES ${FFX_SOURCES})
list(FILTER FFX_VK_SOURCES INCLUDE REGEX "/vk/")
set_property(SOURCE ${FFX_VK_SOURCES} APPEND PROPERTY COMPILE_OPTIONS
    -include ${CMAKE_CURRENT_SOURCE_DIR}/src/d3d/fsr/ffx_vulkan.h)
# the Vulkan backend's entry points under their own names, as the Direct3D 12 backend's have (src/d3d/fsr/backends.cpp)
foreach(entry CreateBackend GetDevice GetResourceSizeFromDescription GetBackendContextGpuMemoryUsage)
    set_property(SOURCE ${FFX_DIR}/backend/vk/ffx_backends_vk.cpp APPEND PROPERTY COMPILE_DEFINITIONS
        ${entry}=${entry}VK)
endforeach()
# the Vulkan frame generation swap chain's names the Direct3D 12 one has too
set(FFX_VK_SWAPCHAIN_SOURCES ${FFX_VK_SOURCES})
list(FILTER FFX_VK_SWAPCHAIN_SOURCES INCLUDE REGEX "/framegeneration/")
foreach(name ffxProvider_Fsr3FrameGenerationSwapChain ffxWaitForPresents ffxFrameInterpolationUiComposition
        s_uiCompositionPipeline s_uiCompositionPremulPipeline s_debugPacingPipeline s_debugPacingFrameIndex)
    set_property(SOURCE ${FFX_VK_SWAPCHAIN_SOURCES} APPEND PROPERTY COMPILE_DEFINITIONS ${name}=${name}VK)
endforeach()
set(FSR_GLUE_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/d3d/fsr.cpp)
file(GLOB FSR_GLUE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/src/d3d/fsr/*.cpp)
list(APPEND FSR_GLUE_SOURCES ${FSR_GLUE_DIR})
set_source_files_properties(${FSR_GLUE_SOURCES} PROPERTIES
    COMPILE_OPTIONS "-isystem;${FFX_DIR};-I${CMAKE_CURRENT_SOURCE_DIR}/src/d3d/fsr;-fms-extensions;-include;${CMAKE_CURRENT_SOURCE_DIR}/src/linux/compat/ffx_prelude.h"
    COMPILE_DEFINITIONS "FFX_BACKEND_VK;FFX_UPSCALER;FFX_FRAMEGENERATION;NOMINMAX")
file(GLOB_RECURSE FSR_SHADERS RELATIVE ${FFX_DIR} CONFIGURE_DEPENDS
    ${FFX_DIR}/api/internal/gpu/*
    ${FFX_DIR}/upscalers/fsr3/include/gpu/*
    ${FFX_DIR}/upscalers/fsr3/internal/shaders/*
    ${FFX_DIR}/framegeneration/fsr3/include/gpu/*
    ${FFX_DIR}/framegeneration/fsr3/internal/shaders/*)
foreach(file ${FSR_SHADERS})
    configure_file(${FFX_DIR}/${file} ${CMAKE_BINARY_DIR}/FSR/shaders/${file} COPYONLY)
endforeach()
configure_file(${FFX_DIR}/license.txt ${CMAKE_BINARY_DIR}/FSR/license.txt COPYONLY)

# the image's generated code
set(GEN ${CMAKE_CURRENT_SOURCE_DIR}/generated/game)
file(STRINGS config/game.toml GAME_PARTITIONS REGEX "^partitions *=")
string(REGEX MATCH "[0-9]+" GAME_PARTITIONS "${GAME_PARTITIONS}")
if(NOT GAME_PARTITIONS)
    set(GAME_PARTITIONS 8)
endif()
math(EXPR last "${GAME_PARTITIONS} - 1")
set(GEN_SOURCES ${GEN}/ppc_func_mapping.cpp)
foreach(i RANGE ${last})
    list(APPEND GEN_SOURCES ${GEN}/ppc_recomp.${i}.cpp)
endforeach()
list(APPEND GEN_SOURCES ${GEN}/image_sha1.cpp)
file(GLOB GAME_CONFIGS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/config/*.toml ${SDK}/xdk/*/*.toml)
add_custom_command(
    OUTPUT ${GEN}/codegen.stamp
    BYPRODUCTS ${GEN}/ppc_func_mapping.cpp ${GEN}/ppc_recomp_shared.h ${GEN}/host_bodies.cpp ${GEN}/image_symbols.h
               ${GEN}/hook_exports.h ${GEN}/stubs.txt ${GEN}/overrides.txt ${GEN}/image_sha1.cpp
    COMMAND xex_recomp config/game.toml --xdk ${SDK}/xdk
    COMMAND ${CMAKE_COMMAND} -E touch ${GEN}/codegen.stamp
    DEPENDS xex_recomp ${GAME_CONFIGS} ${CMAKE_CURRENT_SOURCE_DIR}/assets/default.xex
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Recompiling default.xex"
    VERBATIM)
add_custom_target(recompile_game DEPENDS ${GEN}/codegen.stamp)
set_source_files_properties(${GEN_SOURCES} PROPERTIES GENERATED TRUE)

set(LINUX_BODIES ${CMAKE_BINARY_DIR}/linux_bodies.cpp)
add_custom_command(OUTPUT ${LINUX_BODIES}
    COMMAND ${CMAKE_COMMAND} -DHOST=${GEN}/host_bodies.cpp -DOUT=${LINUX_BODIES}
            -P ${CMAKE_CURRENT_SOURCE_DIR}/tools/linux_bodies.cmake
    DEPENDS ${GEN}/host_bodies.cpp ${CMAKE_CURRENT_SOURCE_DIR}/tools/linux_bodies.cmake
    COMMENT "Generating the executable's weak dispatchers"
    VERBATIM)
set_source_files_properties(${LINUX_BODIES} PROPERTIES GENERATED TRUE)
if(SAINTSROW_RUNTIME_CODE)
    set(GEN_EXE_SOURCES ${GEN}/image_sha1.cpp ${GEN}/host_bodies.cpp ${LINUX_BODIES})
else()
    set(GEN_EXE_SOURCES ${GEN_SOURCES})
endif()

add_executable(SaintsRow ${XEX_RUNTIME_SOURCES} ${SR_SOURCES} ${XEX_IMGUI_SOURCES} ${GEN_EXE_SOURCES}
    ${SDK}/runtime/app/game_files.cpp)
add_dependencies(SaintsRow recompile_game build_info)
if(SAINTSROW_RUNTIME_CODE)
    target_compile_definitions(SaintsRow PRIVATE XEX_RUNTIME_CODE SAINTSROW_CXX="${CMAKE_CXX_COMPILER}")
endif()
target_include_directories(SaintsRow PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/linux/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src/linux/compat
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb
    ${SDK}/runtime
    ${GEN}
    ${imgui_SOURCE_DIR}
    ${dxc_linux_SOURCE_DIR}/include
    ${CMAKE_CURRENT_BINARY_DIR})
target_compile_options(SaintsRow PRIVATE -fno-strict-aliasing -ffp-contract=off -fno-math-errno
    -Wno-unknown-pragmas -Wno-deprecated-declarations -include utility)
target_compile_definitions(SaintsRow PRIVATE IMGUI_IMPL_VULKAN_NO_PROTOTYPES UNICODE _UNICODE SDL_ENABLE_OLD_NAMES)
target_link_libraries(SaintsRow PRIVATE tomlplusplus::tomlplusplus Vulkan::Headers SDL3::SDL3 PkgConfig::AVCODEC
    ${dxc_linux_SOURCE_DIR}/lib/libdxcompiler.so fidelityfx dl pthread)
set_target_properties(SaintsRow PROPERTIES BUILD_RPATH "$ORIGIN")
target_link_options(SaintsRow PRIVATE -rdynamic)
add_custom_command(TARGET SaintsRow POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${dxc_linux_SOURCE_DIR}/lib/libdxcompiler.so
            ${dxc_linux_SOURCE_DIR}/lib/libdxil.so $<TARGET_FILE_DIR:SaintsRow>)

if(SAINTSROW_RUNTIME_CODE)
    # what builds the game code on the player's PC: the recompiler, the configs and XDK layouts, the headers the
    # generated code includes, beside the executable
    set(RUNTIME_COMPILER ${CMAKE_BINARY_DIR}/compiler)
    file(GLOB RUNTIME_CONFIGS ${CMAKE_CURRENT_SOURCE_DIR}/config/*.toml)
    file(GLOB RUNTIME_LAYOUTS ${SDK}/xdk/*/layout.toml)
    file(GLOB RUNTIME_CPU_HEADERS ${SDK}/runtime/cpu/*.h)
    set(RUNTIME_LAYOUT_COMMANDS)
    foreach(layout ${RUNTIME_LAYOUTS})
        get_filename_component(build_dir ${layout} DIRECTORY)
        get_filename_component(build ${build_dir} NAME)
        list(APPEND RUNTIME_LAYOUT_COMMANDS COMMAND ${CMAKE_COMMAND} -E make_directory
            ${RUNTIME_COMPILER}/xdk/${build} COMMAND ${CMAKE_COMMAND} -E copy_if_different ${layout}
            ${RUNTIME_COMPILER}/xdk/${build}/layout.toml)
    endforeach()
    add_custom_target(runtime_compiler ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory ${RUNTIME_COMPILER}/config ${RUNTIME_COMPILER}/include/cpu
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:xex_recomp> ${RUNTIME_COMPILER}/xex_recomp
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RUNTIME_CONFIGS} ${RUNTIME_COMPILER}/config
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RUNTIME_CPU_HEADERS} ${RUNTIME_COMPILER}/include/cpu
        ${RUNTIME_LAYOUT_COMMANDS}
        DEPENDS xex_recomp
        COMMENT "Collecting the compiler folder"
        VERBATIM)
    add_dependencies(SaintsRow runtime_compiler)
endif()

# the recompiled bodies: the console's rounding, no fused operations, no stack probes; built for this CPU
set_source_files_properties(${GEN_SOURCES} PROPERTIES
    COMPILE_OPTIONS "-O2;-march=native;-ffp-contract=off;-fno-math-errno;-fno-strict-aliasing;-w")
