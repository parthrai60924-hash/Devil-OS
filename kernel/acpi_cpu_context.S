.text
.global acpi_cpu_capture
.type acpi_cpu_capture,@function
acpi_cpu_capture:
    movq %rbx,0(%rdi)
    movq %rbp,8(%rdi)
    movq %r12,16(%rdi)
    movq %r13,24(%rdi)
    movq %r14,32(%rdi)
    movq %r15,40(%rdi)
    leaq 8(%rsp),%rax
    movq %rax,48(%rdi)
    movq (%rsp),%rax
    movq %rax,56(%rdi)
    xorl %eax,%eax
    ret
.size acpi_cpu_capture,.-acpi_cpu_capture
.global acpi_cpu_restore
.type acpi_cpu_restore,@function
acpi_cpu_restore:
    movl %esi,%eax
    testl %eax,%eax
    jne 1f
    incl %eax
1:
    movq 56(%rdi),%rdx
    movq 0(%rdi),%rbx
    movq 8(%rdi),%rbp
    movq 16(%rdi),%r12
    movq 24(%rdi),%r13
    movq 32(%rdi),%r14
    movq 40(%rdi),%r15
    movq 48(%rdi),%rsp
    jmp *%rdx
.size acpi_cpu_restore,.-acpi_cpu_restore
.section .note.GNU-stack,"",@progbits
