SECTIONS {
  .text 0 : { *(.text .text.*) }
  .rodata 0 : { *(.rodata .rodata.*) }
  .data 0 : { *(.data .data.*) }
  .bss 0 : { *(.bss .bss.* COMMON) }
  .init_array 0 : { *(.init_array .init_array.*) }
  /DISCARD/ : { *(.fini_array* .ARM.exidx* .ARM.extab* .comment .note* .ARM.attributes) }
}
