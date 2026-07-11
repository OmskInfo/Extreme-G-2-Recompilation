SECTIONS
{
    __romPos = 0;
    bootcode_ROM_START = __romPos;
    bootcode_VRAM = ADDR(.bootcode);
    .bootcode 0x8004BA20 : AT(bootcode_ROM_START) SUBALIGN(16)
    {
        FILL(0x00000000);
        bootcode_TEXT_START = .;
        build/asm_code/0.s.o(.text);
        . = ALIGN(., 16);
        bootcode_TEXT_END = .;
        bootcode_TEXT_SIZE = ABSOLUTE(bootcode_TEXT_END - bootcode_TEXT_START);
        bootcode_DATA_START = .;
        build/asm_code/0.s.o(.data);
        . = ALIGN(., 16);
        bootcode_DATA_END = .;
        bootcode_DATA_SIZE = ABSOLUTE(bootcode_DATA_END - bootcode_DATA_START);
        bootcode_RODATA_START = .;
        build/asm_code/0.s.o(.rodata);
        . = ALIGN(., 16);
        bootcode_RODATA_END = .;
        bootcode_RODATA_SIZE = ABSOLUTE(bootcode_RODATA_END - bootcode_RODATA_START);
    }
    bootcode_bss_VRAM = ADDR(.bootcode_bss);
    .bootcode_bss (NOLOAD) : SUBALIGN(16)
    {
        FILL(0x00000000);
        bootcode_BSS_START = .;
        build/asm_code/0.s.o(.bss);
        . = ALIGN(., 16);
        bootcode_BSS_END = .;
        bootcode_BSS_SIZE = ABSOLUTE(bootcode_BSS_END - bootcode_BSS_START);
    }
    __romPos += SIZEOF(.bootcode);
    __romPos = ALIGN(__romPos, 16);
    . = ALIGN(., 16);
    bootcode_ROM_END = __romPos;
    bootcode_VRAM_END = .;

    /DISCARD/ :
    {
        *(*);
    }
}
