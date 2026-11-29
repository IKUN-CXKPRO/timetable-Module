ENTRY(o66_stage1_entry)
SECTIONS {
  . = 0;
  .text : { *(.text.entry) *(.text .text.*) . = ALIGN(4); }
  .rodata : { *(.rodata .rodata.*) . = ALIGN(4); }
  .data : { *(.data .data.* .got .got.*) . = ALIGN(4); }
  .bss : { *(.bss .bss.* COMMON) }
  /DISCARD/ : { *(.ARM.exidx* .comment .note* .ARM.attributes) }
}
