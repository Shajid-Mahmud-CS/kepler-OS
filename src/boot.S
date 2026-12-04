/* boot.S - Multiboot header + entry point */
.section .multiboot
.align 4
.long 0x1BADB002                    /* magic */
.long 0x00000000                    /* flags */
.long -(0x1BADB002 + 0x00000000)   /* checksum */

.section .bss
.align 16
stack_bottom:
    .skip 16384                     /* 16KB stack */
stack_top:

.section .text
.global start
.extern kmain

start:
    cli                             /* disable interrupts */
    mov $stack_top, %esp           /* set up stack */

    /* Enable SSE. GCC compiles our memset/memcpy with SSE2 instructions
     * (movd/punpcklbw/pshufd), but the CPU powers up with SSE disabled, so
     * the first such instruction would raise #UD on real hardware or in QEMU.
     * CR4.OSFXSR | CR4.OSXMMEXCPT turns the XMM registers on. */
    mov %cr4, %eax
    or  $0x600, %eax
    mov %eax, %cr4
    mov %cr0, %eax
    and $0xFFFB, %eax              /* clear CR0.EM (bit 2): no x87 emulation */
    or  $0x2, %eax                 /* set   CR0.MP (bit 1): monitor coprocessor */
    mov %eax, %cr0

    /* Clear BSS section */
    mov $__bss_start, %edi
    mov $__bss_end, %ecx
    sub %edi, %ecx
    xor %al, %al
    rep stosb
    
    call kmain                      /* jump to C kernel */
    
.halt:
    cli
    hlt
    jmp .halt