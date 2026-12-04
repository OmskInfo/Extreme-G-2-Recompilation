#include "ovl_patches.hpp"
#include "recomp_overlays.inl"

#include "librecomp/overlays.hpp"

// The code section is larger than librecomp's initial load window, so it is not handed to load_overlays.
// xg2_on_init unpacks the code itself and calls xg2_register_functions.
void banjo::register_bk_overlays() {
    recomp::overlays::overlay_section_table_data_t sections {
        .code_sections = section_table,
        .num_code_sections = 0,
        .total_num_sections = num_sections,
    };

    recomp::overlays::overlays_by_index_t overlays {
        .table = overlay_sections_by_index,
        .len = ARRLEN(overlay_sections_by_index),
    };

    recomp::overlays::register_overlays(sections, overlays);
}

extern "C" void xg2_register_functions() {
    for (size_t s = 0; s < ARRLEN(section_table); s++) {
        const SectionTableEntry& section = section_table[s];
        for (size_t i = 0; i < section.num_funcs; i++) {
            recomp::overlays::add_loaded_function((int32_t)(section.ram_addr + section.funcs[i].offset), section.funcs[i].func);
        }
    }
}
