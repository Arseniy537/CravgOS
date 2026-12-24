/* sdk/app_pe.ld - скрипт линковки MinGW PE32+ -> конвертируется tools/mkelf.py в ELF64 ET_DYN */
ENTRY(_cravg_start)
SECTIONS
{
    . = __image_base__ + SIZEOF_HEADERS;
    . = ALIGN(__section_alignment__);
    .text BLOCK(__section_alignment__) : {
        *(.text*)
    }
    .rdata BLOCK(__section_alignment__) : {
        *(.rdata*)
        *(.rodata*)
        . = ALIGN(8);
        __cravg_ctors_start = .;
        KEEP(*(SORT(.ctors*)))
        KEEP(*(SORT(.init_array*)))
        __cravg_ctors_end = .;
    }
    .data BLOCK(__section_alignment__) : {
        *(.data*)
    }
    .bss BLOCK(__section_alignment__) : {
        *(.bss*)
        *(COMMON)
    }
    .reloc BLOCK(__section_alignment__) : {
        *(.reloc)
    }
    /DISCARD/ : {
        *(.eh_frame*)
        *(.pdata*)
        *(.xdata*)
        *(.comment*)
        *(.note*)
        *(.drectve*)
    }
}
