/* the main program and the engine: the console's memory, with every variable at its place. What clang adds itself (constants of functions) follows after it */
SECTIONS {
  .text : { *(.text) *(.text.*) }
  .data 0 : { g_ram = .; @P@_orig = .;
@LAYOUT@
. = ALIGN(16); *(.rodata) *(.rodata.*) . = ALIGN(16); *(.data) *(.data.*) . = ALIGN(16); g_ramEnd = .; }
  .bss 0 : { *(.bss) *(.bss.*) *(COMMON) }
}
