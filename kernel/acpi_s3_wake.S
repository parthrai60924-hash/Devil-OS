/* Position-independent template; patched by acpi_s3_build. Not executed
 * automatically. Firmware supplies real mode and A20. */
.section .rodata.acpi_wake,"a",@progbits
.code16
.global acpi_wake_start,acpi_wake_end,acpi_wake_seg,acpi_wake_gdtbase,acpi_wake_gdt,acpi_wake_jump,acpi_wake_long,acpi_wake_cr3,acpi_wake_stack,acpi_wake_entry
acpi_wake_start:
    cli
    cld
    .byte 0xea
    .word .Lnormalized-acpi_wake_start
acpi_wake_seg: .word 0
.Lnormalized:
    movw %cs,%ax
    movw %ax,%ds
    lgdtl .Lgdtr-acpi_wake_start
    movl $0x20,%eax
    movl %eax,%cr4
    movl acpi_wake_cr3-acpi_wake_start,%eax
    movl %eax,%cr3
    movl $0xc0000080,%ecx
    rdmsr
    orl $0x100,%eax
    wrmsr
    movl %cr0,%eax
    orl $0x80000001,%eax
    movl %eax,%cr0
    .byte 0x66,0xea
acpi_wake_jump: .long 0
    .word 8
.code64
acpi_wake_long:
    movw $16,%ax
    movw %ax,%ds
    movw %ax,%es
    movw %ax,%ss
    movq acpi_wake_stack(%rip),%rsp
    xorq %rbp,%rbp
    movq acpi_wake_entry(%rip),%rax
    /* Entry is a no-return assembly restore routine, not a C call. */
    jmp *%rax
.p2align 3
acpi_wake_gdt:
    .quad 0,0x00af9a000000ffff,0x00cf92000000ffff
.Lgdt_end:
.Lgdtr:
    .word .Lgdt_end-acpi_wake_gdt-1
acpi_wake_gdtbase: .long 0
acpi_wake_cr3: .long 0
acpi_wake_stack: .quad 0
acpi_wake_entry: .quad 0
acpi_wake_end:
.section .note.GNU-stack,"",@progbits
