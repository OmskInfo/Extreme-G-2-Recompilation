# cmake/xg2-rt64-patches.cmake -- Extreme-G 2 fixes to RT64, on every platform. Included from
# CMakeLists.txt right after add_subdirectory(rt64), before the macOS patches.
#
# Like cmake/macos-rt64-patches.cmake, each fix is a literal text replacement applied to a copy of an
# RT64 source in the build tree, so lib/rt64 stays a clean upstream checkout. If an "old" text is not
# found, configuration stops and names the fix, so an RT64 update cannot silently drop one.
#
# The fixes come from the Windows fork's RT64 checkout (RECOMP_FINDINGS.md sections 2.1 and 2.6).

set(XG2_RT64_ROOT "${EXTREMEG_LIB_DIR}/rt64")

# Replaces lib/rt64/<relative_path> in the rt64 target with a patched copy.
# Arguments after the path are pairs of OLD and NEW text. Write each ; as <SEMI>, since CMake splits
# argument lists on semicolons.
function(xg2_patch_rt64_source relative_path)
    set(original "${XG2_RT64_ROOT}/${relative_path}")
    get_filename_component(file_name "${relative_path}" NAME)
    set(patched "${CMAKE_BINARY_DIR}/rt64-xg2/${file_name}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${original}")
    file(READ "${original}" source)

    set(pairs ${ARGN})
    list(LENGTH pairs pair_count)
    math(EXPR last "${pair_count} - 1")
    foreach(i RANGE 0 ${last} 2)
        math(EXPR j "${i} + 1")
        list(GET pairs ${i} old)
        list(GET pairs ${j} new)
        string(REPLACE "<SEMI>" ";" old "${old}")
        string(REPLACE "<SEMI>" ";" new "${new}")
        string(FIND "${source}" "${old}" found)
        if (found EQUAL -1)
            message(FATAL_ERROR "${relative_path} no longer matches an Extreme-G 2 RT64 fix (cmake/xg2-rt64-patches.cmake): ${old}")
        endif()
        string(REPLACE "${old}" "${new}" source "${source}")
    endforeach()

    file(WRITE "${patched}.staging" "${source}")
    configure_file("${patched}.staging" "${patched}" COPYONLY)

    get_target_property(sources rt64 SOURCES)
    string(REPLACE "." "\\." escaped "${relative_path}")
    list(TRANSFORM sources REPLACE "^(.*/)?${escaped}$" "${patched}")
    list(FIND sources "${patched}" index)
    if (index EQUAL -1)
        message(FATAL_ERROR "Could not substitute the patched ${relative_path}")
    endif()
    set_property(TARGET rt64 PROPERTY SOURCES "${sources}")

    # The copy still includes its neighbours by bare name.
    get_filename_component(original_dir "${original}" DIRECTORY)
    target_include_directories(rt64 PRIVATE "${original_dir}")
endfunction()

# Present: RT64 looks for the framebuffer one row before the VI origin, to skip the filter row many
# games add. Extreme-G 2 points the VI origin at the color image itself, so that lookup misses and
# RT64 presents an empty RDRAM copy (a black screen). Fall back to the origin itself.
xg2_patch_rt64_source(src/hle/rt64_present_queue.cpp
    "                viFb = fbManager.find(present.screenVI.fbAddress())<SEMI>\n"
    "                viFb = fbManager.find(present.screenVI.fbAddress())<SEMI>\n                if (viFb == nullptr) {\n                    viFb = fbManager.find(present.screenVI.origin)<SEMI>\n                }\n"
)

# Display lists: one display list the game submits at the start of a race has no end and runs off the
# end of RDRAM. Hardware just reads garbage; RT64 would fault. Stop a list that leaves the RDRAM
# allocation (512 MB, librecomp's mem_size) or runs for more than 4M commands.
xg2_patch_rt64_source(src/hle/rt64_interpreter.cpp
    "        while (dl != nullptr) {\n            opCode = (dl->w0 >> 24)<SEMI>\n"
    "        uint32_t xg2CommandBudget = 4u * 1024u * 1024u<SEMI>\n        while (dl != nullptr) {\n            const uint8_t *xg2Command = reinterpret_cast<const uint8_t *>(dl)<SEMI>\n            if ((xg2Command < state->RDRAM) || (xg2Command >= state->RDRAM + 0x20000000ull) || (xg2CommandBudget-- == 0)) {\n                break<SEMI>\n            }\n\n            opCode = (dl->w0 >> 24)<SEMI>\n"
)

# Early present (the template's presentation mode, which frame interpolation relies on): RT64 presents
# a frame when the color image it just finished matches a recent VI's framebuffer address, again one
# row before the origin. Accept the origin itself too, or Extreme-G 2 never presents a frame.
xg2_patch_rt64_source(src/hle/rt64_state.cpp
    "                    if ((colorImg.address == fbAddress) &&\n"
    "                    if (((colorImg.address == fbAddress) || (colorImg.address == entry.vi.origin)) &&\n"
)

# Widescreen: the game scissors every frame to the 4:3 screen, so with the Expand aspect ratio the
# extra width is never drawn and shows stale framebuffer contents. A scissor that spans the whole color
# image is anchored to both screen edges instead, the same as gEXSetScissor(LEFT, RIGHT) in the
# Extreme-G 1 port. RT64 widens the 3D projection itself, and 2D rectangles stay centred.
xg2_patch_rt64_source(src/hle/rt64_rdp.cpp
    "    void RDP::setScissor(uint8_t mode, int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {\n        setScissor(mode, ulx, uly, lrx, lry, extended.global.scissor)<SEMI>\n"
    "    void RDP::setScissor(uint8_t mode, int32_t ulx, int32_t uly, int32_t lrx, int32_t lry) {\n        const int32_t xg2ImageWidth = int32_t(colorImage.width) * 4<SEMI>\n        if ((xg2ImageWidth >= 320 * 4) && (ulx <= 0) && (lrx >= xg2ImageWidth) && (extended.global.scissor.leftOrigin == G_EX_ORIGIN_NONE) && (extended.global.scissor.rightOrigin == G_EX_ORIGIN_NONE)) {\n            ExtendedAlignment xg2Wide = extended.global.scissor<SEMI>\n            xg2Wide.leftOrigin = G_EX_ORIGIN_LEFT<SEMI>\n            xg2Wide.rightOrigin = G_EX_ORIGIN_RIGHT<SEMI>\n            xg2Wide.rightOffset = -xg2ImageWidth<SEMI>\n            setScissor(mode, ulx, uly, lrx, lry, xg2Wide)<SEMI>\n            return<SEMI>\n        }\n\n        setScissor(mode, ulx, uly, lrx, lry, extended.global.scissor)<SEMI>\n"
)
