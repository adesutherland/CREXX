/* QEMU riscv32 -M virt -bios none (XIP ROM @ 0x80000000, 64 KiB SRAM @ 0x80040000) */
ENTRY(_start)

MEMORY
{
  ROM  (rx)  : ORIGIN = 0x80000000, LENGTH = 256K
  SRAM (rwx) : ORIGIN = 0x80040000, LENGTH = 64K
}

SECTIONS
{
  .text :
  {
    KEEP(*(.init))
    *(.text*)
    *(.rodata*)
    *(.srodata*)
    . = ALIGN(8);
    _etext = .;
  } > ROM

  .data : AT(_etext)
  {
    _sdata = .;
    *(.data*)
    *(.sdata*)
    . = ALIGN(8);
    _edata = .;
  } > SRAM

  .bss (NOLOAD) :
  {
    _sbss = .;
    *(.bss*)
    *(.sbss*)
    *(COMMON)
    . = ALIGN(8);
    _ebss = .;
  } > SRAM

  _stack_top = ORIGIN(SRAM) + LENGTH(SRAM);
}
