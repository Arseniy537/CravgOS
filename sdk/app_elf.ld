/* sdk/app_elf.ld - скрипт линковки Linux ELF64 ET_DYN (-pie) для нативных C/C++ приложений CravgOS */
ENTRY(_cravg_start)
SECTIONS
{
    . = 0x1000;
    .text : { *(.text*) }
    .rodata : {
        *(.rodata*)
        . = ALIGN(8);
        __cravg_ctors_start = .;
        KEEP(*(SORT(.init_array*)))
        KEEP(*(SORT(.ctors*)))
        __cravg_ctors_end = .;
    }
    .rela.dyn : { *(.rela.dyn*) }
    .dynamic  : { *(.dynamic) }
    .got      : { *(.got*) }
    .data     : { *(.data*) }
    .bss      : { *(.bss*) *(COMMON) }
    /DISCARD/ : { *(.eh_frame*) *(.comment*) *(.note*) }
}
