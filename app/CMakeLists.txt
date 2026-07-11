cmake_minimum_required(VERSION 3.20)
project(xg2recomp CXX C)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# build the runtime stack (ultramodern + librecomp + N64Recomp libs)
add_subdirectory(${CMAKE_SOURCE_DIR}/../N64ModernRuntime ${CMAKE_BINARY_DIR}/N64ModernRuntime)

set(RT64_DIR ${CMAKE_SOURCE_DIR}/../RT64)
set(RT64_BUILD ${RT64_DIR}/build)

add_executable(xg2
    main.cpp
    gfx_gl.cpp
    camera_lab.cpp
    rt64_render.cpp
    spectator_stream.cpp
    ${CMAKE_SOURCE_DIR}/../RecompOutput/boot_code.c
    ${CMAKE_SOURCE_DIR}/../runtest/stubs.c
)

target_include_directories(xg2 PRIVATE
    ${CMAKE_SOURCE_DIR}/../RecompOutput
    ${CMAKE_SOURCE_DIR}/../N64ModernRuntime/N64Recomp/include
    ${CMAKE_SOURCE_DIR}/../N64ModernRuntime/librecomp/include
    ${CMAKE_SOURCE_DIR}/../N64ModernRuntime/ultramodern/include
    ${CMAKE_SOURCE_DIR}/../N64ModernRuntime/thirdparty
    # RT64 headers (for rt64_render.cpp)
    ${RT64_DIR}/src
    ${RT64_DIR}/src/contrib
    ${RT64_DIR}/src/contrib/plume
    ${RT64_DIR}/src/contrib/hlslpp/include
    ${RT64_DIR}/src/contrib/dxc/inc
    ${RT64_DIR}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/include
)

# rt64_render.cpp pulls in RT64/dxc headers: needs the same Vulkan-only + SAL shim flags as RT64.
set_source_files_properties(rt64_render.cpp PROPERTIES COMPILE_OPTIONS
    "-DRT64_NO_D3D12=1;-DNOMINMAX;-DHLSL_CPU;-DFFX_GCC;-DIMGUI_IMPL_VULKAN_NO_PROTOTYPES;-include${RT64_DIR}/src/mingw_sal_compat.h")

# the recompiled game is plain C; don't let -O kill compile time excessively
# ignored funcs are called but only declared in stubs (GCC14 errors on implicit decls; links fine)
set_source_files_properties(${CMAKE_SOURCE_DIR}/../RecompOutput/boot_code.c PROPERTIES COMPILE_OPTIONS "-O0;-w;-Wno-error=implicit-function-declaration;-Wno-error=implicit-int")

target_link_libraries(xg2 PRIVATE librecomp ultramodern dbghelp opengl32 gdi32 user32)

add_executable(xg2_stream_viewer spectator_viewer.cpp spectator_stream.h)
target_include_directories(xg2_stream_viewer PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(xg2_stream_viewer PRIVATE opengl32 gdi32 user32)

# --- RT64 (Vulkan-only) + its static deps. Grouped to resolve mutual references. ---
target_link_libraries(xg2 PRIVATE
    -Wl,--start-group
    ${RT64_BUILD}/rt64.a
    ${RT64_BUILD}/src/contrib/plume/libplume.a
    ${RT64_BUILD}/src/contrib/re-spirv/libre-spirv.a
    ${RT64_BUILD}/src/contrib/zstd/build/cmake/lib/libzstd.a
    ${RT64_BUILD}/src/contrib/nativefiledialog-extended/src/libnfd.a
    -Wl,--end-group
    # SDL2 + dxc import libs (DLLs copied next to xg2.exe at runtime)
    ${RT64_DIR}/src/contrib/mupen64plus-win32-deps/SDL2-2.26.3/lib/x64/SDL2.lib
    ${RT64_DIR}/src/contrib/dxc/lib/x64/dxcompiler.lib
    # Windows system libs RT64/SDL2/plume pull in
    shcore ole32 oleaut32 uuid shell32 version winmm imm32 setupapi advapi32 cfgmgr32 dwmapi
)
