ENTRY(Reset_Handler)

MEMORY
{
    FLASH (rx) : ORIGIN = 0x08008400, LENGTH = 0x26C00
    RAM (rwx)  : ORIGIN = 0x20000000, LENGTH = 0xFFF0
}

_estack = ORIGIN(RAM) + LENGTH(RAM);

PHDRS
{
    flash PT_LOAD FLAGS(5);
    ram PT_LOAD FLAGS(6);
}

SECTIONS
{
    .isr_vector : { KEEP(*(.isr_vector)) } > FLASH :flash
    .text : { *(.text*) *(.rodata*) KEEP(*(.init)) KEEP(*(.fini)) } > FLASH :flash
    .ARM.extab : { *(.ARM.extab*) } > FLASH :flash
    .ARM.exidx : { __exidx_start = .; *(.ARM.exidx*) __exidx_end = .; } > FLASH :flash

    .preinit_array :
    {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        KEEP(*(.preinit_array*))
        PROVIDE_HIDDEN(__preinit_array_end = .);
    } > FLASH :flash

    .init_array :
    {
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(SORT(.init_array.*)))
        KEEP(*(.init_array))
        PROVIDE_HIDDEN(__init_array_end = .);
    } > FLASH :flash

    .fini_array :
    {
        PROVIDE_HIDDEN(__fini_array_start = .);
        KEEP(*(SORT(.fini_array.*)))
        KEEP(*(.fini_array))
        PROVIDE_HIDDEN(__fini_array_end = .);
    } > FLASH :flash

    .dmk_hooks :
    {
        . = ALIGN(4);
        __start_dmk_hooks = .;
        KEEP(*(dmk_hooks .dmk_hooks*))
        __stop_dmk_hooks = .;
    } > FLASH :flash

    .data :
    {
        . = ALIGN(4);
        _sdata = .;
        *(.data* .RamFunc*)
        . = ALIGN(4);
        _edata = .;
    } > RAM AT> FLASH :ram
    _sidata = LOADADDR(.data);

    .bss (NOLOAD) :
    {
        . = ALIGN(4);
        _sbss = .;
        *(.bss* COMMON)
        . = ALIGN(8);
        _ebss = .;
        _end = .;
        end = .;
    } > RAM :ram

    ASSERT(_estack - _ebss >= 2048, "Insufficient main stack space")
}
