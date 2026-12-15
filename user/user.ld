OUTPUT_ARCH( "riscv" )
ENTRY( _main )

/* 用 PHDRS 把代码段设为只读可执行(R|X)，数据段设为可读写(R|W)，
 * 避免 GNU 工具链把它们合并成一个可写的 RWE 段。 */
PHDRS {
  text PT_LOAD FLAGS(5); /* 可读 | 可执行 */
  data PT_LOAD FLAGS(6); /* 可读 | 可写 */
}

SECTIONS
{
 . = 0x0;
 
  .text : {
    *(.text .text.*)
  } :text

  .rodata : {
    . = ALIGN(16);
    *(.srodata .srodata.*) /* do not need to distinguish this from .rodata */
    . = ALIGN(16);
    *(.rodata .rodata.*)
  } :text

  /* xv6 的 exec() 要求每个 LOAD 段的起始地址按页对齐。 */
  . = ALIGN(0x1000);

  .data : {
    . = ALIGN(16);
    *(.sdata .sdata.*) /* do not need to distinguish this from .data */
    . = ALIGN(16);
    *(.data .data.*)
  } :data

  .bss : {
    . = ALIGN(16);
    *(.sbss .sbss.*) /* do not need to distinguish this from .bss */
    . = ALIGN(16);
    *(.bss .bss.*)
  } :data

  PROVIDE(end = .);
}
