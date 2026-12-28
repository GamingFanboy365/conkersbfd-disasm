OUTPUT_ARCH(powerpc:common)
ENTRY(_start)
SECTIONS
{
  . = 0x80003100;
  .all : { *(.start) *(.text*) *(.rodata* .sdata2* .data* .sdata*) . = ALIGN(32); }
  payload = .;
  /* above the largest packed program, below the unpacked one */
  .bss 0x803E0000 (NOLOAD) : { bss_start = .; *(.sbss* .bss* COMMON) bss_end = .; . = ALIGN(16); . += 0x2000; stack_top = .; }
  /DISCARD/ : { *(.comment .eh_frame .gnu.attributes .note*) }
}
