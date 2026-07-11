SECTIONS
{
    __romPos = 0;
    header_ROM_START = __romPos;
    header_VRAM = ADDR(.header);
    .header : AT(header_ROM_START) SUBALIGN(16)
    {
        FILL(0x00000000);
        header_DATA_START = .;
        build/asm/header.o(.data);
        header_DATA_END = .;
        header_DATA_SIZE = ABSOLUTE(header_DATA_END - header_DATA_START);
    }
    __romPos += SIZEOF(.header);
    header_ROM_END = __romPos;
    header_VRAM_END = .;

    ipl3_ROM_START = __romPos;
    ipl3_VRAM = ADDR(.ipl3);
    .ipl3 : AT(ipl3_ROM_START) SUBALIGN(16)
    {
        FILL(0x00000000);
        ipl3_DATA_START = .;
        build/assets/ipl3.o(.data);
        ipl3_DATA_END = .;
        ipl3_DATA_SIZE = ABSOLUTE(ipl3_DATA_END - ipl3_DATA_START);
    }
    __romPos += SIZEOF(.ipl3);
    ipl3_ROM_END = __romPos;
    ipl3_VRAM_END = .;

    entry_ROM_START = __romPos;
    entry_VRAM = ADDR(.entry);
    .entry 0x8004B400 : AT(entry_ROM_START) SUBALIGN(16)
    {
        FILL(0x00000000);
        entry_TEXT_START = .;
        build/asm/1000.o(.text);
        . = ALIGN(., 16);
        entry_TEXT_END = .;
        entry_TEXT_SIZE = ABSOLUTE(entry_TEXT_END - entry_TEXT_START);
        entry_DATA_START = .;
        build/asm/1000.o(.data);
        . = ALIGN(., 16);
        entry_DATA_END = .;
        entry_DATA_SIZE = ABSOLUTE(entry_DATA_END - entry_DATA_START);
        entry_RODATA_START = .;
        build/asm/1000.o(.rodata);
        . = ALIGN(., 16);
        entry_RODATA_END = .;
        entry_RODATA_SIZE = ABSOLUTE(entry_RODATA_END - entry_RODATA_START);
    }
    entry_bss_VRAM = ADDR(.entry_bss);
    .entry_bss (NOLOAD) : SUBALIGN(16)
    {
        FILL(0x00000000);
        entry_BSS_START = .;
        build/asm/1000.o(.bss);
        . = ALIGN(., 16);
        entry_BSS_END = .;
        entry_BSS_SIZE = ABSOLUTE(entry_BSS_END - entry_BSS_START);
    }
    __romPos += SIZEOF(.entry);
    __romPos = ALIGN(__romPos, 16);
    . = ALIGN(., 16);
    entry_ROM_END = __romPos;
    entry_VRAM_END = .;

    main_ROM_START = __romPos;
    main_VRAM = ADDR(.main);
    .main entry_VRAM_END : AT(main_ROM_START) SUBALIGN(16)
    {
        FILL(0x00000000);
        main_TEXT_START = .;
        build/asm/1060.o(.text);
        . = ALIGN(., 16);
        main_TEXT_END = .;
        main_TEXT_SIZE = ABSOLUTE(main_TEXT_END - main_TEXT_START);
        main_DATA_START = .;
        build/asm/1060.o(.data);
        . = ALIGN(., 16);
        main_DATA_END = .;
        main_DATA_SIZE = ABSOLUTE(main_DATA_END - main_DATA_START);
        main_RODATA_START = .;
        build/asm/1060.o(.rodata);
        . = ALIGN(., 16);
        main_RODATA_END = .;
        main_RODATA_SIZE = ABSOLUTE(main_RODATA_END - main_RODATA_START);
    }
    main_bss_VRAM = ADDR(.main_bss);
    .main_bss (NOLOAD) : SUBALIGN(16)
    {
        FILL(0x00000000);
        main_BSS_START = .;
        build/asm/1060.o(.bss);
        . = ALIGN(., 16);
        main_BSS_END = .;
        main_BSS_SIZE = ABSOLUTE(main_BSS_END - main_BSS_START);
    }
    __romPos += SIZEOF(.main);
    __romPos = ALIGN(__romPos, 16);
    . = ALIGN(., 16);
    main_ROM_END = __romPos;
    main_VRAM_END = .;

    loader_ROM_START = __romPos;
    loader_VRAM = ADDR(.loader);
    .loader 0x8004B490 : AT(loader_ROM_START) SUBALIGN(16)
    {
        FILL(0x00000000);
        loader_TEXT_START = .;
        build/asm/1090.o(.text);
        . = ALIGN(., 16);
        loader_TEXT_END = .;
        loader_TEXT_SIZE = ABSOLUTE(loader_TEXT_END - loader_TEXT_START);
        loader_DATA_START = .;
        build/asm/1090.o(.data);
        . = ALIGN(., 16);
        loader_DATA_END = .;
        loader_DATA_SIZE = ABSOLUTE(loader_DATA_END - loader_DATA_START);
        loader_RODATA_START = .;
        build/asm/1090.o(.rodata);
        . = ALIGN(., 16);
        loader_RODATA_END = .;
        loader_RODATA_SIZE = ABSOLUTE(loader_RODATA_END - loader_RODATA_START);
    }
    loader_bss_VRAM = ADDR(.loader_bss);
    .loader_bss (NOLOAD) : SUBALIGN(16)
    {
        FILL(0x00000000);
        loader_BSS_START = .;
        build/asm/1090.o(.bss);
        . = ALIGN(., 16);
        loader_BSS_END = .;
        loader_BSS_SIZE = ABSOLUTE(loader_BSS_END - loader_BSS_START);
    }
    __romPos += SIZEOF(.loader);
    __romPos = ALIGN(__romPos, 16);
    . = ALIGN(., 16);
    loader_ROM_END = __romPos;
    loader_VRAM_END = .;

    _2200_ROM_START = __romPos;
    _2200_VRAM = ADDR(._2200);
    ._2200 loader_VRAM_END : AT(_2200_ROM_START) SUBALIGN(16)
    {
        FILL(0x00000000);
        _2200_DATA_START = .;
        build/assets/2200.o(.data);
        _2200_DATA_END = .;
        _2200_DATA_SIZE = ABSOLUTE(_2200_DATA_END - _2200_DATA_START);
    }
    __romPos += SIZEOF(._2200);
    _2200_ROM_END = __romPos;
    _2200_VRAM_END = .;

    /DISCARD/ :
    {
        *(*);
    }
}
