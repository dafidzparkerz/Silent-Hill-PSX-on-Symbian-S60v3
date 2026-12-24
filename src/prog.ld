/* a screen or a map: its variables in one block, each where the original has it. The console has no write protection and the game does write into its constants: they go with the variables */
SECTIONS {
  .text : { *(.text) *(.text.*) }
  .data 0 : { @P@_data0 = .; @P@_orig = .;
@LAYOUT@
. = ALIGN(16); *(.rodata) *(.rodata.*) . = ALIGN(16); *(.data) *(.data.*) . = ALIGN(16); @P@_data1 = .; }
  .bss 0 : { . = ALIGN(32); @P@_bss0 = .; *(.bss) *(.bss.*) *(COMMON) . = ALIGN(16); @P@_bss1 = .; }
}
