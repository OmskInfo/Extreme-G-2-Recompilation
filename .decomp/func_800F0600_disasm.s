  alabel func_800F0600
    /* 0A4BE0 800F0600 27BDFED8 */  addiu       $sp, $sp, -0x128
    /* 0A4BE4 800F0604 AFB100D4 */  sw          $s1, 0xD4($sp)
    /* 0A4BE8 800F0608 8FB10138 */  lw          $s1, 0x138($sp)
    /* 0A4BEC 800F060C AFBE00F0 */  sw          $fp, 0xF0($sp)
    /* 0A4BF0 800F0610 0080F021 */  addu        $fp, $a0, $zero
    /* 0A4BF4 800F0614 AFB400E0 */  sw          $s4, 0xE0($sp)
    /* 0A4BF8 800F0618 00A0A021 */  addu        $s4, $a1, $zero
    /* 0A4BFC 800F061C AFB200D8 */  sw          $s2, 0xD8($sp)
    /* 0A4C00 800F0620 00C09021 */  addu        $s2, $a2, $zero
    /* 0A4C04 800F0624 AFB300DC */  sw          $s3, 0xDC($sp)
    /* 0A4C08 800F0628 AFBF00F4 */  sw          $ra, 0xF4($sp)
    /* 0A4C0C 800F062C AFB700EC */  sw          $s7, 0xEC($sp)
    /* 0A4C10 800F0630 AFB600E8 */  sw          $s6, 0xE8($sp)
    /* 0A4C14 800F0634 AFB500E4 */  sw          $s5, 0xE4($sp)
    /* 0A4C18 800F0638 AFB000D0 */  sw          $s0, 0xD0($sp)
    /* 0A4C1C 800F063C F7BE0120 */  sdc1        $f30, 0x120($sp)
    /* 0A4C20 800F0640 F7BC0118 */  sdc1        $f28, 0x118($sp)
    /* 0A4C24 800F0644 F7BA0110 */  sdc1        $f26, 0x110($sp)
    /* 0A4C28 800F0648 F7B80108 */  sdc1        $f24, 0x108($sp)
    /* 0A4C2C 800F064C F7B60100 */  sdc1        $f22, 0x100($sp)
    /* 0A4C30 800F0650 F7B400F8 */  sdc1        $f20, 0xF8($sp)
    /* 0A4C34 800F0654 8E420034 */  lw          $v0, 0x34($s2)
    /* 0A4C38 800F0658 8FB7013C */  lw          $s7, 0x13C($sp)
    /* 0A4C3C 800F065C 10400011 */  beqz        $v0, .L800F06A4
    /* 0A4C40 800F0660 00E09821 */   addu       $s3, $a3, $zero
    /* 0A4C44 800F0664 27A50070 */  addiu       $a1, $sp, 0x70
    /* 0A4C48 800F0668 C6400000 */  lwc1        $f0, 0x0($s2)
    /* 0A4C4C 800F066C 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4C50 800F0670 E7A00070 */  swc1        $f0, 0x70($sp)
    /* 0A4C54 800F0674 C6400004 */  lwc1        $f0, 0x4($s2)
    /* 0A4C58 800F0678 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4C5C 800F067C E7A00074 */  swc1        $f0, 0x74($sp)
    /* 0A4C60 800F0680 C6400008 */  lwc1        $f0, 0x8($s2)
    /* 0A4C64 800F0684 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4C68 800F0688 E7A00078 */  swc1        $f0, 0x78($sp)
    /* 0A4C6C 800F068C 8E440034 */  lw          $a0, 0x34($s2)
    /* 0A4C70 800F0690 27A600A0 */  addiu       $a2, $sp, 0xA0
    /* 0A4C74 800F0694 0C015DBF */  jal         func_800576FC
    /* 0A4C78 800F0698 248400A0 */   addiu      $a0, $a0, 0xA0
    /* 0A4C7C 800F069C 0803C1B2 */  j           .L800F06C8
    /* 0A4C80 800F06A0 00000000 */   nop
  .L800F06A4:
    /* 0A4C84 800F06A4 C6400000 */  lwc1        $f0, 0x0($s2)
    /* 0A4C88 800F06A8 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4C8C 800F06AC E7A000A0 */  swc1        $f0, 0xA0($sp)
    /* 0A4C90 800F06B0 C6400004 */  lwc1        $f0, 0x4($s2)
    /* 0A4C94 800F06B4 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4C98 800F06B8 E7A000A4 */  swc1        $f0, 0xA4($sp)
    /* 0A4C9C 800F06BC C6400008 */  lwc1        $f0, 0x8($s2)
    /* 0A4CA0 800F06C0 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4CA4 800F06C4 E7A000A8 */  swc1        $f0, 0xA8($sp)
  .L800F06C8:
    /* 0A4CA8 800F06C8 8E620034 */  lw          $v0, 0x34($s3)
    /* 0A4CAC 800F06CC 10400010 */  beqz        $v0, .L800F0710
    /* 0A4CB0 800F06D0 27A50070 */   addiu      $a1, $sp, 0x70
    /* 0A4CB4 800F06D4 C6600000 */  lwc1        $f0, 0x0($s3)
    /* 0A4CB8 800F06D8 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4CBC 800F06DC E7A00070 */  swc1        $f0, 0x70($sp)
    /* 0A4CC0 800F06E0 C6600004 */  lwc1        $f0, 0x4($s3)
    /* 0A4CC4 800F06E4 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4CC8 800F06E8 E7A00074 */  swc1        $f0, 0x74($sp)
    /* 0A4CCC 800F06EC C6600008 */  lwc1        $f0, 0x8($s3)
    /* 0A4CD0 800F06F0 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4CD4 800F06F4 E7A00078 */  swc1        $f0, 0x78($sp)
    /* 0A4CD8 800F06F8 8E640034 */  lw          $a0, 0x34($s3)
    /* 0A4CDC 800F06FC 27A600B0 */  addiu       $a2, $sp, 0xB0
    /* 0A4CE0 800F0700 0C015DBF */  jal         func_800576FC
    /* 0A4CE4 800F0704 248400A0 */   addiu      $a0, $a0, 0xA0
    /* 0A4CE8 800F0708 0803C1CE */  j           .L800F0738
    /* 0A4CEC 800F070C 27B50070 */   addiu      $s5, $sp, 0x70
  .L800F0710:
    /* 0A4CF0 800F0710 C6600000 */  lwc1        $f0, 0x0($s3)
    /* 0A4CF4 800F0714 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4CF8 800F0718 E7A000B0 */  swc1        $f0, 0xB0($sp)
    /* 0A4CFC 800F071C C6600004 */  lwc1        $f0, 0x4($s3)
    /* 0A4D00 800F0720 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4D04 800F0724 E7A000B4 */  swc1        $f0, 0xB4($sp)
    /* 0A4D08 800F0728 C6600008 */  lwc1        $f0, 0x8($s3)
    /* 0A4D0C 800F072C 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4D10 800F0730 E7A000B8 */  swc1        $f0, 0xB8($sp)
    /* 0A4D14 800F0734 27B50070 */  addiu       $s5, $sp, 0x70
  .L800F0738:
    /* 0A4D18 800F0738 02A02021 */  addu        $a0, $s5, $zero
    /* 0A4D1C 800F073C 8642000C */  lh          $v0, 0xC($s2)
    /* 0A4D20 800F0740 3C01800E */  lui         $at, %hi(T_FLT_800E6F9C)
    /* 0A4D24 800F0744 C4346F9C */  lwc1        $f20, %lo(T_FLT_800E6F9C)($at)
    /* 0A4D28 800F0748 44820000 */  mtc1        $v0, $f0
    /* 0A4D2C 800F074C 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4D30 800F0750 46140682 */  mul.s       $f26, $f0, $f20
    /* 0A4D34 800F0754 27B60080 */  addiu       $s6, $sp, 0x80
    /* 0A4D38 800F0758 8642000E */  lh          $v0, 0xE($s2)
    /* 0A4D3C 800F075C 02C02821 */  addu        $a1, $s6, $zero
    /* 0A4D40 800F0760 44820000 */  mtc1        $v0, $f0
    /* 0A4D44 800F0764 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4D48 800F0768 46140782 */  mul.s       $f30, $f0, $f20
    /* 0A4D4C 800F076C 27A60010 */  addiu       $a2, $sp, 0x10
    /* 0A4D50 800F0770 C7A400B0 */  lwc1        $f4, 0xB0($sp)
    /* 0A4D54 800F0774 C7A000A0 */  lwc1        $f0, 0xA0($sp)
    /* 0A4D58 800F0778 C7A600B4 */  lwc1        $f6, 0xB4($sp)
    /* 0A4D5C 800F077C 46002101 */  sub.s       $f4, $f4, $f0
    /* 0A4D60 800F0780 C7A000A4 */  lwc1        $f0, 0xA4($sp)
    /* 0A4D64 800F0784 C7A200B8 */  lwc1        $f2, 0xB8($sp)
    /* 0A4D68 800F0788 46003181 */  sub.s       $f6, $f6, $f0
    /* 0A4D6C 800F078C C7A000A8 */  lwc1        $f0, 0xA8($sp)
    /* 0A4D70 800F0790 86420010 */  lh          $v0, 0x10($s2)
    /* 0A4D74 800F0794 46001081 */  sub.s       $f2, $f2, $f0
    /* 0A4D78 800F0798 44820000 */  mtc1        $v0, $f0
    /* 0A4D7C 800F079C 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4D80 800F07A0 E7A40080 */  swc1        $f4, 0x80($sp)
    /* 0A4D84 800F07A4 46140702 */  mul.s       $f28, $f0, $f20
    /* 0A4D88 800F07A8 E7BA0070 */  swc1        $f26, 0x70($sp)
    /* 0A4D8C 800F07AC E7A60084 */  swc1        $f6, 0x84($sp)
    /* 0A4D90 800F07B0 E7BE0074 */  swc1        $f30, 0x74($sp)
    /* 0A4D94 800F07B4 E7A20088 */  swc1        $f2, 0x88($sp)
    /* 0A4D98 800F07B8 0C03C04D */  jal         func_800F0134
    /* 0A4D9C 800F07BC E7BC0078 */   swc1       $f28, 0x78($sp)
    /* 0A4DA0 800F07C0 27A40010 */  addiu       $a0, $sp, 0x10
    /* 0A4DA4 800F07C4 02A02821 */  addu        $a1, $s5, $zero
    /* 0A4DA8 800F07C8 27B00030 */  addiu       $s0, $sp, 0x30
    /* 0A4DAC 800F07CC 0C03C04D */  jal         func_800F0134
    /* 0A4DB0 800F07D0 02003021 */   addu       $a2, $s0, $zero
    /* 0A4DB4 800F07D4 27A40010 */  addiu       $a0, $sp, 0x10
    /* 0A4DB8 800F07D8 02002821 */  addu        $a1, $s0, $zero
    /* 0A4DBC 800F07DC 0C03C04D */  jal         func_800F0134
    /* 0A4DC0 800F07E0 27A60050 */   addiu      $a2, $sp, 0x50
    /* 0A4DC4 800F07E4 8662000C */  lh          $v0, 0xC($s3)
    /* 0A4DC8 800F07E8 44820000 */  mtc1        $v0, $f0
    /* 0A4DCC 800F07EC 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4DD0 800F07F0 46140002 */  mul.s       $f0, $f0, $f20
    /* 0A4DD4 800F07F4 E7A000C0 */  swc1        $f0, 0xC0($sp)
    /* 0A4DD8 800F07F8 8662000E */  lh          $v0, 0xE($s3)
    /* 0A4DDC 800F07FC 44820000 */  mtc1        $v0, $f0
    /* 0A4DE0 800F0800 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4DE4 800F0804 46140002 */  mul.s       $f0, $f0, $f20
    /* 0A4DE8 800F0808 C7A200B0 */  lwc1        $f2, 0xB0($sp)
    /* 0A4DEC 800F080C E7A000C4 */  swc1        $f0, 0xC4($sp)
    /* 0A4DF0 800F0810 86620010 */  lh          $v0, 0x10($s3)
    /* 0A4DF4 800F0814 C7B800C0 */  lwc1        $f24, 0xC0($sp)
    /* 0A4DF8 800F0818 44820000 */  mtc1        $v0, $f0
    /* 0A4DFC 800F081C 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4E00 800F0820 46140002 */  mul.s       $f0, $f0, $f20
    /* 0A4E04 800F0824 E7B80070 */  swc1        $f24, 0x70($sp)
    /* 0A4E08 800F0828 C7B800C4 */  lwc1        $f24, 0xC4($sp)
    /* 0A4E0C 800F082C E7B80074 */  swc1        $f24, 0x74($sp)
    /* 0A4E10 800F0830 46000606 */  mov.s       $f24, $f0
    /* 0A4E14 800F0834 E7A000C8 */  swc1        $f0, 0xC8($sp)
    /* 0A4E18 800F0838 E7B80078 */  swc1        $f24, 0x78($sp)
    /* 0A4E1C 800F083C C6200000 */  lwc1        $f0, 0x0($s1)
    /* 0A4E20 800F0840 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4E24 800F0844 46020001 */  sub.s       $f0, $f0, $f2
    /* 0A4E28 800F0848 C7A200B4 */  lwc1        $f2, 0xB4($sp)
    /* 0A4E2C 800F084C 02A02021 */  addu        $a0, $s5, $zero
    /* 0A4E30 800F0850 E7A00080 */  swc1        $f0, 0x80($sp)
    /* 0A4E34 800F0854 C6200004 */  lwc1        $f0, 0x4($s1)
    /* 0A4E38 800F0858 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4E3C 800F085C 46020001 */  sub.s       $f0, $f0, $f2
    /* 0A4E40 800F0860 C7A200B8 */  lwc1        $f2, 0xB8($sp)
    /* 0A4E44 800F0864 02C02821 */  addu        $a1, $s6, $zero
    /* 0A4E48 800F0868 E7A00084 */  swc1        $f0, 0x84($sp)
    /* 0A4E4C 800F086C C6200008 */  lwc1        $f0, 0x8($s1)
    /* 0A4E50 800F0870 46800020 */  cvt.s.w     $f0, $f0
    /* 0A4E54 800F0874 46020001 */  sub.s       $f0, $f0, $f2
    /* 0A4E58 800F0878 27B00020 */  addiu       $s0, $sp, 0x20
    /* 0A4E5C 800F087C 02003021 */  addu        $a2, $s0, $zero
    /* 0A4E60 800F0880 0C03C04D */  jal         func_800F0134
    /* 0A4E64 800F0884 E7A00088 */   swc1       $f0, 0x88($sp)
    /* 0A4E68 800F0888 02002021 */  addu        $a0, $s0, $zero
    /* 0A4E6C 800F088C 02A02821 */  addu        $a1, $s5, $zero
    /* 0A4E70 800F0890 27B10040 */  addiu       $s1, $sp, 0x40
    /* 0A4E74 800F0894 0C03C04D */  jal         func_800F0134
    /* 0A4E78 800F0898 02203021 */   addu       $a2, $s1, $zero
    /* 0A4E7C 800F089C 02002021 */  addu        $a0, $s0, $zero
    /* 0A4E80 800F08A0 02202821 */  addu        $a1, $s1, $zero
    /* 0A4E84 800F08A4 0C03C04D */  jal         func_800F0134
    /* 0A4E88 800F08A8 27A60060 */   addiu      $a2, $sp, 0x60
    /* 0A4E8C 800F08AC C6800000 */  lwc1        $f0, 0x0($s4)
    /* 0A4E90 800F08B0 C7B800A0 */  lwc1        $f24, 0xA0($sp)
    /* 0A4E94 800F08B4 46180001 */  sub.s       $f0, $f0, $f24
    /* 0A4E98 800F08B8 C7B00030 */  lwc1        $f16, 0x30($sp)
    /* 0A4E9C 800F08BC C7B800A4 */  lwc1        $f24, 0xA4($sp)
    /* 0A4EA0 800F08C0 46100402 */  mul.s       $f16, $f0, $f16
    /* 0A4EA4 800F08C4 E7A00070 */  swc1        $f0, 0x70($sp)
    /* 0A4EA8 800F08C8 C6800004 */  lwc1        $f0, 0x4($s4)
    /* 0A4EAC 800F08CC 46180001 */  sub.s       $f0, $f0, $f24
    /* 0A4EB0 800F08D0 C7B40034 */  lwc1        $f20, 0x34($sp)
    /* 0A4EB4 800F08D4 C7B600A8 */  lwc1        $f22, 0xA8($sp)
    /* 0A4EB8 800F08D8 46140502 */  mul.s       $f20, $f0, $f20
    /* 0A4EBC 800F08DC E7A00074 */  swc1        $f0, 0x74($sp)
    /* 0A4EC0 800F08E0 C6800008 */  lwc1        $f0, 0x8($s4)
    /* 0A4EC4 800F08E4 46160001 */  sub.s       $f0, $f0, $f22
    /* 0A4EC8 800F08E8 C7B20038 */  lwc1        $f18, 0x38($sp)
    /* 0A4ECC 800F08EC C7A200B0 */  lwc1        $f2, 0xB0($sp)
    /* 0A4ED0 800F08F0 46120482 */  mul.s       $f18, $f0, $f18
    /* 0A4ED4 800F08F4 E7A00078 */  swc1        $f0, 0x78($sp)
    /* 0A4ED8 800F08F8 C6800000 */  lwc1        $f0, 0x0($s4)
    /* 0A4EDC 800F08FC 46020001 */  sub.s       $f0, $f0, $f2
    /* 0A4EE0 800F0900 C7AC0040 */  lwc1        $f12, 0x40($sp)
    /* 0A4EE4 800F0904 460C0302 */  mul.s       $f12, $f0, $f12
    /* 0A4EE8 800F0908 E7A00070 */  swc1        $f0, 0x70($sp)
    /* 0A4EEC 800F090C C68A0004 */  lwc1        $f10, 0x4($s4)
    /* 0A4EF0 800F0910 C7A000B4 */  lwc1        $f0, 0xB4($sp)
    /* 0A4EF4 800F0914 46005281 */  sub.s       $f10, $f10, $f0
    /* 0A4EF8 800F0918 C7AE0044 */  lwc1        $f14, 0x44($sp)
    /* 0A4EFC 800F091C 460E5382 */  mul.s       $f14, $f10, $f14
    /* 0A4F00 800F0920 C7A60010 */  lwc1        $f6, 0x10($sp)
    /* 0A4F04 800F0924 C7A00020 */  lwc1        $f0, 0x20($sp)
    /* 0A4F08 800F0928 46003180 */  add.s       $f6, $f6, $f0
    /* 0A4F0C 800F092C 3C01800E */  lui         $at, %hi(T_FLT_800E6FA0)
    /* 0A4F10 800F0930 C4226FA0 */  lwc1        $f2, %lo(T_FLT_800E6FA0)($at)
    /* 0A4F14 800F0934 46023182 */  mul.s       $f6, $f6, $f2
    /* 0A4F18 800F0938 C7A80014 */  lwc1        $f8, 0x14($sp)
    /* 0A4F1C 800F093C C7A00024 */  lwc1        $f0, 0x24($sp)
    /* 0A4F20 800F0940 46004200 */  add.s       $f8, $f8, $f0
    /* 0A4F24 800F0944 46024202 */  mul.s       $f8, $f8, $f2
    /* 0A4F28 800F0948 C7A40018 */  lwc1        $f4, 0x18($sp)
    /* 0A4F2C 800F094C C7A00028 */  lwc1        $f0, 0x28($sp)
    /* 0A4F30 800F0950 46002100 */  add.s       $f4, $f4, $f0
    /* 0A4F34 800F0954 C7B800A0 */  lwc1        $f24, 0xA0($sp)
    /* 0A4F38 800F0958 46022102 */  mul.s       $f4, $f4, $f2
    /* 0A4F3C 800F095C E7AA0074 */  swc1        $f10, 0x74($sp)
    /* 0A4F40 800F0960 C6800008 */  lwc1        $f0, 0x8($s4)
    /* 0A4F44 800F0964 C7A200B8 */  lwc1        $f2, 0xB8($sp)
    /* 0A4F48 800F0968 C7AA0048 */  lwc1        $f10, 0x48($sp)
    /* 0A4F4C 800F096C 46020001 */  sub.s       $f0, $f0, $f2
    /* 0A4F50 800F0970 E7A60080 */  swc1        $f6, 0x80($sp)
    /* 0A4F54 800F0974 E7A80084 */  swc1        $f8, 0x84($sp)
    /* 0A4F58 800F0978 460A0282 */  mul.s       $f10, $f0, $f10
    /* 0A4F5C 800F097C E7A00078 */  swc1        $f0, 0x78($sp)
    /* 0A4F60 800F0980 E7A40088 */  swc1        $f4, 0x88($sp)
    /* 0A4F64 800F0984 C6800000 */  lwc1        $f0, 0x0($s4)
    /* 0A4F68 800F0988 46180001 */  sub.s       $f0, $f0, $f24
    /* 0A4F6C 800F098C E7A00070 */  swc1        $f0, 0x70($sp)
    /* 0A4F70 800F0990 C6800004 */  lwc1        $f0, 0x4($s4)
    /* 0A4F74 800F0994 C7B800A4 */  lwc1        $f24, 0xA4($sp)
    /* 0A4F78 800F0998 46180001 */  sub.s       $f0, $f0, $f24
    /* 0A4F7C 800F099C E7A00074 */  swc1        $f0, 0x74($sp)
    /* 0A4F80 800F09A0 C6800008 */  lwc1        $f0, 0x8($s4)
    /* 0A4F84 800F09A4 46160001 */  sub.s       $f0, $f0, $f22
    /* 0A4F88 800F09A8 46148400 */  add.s       $f16, $f16, $f20
    /* 0A4F8C 800F09AC 46128400 */  add.s       $f16, $f16, $f18
    /* 0A4F90 800F09B0 460E6300 */  add.s       $f12, $f12, $f14
    /* 0A4F94 800F09B4 460A6280 */  add.s       $f10, $f12, $f10
    /* 0A4F98 800F09B8 46105281 */  sub.s       $f10, $f10, $f16
    /* 0A4F9C 800F09BC 46008087 */  neg.s       $f2, $f16
    /* 0A4FA0 800F09C0 4480B000 */  mtc1        $zero, $f22
    /* 0A4FA4 800F09C4 460A1503 */  div.s       $f20, $f2, $f10
    /* 0A4FA8 800F09C8 E7A00078 */  swc1        $f0, 0x78($sp)
    /* 0A4FAC 800F09CC 00178080 */  sll         $s0, $s7, 2
    /* 0A4FB0 800F09D0 03D08021 */  addu        $s0, $fp, $s0
    /* 0A4FB4 800F09D4 E6140070 */  swc1        $f20, 0x70($s0)
    /* 0A4FB8 800F09D8 C7A400B0 */  lwc1        $f4, 0xB0($sp)
    /* 0A4FBC 800F09DC C7A800A0 */  lwc1        $f8, 0xA0($sp)
    /* 0A4FC0 800F09E0 46082101 */  sub.s       $f4, $f4, $f8
    /* 0A4FC4 800F09E4 E7A40070 */  swc1        $f4, 0x70($sp)
    /* 0A4FC8 800F09E8 46142102 */  mul.s       $f4, $f4, $f20
    /* 0A4FCC 800F09EC 00171040 */  sll         $v0, $s7, 1
    /* 0A4FD0 800F09F0 C7A600B4 */  lwc1        $f6, 0xB4($sp)
    /* 0A4FD4 800F09F4 C7A000A4 */  lwc1        $f0, 0xA4($sp)
    /* 0A4FD8 800F09F8 C7A200B8 */  lwc1        $f2, 0xB8($sp)
  .L800F09FC:
    /* 0A4FDC 800F09FC 46003181 */  sub.s       $f6, $f6, $f0
    /* 0A4FE0 800F0A00 C7A000A8 */  lwc1        $f0, 0xA8($sp)
    /* 0A4FE4 800F0A04 00571021 */  addu        $v0, $v0, $s7
    /* 0A4FE8 800F0A08 46001081 */  sub.s       $f2, $f2, $f0
    /* 0A4FEC 800F0A0C 00021080 */  sll         $v0, $v0, 2
    /* 0A4FF0 800F0A10 03C28821 */  addu        $s1, $fp, $v0
    /* 0A4FF4 800F0A14 46044200 */  add.s       $f8, $f8, $f4
    /* 0A4FF8 800F0A18 E7A60074 */  swc1        $f6, 0x74($sp)
    /* 0A4FFC 800F0A1C E7A20078 */  swc1        $f2, 0x78($sp)
    /* 0A5000 800F0A20 E6280008 */  swc1        $f8, 0x8($s1)
    /* 0A5004 800F0A24 C7A20074 */  lwc1        $f2, 0x74($sp)
    /* 0A5008 800F0A28 46141082 */  mul.s       $f2, $f2, $f20
    /* 0A500C 800F0A2C C7A000A4 */  lwc1        $f0, 0xA4($sp)
    /* 0A5010 800F0A30 46020000 */  add.s       $f0, $f0, $f2
    /* 0A5014 800F0A34 E620000C */  swc1        $f0, 0xC($s1)
    /* 0A5018 800F0A38 C7A20078 */  lwc1        $f2, 0x78($sp)
    /* 0A501C 800F0A3C 46141082 */  mul.s       $f2, $f2, $f20
    /* 0A5020 800F0A40 C7A000A8 */  lwc1        $f0, 0xA8($sp)
    /* 0A5024 800F0A44 46020000 */  add.s       $f0, $f0, $f2
    /* 0A5028 800F0A48 E6200010 */  swc1        $f0, 0x10($s1)
    /* 0A502C 800F0A4C C7A40060 */  lwc1        $f4, 0x60($sp)
    /* 0A5030 800F0A50 C7AA0050 */  lwc1        $f10, 0x50($sp)
    /* 0A5034 800F0A54 460A2101 */  sub.s       $f4, $f4, $f10
    /* 0A5038 800F0A58 46142102 */  mul.s       $f4, $f4, $f20
    /* 0A503C 800F0A5C C7A20064 */  lwc1        $f2, 0x64($sp)
    /* 0A5040 800F0A60 C7A80054 */  lwc1        $f8, 0x54($sp)
    /* 0A5044 800F0A64 46081081 */  sub.s       $f2, $f2, $f8
    /* 0A5048 800F0A68 46141082 */  mul.s       $f2, $f2, $f20
    /* 0A504C 800F0A6C C7A00068 */  lwc1        $f0, 0x68($sp)
    /* 0A5050 800F0A70 C7A60058 */  lwc1        $f6, 0x58($sp)
    /* 0A5054 800F0A74 46060001 */  sub.s       $f0, $f0, $f6
    /* 0A5058 800F0A78 46140002 */  mul.s       $f0, $f0, $f20
    /* 0A505C 800F0A7C 46045280 */  add.s       $f10, $f10, $f4
    /* 0A5060 800F0A80 02A02021 */  addu        $a0, $s5, $zero
    /* 0A5064 800F0A84 46024200 */  add.s       $f8, $f8, $f2
    /* 0A5068 800F0A88 02C02821 */  addu        $a1, $s6, $zero
    /* 0A506C 800F0A8C 27A60090 */  addiu       $a2, $sp, 0x90
    /* 0A5070 800F0A90 46003180 */  add.s       $f6, $f6, $f0
    /* 0A5074 800F0A94 E7AA0080 */  swc1        $f10, 0x80($sp)
    /* 0A5078 800F0A98 E7A80084 */  swc1        $f8, 0x84($sp)
    /* 0A507C 800F0A9C 0C03C04D */  jal         func_800F0134
    /* 0A5080 800F0AA0 E7A60088 */   swc1       $f6, 0x88($sp)
    /* 0A5084 800F0AA4 C6800000 */  lwc1        $f0, 0x0($s4)
    /* 0A5088 800F0AA8 C7A200A0 */  lwc1        $f2, 0xA0($sp)
    /* 0A508C 800F0AAC 46020001 */  sub.s       $f0, $f0, $f2
    /* 0A5090 800F0AB0 C7AA0090 */  lwc1        $f10, 0x90($sp)
    /* 0A5094 800F0AB4 C7A200A4 */  lwc1        $f2, 0xA4($sp)
    /* 0A5098 800F0AB8 460A0282 */  mul.s       $f10, $f0, $f10
    /* 0A509C 800F0ABC E7A00070 */  swc1        $f0, 0x70($sp)
    /* 0A50A0 800F0AC0 C6800004 */  lwc1        $f0, 0x4($s4)
    /* 0A50A4 800F0AC4 46020001 */  sub.s       $f0, $f0, $f2
    /* 0A50A8 800F0AC8 C7AC0094 */  lwc1        $f12, 0x94($sp)
    /* 0A50AC 800F0ACC 460C0302 */  mul.s       $f12, $f0, $f12
    /* 0A50B0 800F0AD0 E7A00074 */  swc1        $f0, 0x74($sp)
    /* 0A50B4 800F0AD4 C6880008 */  lwc1        $f8, 0x8($s4)
    /* 0A50B8 800F0AD8 C7A000A8 */  lwc1        $f0, 0xA8($sp)
    /* 0A50BC 800F0ADC 46004201 */  sub.s       $f8, $f8, $f0
    /* 0A50C0 800F0AE0 C7A60098 */  lwc1        $f6, 0x98($sp)
    /* 0A50C4 800F0AE4 46064182 */  mul.s       $f6, $f8, $f6
    /* 0A50C8 800F0AE8 C7B800C0 */  lwc1        $f24, 0xC0($sp)
    /* 0A50CC 800F0AEC 461AC001 */  sub.s       $f0, $f24, $f26
    /* 0A50D0 800F0AF0 46140002 */  mul.s       $f0, $f0, $f20
    /* 0A50D4 800F0AF4 C7B800C4 */  lwc1        $f24, 0xC4($sp)
    /* 0A50D8 800F0AF8 461EC101 */  sub.s       $f4, $f24, $f30
    /* 0A50DC 800F0AFC 46142102 */  mul.s       $f4, $f4, $f20
    /* 0A50E0 800F0B00 C7B800C8 */  lwc1        $f24, 0xC8($sp)
    /* 0A50E4 800F0B04 461CC081 */  sub.s       $f2, $f24, $f28
    /* 0A50E8 800F0B08 46141082 */  mul.s       $f2, $f2, $f20
    /* 0A50EC 800F0B0C 460C5280 */  add.s       $f10, $f10, $f12
    /* 0A50F0 800F0B10 46065400 */  add.s       $f16, $f10, $f6
    /* 0A50F4 800F0B14 4600D000 */  add.s       $f0, $f26, $f0
    /* 0A50F8 800F0B18 4604F100 */  add.s       $f4, $f30, $f4
    /* 0A50FC 800F0B1C E7A80078 */  swc1        $f8, 0x78($sp)
    /* 0A5100 800F0B20 4602E080 */  add.s       $f2, $f28, $f2
    /* 0A5104 800F0B24 E6100068 */  swc1        $f16, 0x68($s0)
    /* 0A5108 800F0B28 E6200020 */  swc1        $f0, 0x20($s1)
    /* 0A510C 800F0B2C 46160032 */  c.eq.s      $f0, $f22
    /* 0A5110 800F0B30 E6240024 */  swc1        $f4, 0x24($s1)
    /* 0A5114 800F0B34 45000025 */  bc1f        .L800F0BCC
    /* 0A5118 800F0B38 E6220028 */   swc1       $f2, 0x28($s1)
    /* 0A511C 800F0B3C 46002006 */  mov.s       $f0, $f4
    /* 0A5120 800F0B40 46160032 */  c.eq.s      $f0, $f22
    /* 0A5124 800F0B44 00000000 */  nop
    /* 0A5128 800F0B48 45000020 */  bc1f        .L800F0BCC
    /* 0A512C 800F0B4C 02201021 */   addu       $v0, $s1, $zero
    /* 0A5130 800F0B50 4600B186 */  mov.s       $f6, $f22
    /* 0A5134 800F0B54 3C01800E */  lui         $at, %hi(T_FLT_800E6FA4)
    /* 0A5138 800F0B58 C4286FA4 */  lwc1        $f8, %lo(T_FLT_800E6FA4)($at)
  .L800F0B5C:
    /* 0A513C 800F0B5C C4400028 */  lwc1        $f0, 0x28($v0)
    /* 0A5140 800F0B60 46060032 */  c.eq.s      $f0, $f6
    /* 0A5144 800F0B64 00000000 */  nop
    /* 0A5148 800F0B68 45000018 */  bc1f        .L800F0BCC
    /* 0A514C 800F0B6C 00000000 */   nop
    /* 0A5150 800F0B70 4608A501 */  sub.s       $f20, $f20, $f8
    /* 0A5154 800F0B74 C7B800C0 */  lwc1        $f24, 0xC0($sp)
    /* 0A5158 800F0B78 461AC001 */  sub.s       $f0, $f24, $f26
    /* 0A515C 800F0B7C 46140002 */  mul.s       $f0, $f0, $f20
    /* 0A5160 800F0B80 C7B800C4 */  lwc1        $f24, 0xC4($sp)
    /* 0A5164 800F0B84 461EC101 */  sub.s       $f4, $f24, $f30
    /* 0A5168 800F0B88 46142102 */  mul.s       $f4, $f4, $f20
    /* 0A516C 800F0B8C C7B800C8 */  lwc1        $f24, 0xC8($sp)
    /* 0A5170 800F0B90 461CC081 */  sub.s       $f2, $f24, $f28
    /* 0A5174 800F0B94 46141082 */  mul.s       $f2, $f2, $f20
    /* 0A5178 800F0B98 4600D000 */  add.s       $f0, $f26, $f0
    /* 0A517C 800F0B9C 4604F100 */  add.s       $f4, $f30, $f4
    /* 0A5180 800F0BA0 4602E080 */  add.s       $f2, $f28, $f2
    /* 0A5184 800F0BA4 E4400020 */  swc1        $f0, 0x20($v0)
    /* 0A5188 800F0BA8 46060032 */  c.eq.s      $f0, $f6
    /* 0A518C 800F0BAC E4440024 */  swc1        $f4, 0x24($v0)
    /* 0A5190 800F0BB0 45000006 */  bc1f        .L800F0BCC
    /* 0A5194 800F0BB4 E4420028 */   swc1       $f2, 0x28($v0)
    /* 0A5198 800F0BB8 46002006 */  mov.s       $f0, $f4
    /* 0A519C 800F0BBC 46060032 */  c.eq.s      $f0, $f6
    /* 0A51A0 800F0BC0 00000000 */  nop
    /* 0A51A4 800F0BC4 4501FFE5 */  bc1t        .L800F0B5C
    /* 0A51A8 800F0BC8 00000000 */   nop
  .L800F0BCC:
    /* 0A51AC 800F0BCC 9243001A */  lbu         $v1, 0x1A($s2)
    /* 0A51B0 800F0BD0 9262001A */  lbu         $v0, 0x1A($s3)
    /* 0A51B4 800F0BD4 00431023 */  subu        $v0, $v0, $v1
    /* 0A51B8 800F0BD8 44821000 */  mtc1        $v0, $f2
    /* 0A51BC 800F0BDC 468010A0 */  cvt.s.w     $f2, $f2
    /* 0A51C0 800F0BE0 46141082 */  mul.s       $f2, $f2, $f20
    /* 0A51C4 800F0BE4 44830000 */  mtc1        $v1, $f0
    /* 0A51C8 800F0BE8 46800020 */  cvt.s.w     $f0, $f0
    /* 0A51CC 800F0BEC 46020000 */  add.s       $f0, $f0, $f2
    /* 0A51D0 800F0BF0 3C01800E */  lui         $at, %hi(T_FLT_800E6FA8)
    /* 0A51D4 800F0BF4 C4246FA8 */  lwc1        $f4, %lo(T_FLT_800E6FA8)($at)
    /* 0A51D8 800F0BF8 46040002 */  mul.s       $f0, $f0, $f4
    /* 0A51DC 800F0BFC E7C0007C */  swc1        $f0, 0x7C($fp)
    /* 0A51E0 800F0C00 9243001B */  lbu         $v1, 0x1B($s2)
    /* 0A51E4 800F0C04 9262001B */  lbu         $v0, 0x1B($s3)
    /* 0A51E8 800F0C08 00431023 */  subu        $v0, $v0, $v1
    /* 0A51EC 800F0C0C 44821000 */  mtc1        $v0, $f2
    /* 0A51F0 800F0C10 468010A0 */  cvt.s.w     $f2, $f2
    /* 0A51F4 800F0C14 46141082 */  mul.s       $f2, $f2, $f20
    /* 0A51F8 800F0C18 44830000 */  mtc1        $v1, $f0
    /* 0A51FC 800F0C1C 46800020 */  cvt.s.w     $f0, $f0
    /* 0A5200 800F0C20 46020000 */  add.s       $f0, $f0, $f2
    /* 0A5204 800F0C24 46040002 */  mul.s       $f0, $f0, $f4
    /* 0A5208 800F0C28 E7C00078 */  swc1        $f0, 0x78($fp)
    /* 0A520C 800F0C2C C7A00020 */  lwc1        $f0, 0x20($sp)
    /* 0A5210 800F0C30 C7A20010 */  lwc1        $f2, 0x10($sp)
