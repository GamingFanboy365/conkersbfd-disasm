OUTPUT_ARCH(powerpc:common)
ENTRY(entry)
SECTIONS
{
  . = 0x81200000;
  .all : { *(.entry) *(.text*) *(.rodata* .sdata2* .data* .sdata*) *(.sbss* .bss* COMMON) . = ALIGN(32); }
  /DISCARD/ : { *(.comment .eh_frame .gnu.attributes .note*) }
}
