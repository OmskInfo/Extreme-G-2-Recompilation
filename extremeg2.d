build/extremeg2.elf: \
    build/asm/header.o \
    build/assets/ipl3.o \
    build/asm/1000.o \
    build/asm/1060.o \
    build/asm/1090.o \
    build/assets/2200.o
build/asm/header.o:
build/assets/ipl3.o:
build/asm/1000.o:
build/asm/1060.o:
build/asm/1090.o:
build/assets/2200.o:
-include build/asm/header.d build/assets/ipl3.d build/asm/1000.d build/asm/1060.d build/asm/1090.d build/assets/2200.d
