cmake_minimum_required(VERSION 3.20)

if (APPLE)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum OS X deployment version")
endif()

project(ExtremeG2Recompiled LANGUAGES C CXX)
set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-everything /W4")
endif()

# Opt out of constexpr mutex constructor on windows to prevent vcredist issues
if (WIN32)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR")
endif()

# Where the submodules are read from. Normally lib/ itself. tools/build_macos.sh points this at a
# patched copy (tools/macos/patches/), so the submodule checkouts stay clean.
set(EXTREMEG_LIB_DIR "${CMAKE_SOURCE_DIR}/lib" CACHE PATH "Folder holding rt64, N64ModernRuntime, RecompFrontend and SlotMap")

if (APPLE)
    enable_language(OBJC OBJCXX)
    # Xcode 13's libc++ (the newest Xcode on macOS 11 Big Sur) does not include standard headers
    # transitively the way newer releases do, and the pinned libraries rely on that. Pre-include them
    # in every C++ and Objective-C++ source (docs/BUILD_MACOS.md). Must precede every add_subdirectory.
    add_compile_options(
        "$<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-include${CMAKE_SOURCE_DIR}/include/macos/macos_libcxx_prelude.h>")
endif()

if (CMAKE_SYSTEM_NAME MATCHES "Linux")
    option(RECOMP_FLATPAK "Configure the build for Flatpak compatibility." OFF)
endif()

# Avoid warning about DOWNLOAD_EXTRACT_TIMESTAMP in CMake 3.24:
if (CMAKE_VERSION VERSION_GREATER_EQUAL "3.24.0")
    cmake_policy(SET CMP0135 NEW)
endif()

set (CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
set (CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

if (WIN32)
    set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${EXTREMEG_LIB_DIR}/")
endif()

set(RT64_STATIC TRUE)
set(RT64_SDL_WINDOW_VULKAN TRUE)
add_compile_definitions(
    HLSL_CPU
    __PRFCHWINTRIN_H
)

if (RECOMP_FLATPAK)
    add_compile_definitions(RECOMP_FLATPAK)
endif()

# macOS has no system FreeType, which RmlUi (RecompFrontend's UI) needs. Build a pinned static one
# with no optional dependencies.
if (APPLE)
    include(FetchContent)
    FetchContent_Declare(
        freetype
        GIT_REPOSITORY https://github.com/freetype/freetype.git
        GIT_TAG VER-2-13-3
        GIT_SHALLOW TRUE
    )
    set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
    set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(freetype)
    if (NOT TARGET Freetype::Freetype)
        add_library(Freetype::Freetype ALIAS freetype)
    endif()
endif()

add_subdirectory(${EXTREMEG_LIB_DIR}/rt64 ${CMAKE_BINARY_DIR}/rt64)
# Extreme-G 2 fixes to RT64 (all platforms), applied to build-tree copies of its sources.
include(${CMAKE_SOURCE_DIR}/cmake/xg2-rt64-patches.cmake)
if (APPLE)
    # Metal fixes for macOS 11 and Intel GPU drivers, applied to build-tree copies of two RT64 sources.
    include(${CMAKE_SOURCE_DIR}/cmake/macos-rt64-patches.cmake)
endif()

set(BUILD_SHARED_LIBS OFF)

add_subdirectory(${EXTREMEG_LIB_DIR}/N64ModernRuntime ${CMAKE_BINARY_DIR}/N64ModernRuntime)

target_include_directories(rt64 PRIVATE ${CMAKE_BINARY_DIR}/rt64/src)

# RecompiledFuncs - Library containing the primary recompiler output
add_library(RecompiledFuncs STATIC)

target_compile_options(RecompiledFuncs PRIVATE
    # -Wno-unused-but-set-variable
    -fno-strict-aliasing
    -Wno-unused-variable
    -Wno-implicit-function-declaration
    -falign-functions=16
)

target_include_directories(RecompiledFuncs PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${EXTREMEG_LIB_DIR}/N64ModernRuntime/ultramodern/include
    ${EXTREMEG_LIB_DIR}/N64ModernRuntime/librecomp/include
    ${EXTREMEG_LIB_DIR}/N64ModernRuntime/N64Recomp/include
)

# The game's code as C. RecompOutput/boot_code.c is the fork's N64Recomp output with its host hooks
# already inserted; xg2_stubs.c stands in for the functions that recompile left out.
set(XG2_FUNCS_DIR "${CMAKE_SOURCE_DIR}/RecompOutput" CACHE PATH "Folder holding the recompiled game code")
target_include_directories(RecompiledFuncs PRIVATE ${XG2_FUNCS_DIR})
target_sources(RecompiledFuncs PRIVATE
    ${XG2_FUNCS_DIR}/boot_code.c
    ${CMAKE_SOURCE_DIR}/src/game/xg2_stubs.c
)

# Main executable
add_executable(ExtremeG2Recompiled)

set (SOURCES
    ${CMAKE_SOURCE_DIR}/src/main/launcher_animation.cpp
    ${CMAKE_SOURCE_DIR}/src/main/main.cpp
    ${CMAKE_SOURCE_DIR}/src/main/register_overlays.cpp
    ${CMAKE_SOURCE_DIR}/src/main/theme.cpp

    ${CMAKE_SOURCE_DIR}/src/game/config.cpp
    ${CMAKE_SOURCE_DIR}/src/game/debug.cpp
    ${CMAKE_SOURCE_DIR}/src/game/recomp_api.cpp
    ${CMAKE_SOURCE_DIR}/src/game/recomp_data_api.cpp
    ${CMAKE_SOURCE_DIR}/src/game/xg2_hooks.cpp
    ${CMAKE_SOURCE_DIR}/rsp/aspMain.cpp
)

target_include_directories(ExtremeG2Recompiled PRIVATE
    ${CMAKE_SOURCE_DIR}/include
    ${XG2_FUNCS_DIR}
    ${EXTREMEG_LIB_DIR}/N64ModernRuntime/N64Recomp/include
    ${EXTREMEG_LIB_DIR}/N64ModernRuntime/thirdparty/sse2neon
    ${EXTREMEG_LIB_DIR}/rt64/src/contrib
    ${EXTREMEG_LIB_DIR}/rt64/src/contrib/hlslpp/include
    ${EXTREMEG_LIB_DIR}/rt64/src/contrib/dxc/inc
    ${EXTREMEG_LIB_DIR}/rt64/src
    ${EXTREMEG_LIB_DIR}/rt64/src/rhi
    ${EXTREMEG_LIB_DIR}/rt64/src/render
    ${EXTREMEG_LIB_DIR}/RecompFrontend/recompinput/include
    ${EXTREMEG_LIB_DIR}/RecompFrontend/recompui/include
    ${EXTREMEG_LIB_DIR}/RecompFrontend/recompui/src
    ${EXTREMEG_LIB_DIR}/rt64/src/contrib/nativefiledialog-extended/src/include
    ${EXTREMEG_LIB_DIR}/SlotMap
    ${CMAKE_CURRENT_BINARY_DIR}
)

# Generate icon_bytes.c from the app icon PNG.
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/icon_bytes.c ${CMAKE_CURRENT_BINARY_DIR}/icon_bytes.h
    COMMAND file_to_c ${CMAKE_SOURCE_DIR}/icons/app.png icon_bytes ${CMAKE_CURRENT_BINARY_DIR}/icon_bytes.c ${CMAKE_CURRENT_BINARY_DIR}/icon_bytes.h
    DEPENDS ${CMAKE_SOURCE_DIR}/icons/app.png
)

target_sources(ExtremeG2Recompiled PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/icon_bytes.c)

if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
    target_compile_options(ExtremeG2Recompiled PRIVATE
        -march=nehalem
        -fno-strict-aliasing
        -fms-extensions
    )
else()
    target_compile_options(ExtremeG2Recompiled PRIVATE
        -fno-strict-aliasing
        -fms-extensions
    )
endif()

if (APPLE)
    # The ld64 wrapper is a Python script that needs the macholib module (docs/BUILD_MACOS.md). Xcode 13's
    # clang rejects a path in -fuse-ld ("invalid linker name"), so the wrapper is put in a folder of its
    # own under the name `ld` and that folder goes first in clang's program search path (-B).
    option(EXTREMEG_MACOS_LD64_WRAPPER "Link through .github/macos/ld64 (needed for mods that patch functions)" ON)
    if (EXTREMEG_MACOS_LD64_WRAPPER)
        set(EXTREMEG_LD64_DIR "${CMAKE_BINARY_DIR}/ld64-wrapper")
        file(MAKE_DIRECTORY "${EXTREMEG_LD64_DIR}")
        file(CREATE_LINK "${CMAKE_SOURCE_DIR}/.github/macos/ld64" "${EXTREMEG_LD64_DIR}/ld" SYMBOLIC)
    endif()
endif()

if (MSVC)
    # Disable identical code folding, since this breaks mod function patching as multiple functions can get merged into one.
    target_link_options(ExtremeG2Recompiled PRIVATE /OPT:NOICF)
elseif (APPLE AND EXTREMEG_MACOS_LD64_WRAPPER)
    # Use a wrapper around ld64 that respects segprot's `max_prot` value in order
    # to make our executable memory writable (required for mod function patching)
    target_link_options(ExtremeG2Recompiled PRIVATE
        "-B${EXTREMEG_LD64_DIR}/"
    )
endif()

if (WIN32)
    include(FetchContent)

    if (DEFINED ENV{SDL2_VERSION})
        set(SDL2_VERSION $ENV{SDL2_VERSION})
    else()
        set(SDL2_VERSION "2.30.3")
    endif()

    # Fetch SDL2 on windows
    FetchContent_Declare(
        sdl2
        URL https://github.com/libsdl-org/SDL/releases/download/release-${SDL2_VERSION}/SDL2-devel-${SDL2_VERSION}-VC.zip
    )
    FetchContent_MakeAvailable(sdl2)
    target_include_directories(ExtremeG2Recompiled PRIVATE
        ${sdl2_SOURCE_DIR}/include
    )
    target_link_directories(ExtremeG2Recompiled PRIVATE
        ${sdl2_SOURCE_DIR}/lib/x64
    )

    # Copy SDL2 and dxc DLLs to output folder as post build step
    add_custom_command(TARGET ExtremeG2Recompiled POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${sdl2_SOURCE_DIR}/lib/x64/SDL2.dll"
            "${EXTREMEG_LIB_DIR}/rt64/src/contrib/dxc/bin/x64/dxil.dll"
            "${EXTREMEG_LIB_DIR}/rt64/src/contrib/dxc/bin/x64/dxcompiler.dll"
            $<TARGET_FILE_DIR:ExtremeG2Recompiled>)

    set_target_properties(
        ExtremeG2Recompiled
        PROPERTIES
            LINK_FLAGS_DEBUG "/SUBSYSTEM:CONSOLE"
            LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
            LINK_FLAGS_RELWITHDEBINFO  "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
            LINK_FLAGS_MINSIZEREL "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup"
    )

    target_sources(ExtremeG2Recompiled PRIVATE ${CMAKE_SOURCE_DIR}/icons/app.rc)
    target_link_libraries(ExtremeG2Recompiled PRIVATE SDL2 Winmm.lib)
endif()

if (APPLE)
    find_package(SDL2 REQUIRED)
    target_include_directories(ExtremeG2Recompiled PRIVATE ${SDL2_INCLUDE_DIRS})

    set(CMAKE_THREAD_PREFER_PTHREAD TRUE)
    set(THREADS_PREFER_PTHREAD_FLAG TRUE)
    find_package(Threads REQUIRED)

    target_link_libraries(ExtremeG2Recompiled PRIVATE ${CMAKE_DL_LIBS} Threads::Threads SDL2::SDL2
        "-framework CoreFoundation" "-framework AppKit" "-framework QuartzCore" "-framework Metal")

    # The template's .app bundle (fixup_bundle, codesign) has not been tried on macOS 11. The default
    # is a plain executable that runs from the build folder; tools/macos/make_app.sh wraps it in an app.
    option(EXTREMEG_MACOS_BUNDLE "Build ExtremeG2Recompiled.app with .github/macos/apple_bundle.cmake" OFF)
    if (EXTREMEG_MACOS_BUNDLE)
        include(${CMAKE_SOURCE_DIR}/.github/macos/apple_bundle.cmake)
    else()
        # recompui looks for assets/ and the controller databases in [NSBundle mainBundle]
        # resourcePath, which for a plain executable is the executable's own folder.
        add_custom_command(TARGET ExtremeG2Recompiled POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:ExtremeG2Recompiled>/assets"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/recompcontrollerdb.txt" "$<TARGET_FILE_DIR:ExtremeG2Recompiled>"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${CMAKE_SOURCE_DIR}/tools/macos/gamecontrollerdb/gamecontrollerdb.txt" "$<TARGET_FILE_DIR:ExtremeG2Recompiled>"
            VERBATIM)

        # Copy SDL2.framework beside the executable (lib/) so the build folder runs on its own.
        set_target_properties(ExtremeG2Recompiled PROPERTIES
            BUILD_WITH_INSTALL_RPATH TRUE INSTALL_RPATH "@executable_path/lib")
        set(EXTREMEG_SDL2_FRAMEWORK "" CACHE PATH "SDL2.framework to copy beside the macOS executable")
        if (NOT EXTREMEG_SDL2_FRAMEWORK AND SDL2_DIR)
            get_filename_component(EXTREMEG_SDL2_FRAMEWORK "${SDL2_DIR}/../.." ABSOLUTE)
        endif()
        if (EXISTS "${EXTREMEG_SDL2_FRAMEWORK}/Versions/A/SDL2")
            add_custom_command(TARGET ExtremeG2Recompiled POST_BUILD
                COMMAND /bin/mkdir -p "$<TARGET_FILE_DIR:ExtremeG2Recompiled>/lib"
                COMMAND /usr/bin/rsync -a --delete "${EXTREMEG_SDL2_FRAMEWORK}/"
                    "$<TARGET_FILE_DIR:ExtremeG2Recompiled>/lib/SDL2.framework/"
                VERBATIM)
        else()
            message(WARNING "SDL2.framework not found; using the SDL2 found at ${SDL2_DIR}.")
        endif()
    endif()
endif()

if (CMAKE_SYSTEM_NAME MATCHES "Linux")
    find_package(SDL2 REQUIRED)

    add_compile_definitions("PLUME_SDL_VULKAN_ENABLED")
    add_compile_definitions("RT64_SDL_WINDOW_VULKAN")

    message(STATUS "SDL2_FOUND = ${SDL2_FOUND}")
    message(STATUS "SDL2_INCLUDE_DIRS = ${SDL2_INCLUDE_DIRS}")

    target_include_directories(ExtremeG2Recompiled PRIVATE ${SDL2_INCLUDE_DIRS})

    find_package(Freetype REQUIRED)

    message(STATUS "FREETYPE_FOUND = ${FREETYPE_FOUND}")
    message(STATUS "FREETYPE_INCLUDE_DIRS = ${FREETYPE_INCLUDE_DIRS}")
    message(STATUS "FREETYPE_LIBRARIES = ${FREETYPE_LIBRARIES}")

    include_directories(${FREETYPE_LIBRARIES})
    target_link_libraries(ExtremeG2Recompiled PRIVATE ${FREETYPE_LIBRARIES} SDL2::SDL2)

    set(CMAKE_THREAD_PREFER_PTHREAD TRUE)
    set(THREADS_PREFER_PTHREAD_FLAG TRUE)
    find_package(Threads REQUIRED)

    target_link_libraries(ExtremeG2Recompiled PRIVATE "-latomic -static-libstdc++" ${CMAKE_DL_LIBS} Threads::Threads)
endif()

# TODO fix the rt64 CMake script so that this doesn't need to be duplicated here
# For DXC
set (DXC_COMMON_OPTS "-I${PROJECT_SOURCE_DIR}/src")
set (DXC_DXIL_OPTS "-Wno-ignored-attributes")
set (DXC_SPV_OPTS "-spirv" "-fspv-target-env=vulkan1.0" "-fvk-use-dx-layout")
set (DXC_PS_OPTS "${DXC_COMMON_OPTS}" "-E" "PSMain" "-T ps_6_0" "-D DYNAMIC_RENDER_PARAMS")
set (DXC_VS_OPTS "${DXC_COMMON_OPTS}" "-E" "VSMain" "-T vs_6_0" "-D DYNAMIC_RENDER_PARAMS" "-fvk-invert-y")
set (DXC_CS_OPTS "${DXC_COMMON_OPTS}" "-E" "CSMain" "-T cs_6_0")
set (DXC_GS_OPTS "${DXC_COMMON_OPTS}" "-E" "GSMain" "-T gs_6_0")
set (DXC_RT_OPTS "${DXC_COMMON_OPTS}" "-D" "RT_SHADER" "-T" "lib_6_3" "-fspv-target-env=vulkan1.1spirv1.4" "-fspv-extension=SPV_KHR_ray_tracing" "-fspv-extension=SPV_EXT_descriptor_indexing")

if (${WIN32})
    set (DXC "${EXTREMEG_LIB_DIR}/rt64/src/contrib/dxc/bin/x64/dxc.exe")
    add_compile_definitions(NOMINMAX)
else()
    if (APPLE)
        # Apple's binary is universal, so it'll work on both x86_64 and arm64
        set (DXC "DYLD_LIBRARY_PATH=${EXTREMEG_LIB_DIR}/rt64/src/contrib/dxc/lib/arm64" "${EXTREMEG_LIB_DIR}/rt64/src/contrib/dxc/bin/arm64/dxc-macos")
        if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
            set(SPIRVCROSS "DYLD_LIBRARY_PATH=${EXTREMEG_LIB_DIR}/rt64/src/contrib/spirv-cross/lib/x64" "${EXTREMEG_LIB_DIR}/rt64/src/contrib/spirv-cross/bin/x64/spirv-cross")
        else()
            set(SPIRVCROSS "DYLD_LIBRARY_PATH=${EXTREMEG_LIB_DIR}/rt64/src/contrib/spirv-cross/lib/arm64" "${EXTREMEG_LIB_DIR}/rt64/src/contrib/spirv-cross/bin/x64/spirv-cross")
        endif()
    else()
        if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
            set (DXC "LD_LIBRARY_PATH=${EXTREMEG_LIB_DIR}/rt64/src/contrib/dxc/lib/x64" "${EXTREMEG_LIB_DIR}/rt64/src/contrib/dxc/bin/x64/dxc-linux")
        else()
            set (DXC "LD_LIBRARY_PATH=${EXTREMEG_LIB_DIR}/rt64/src/contrib/dxc/lib/arm64" "${EXTREMEG_LIB_DIR}/rt64/src/contrib/dxc/bin/arm64/dxc-linux")
        endif()
    endif()
endif()

set(RECOMP_FRONTEND_N64MODERNRUNTIME_PATH ${EXTREMEG_LIB_DIR}/N64ModernRuntime)
set(RECOMP_FRONTEND_RT64_PATH ${EXTREMEG_LIB_DIR}/rt64)

add_subdirectory(${EXTREMEG_LIB_DIR}/RecompFrontend ${CMAKE_BINARY_DIR}/RecompFrontend)

target_link_libraries(ExtremeG2Recompiled PRIVATE
    RecompiledFuncs
    recompui
    recompinput
    librecomp
    ultramodern
    rt64
    nfd
)


# Embed all .nrm files in the "mods" directory
file(GLOB NRM_FILES "${CMAKE_SOURCE_DIR}/mods/*.nrm")

set(GENERATED_NRM_SOURCES "")

foreach(NRM_FILE ${NRM_FILES})
    get_filename_component(NRM_NAME ${NRM_FILE} NAME_WE)
    set(OUT_C "${CMAKE_CURRENT_BINARY_DIR}/mods/${NRM_NAME}.c")
    set(OUT_H "${CMAKE_CURRENT_BINARY_DIR}/mods/${NRM_NAME}.h")

    add_custom_command(
        OUTPUT ${OUT_C} ${OUT_H}
        COMMAND file_to_c ${NRM_FILE} ${NRM_NAME} ${OUT_C} ${OUT_H}
        DEPENDS ${NRM_FILE}
    )

    list(APPEND GENERATED_NRM_SOURCES ${OUT_C})
endforeach()

target_sources(ExtremeG2Recompiled PRIVATE ${GENERATED_NRM_SOURCES})

target_sources(ExtremeG2Recompiled PRIVATE ${SOURCES})

set_property(TARGET ExtremeG2Recompiled PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
