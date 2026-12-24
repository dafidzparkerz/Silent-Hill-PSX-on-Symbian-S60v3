/* everything: the code between two marks. Constants of the system layer lie with it */
SECTIONS {
  .text : { st_c0 = .; *(.text) *(.text.*) *(.rodata) *(.rodata.*) . = ALIGN(4); st_c1 = .; }
  .data : { *(.data) *(.data.*) }
  .bss : { *(.bss) *(.bss.*) *(COMMON) }
}
