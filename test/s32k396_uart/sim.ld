/* 仅供模拟器加载。已初始化数据直接置于模拟器可写的映像区，不能用作芯片链接脚本。 */
PHDRS
{
    code PT_LOAD FLAGS(5);
    data PT_LOAD FLAGS(6);
    ram PT_LOAD FLAGS(6);
    dma PT_LOAD FLAGS(6);
}
SECTIONS
{
    . = 0x00400000;
    .text : { *(.text*) *(.rodata*) } :code
    .ARM.exidx : { *(.ARM.exidx*) } :code
    .data : { *(.data*) } :data
    .bss 0x20400000 (NOLOAD) : { *(.bss*) *(COMMON) end = .; } :ram
    .noncached 0x20460000 (NOLOAD) : { KEEP(*(.mcal_bss_no_cacheable*)) } :dma
}
