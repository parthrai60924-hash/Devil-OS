.text

.extern interrupt_handler
.extern timer_irq_handler

.macro ISR_NOERR n
.global isr\n
isr\n:
    pushq $0
    pushq $\n
    jmp isr_common
.endm

.macro ISR_ERR n
.global isr\n
isr\n:
    pushq $\n
    jmp isr_common
.endm

ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR   8
ISR_NOERR 9
ISR_ERR   10
ISR_ERR   11
ISR_ERR   12
ISR_ERR   13
ISR_ERR   14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR   17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_ERR   21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_ERR   29
ISR_ERR   30
ISR_NOERR 31

.global isr_common
isr_common:
    cld

    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %rbp
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    movq %rsp, %r12
    movq 120(%r12), %rdi
    movq 128(%r12), %rsi
    movq 136(%r12), %rdx

    /* Only recover GP(0) at our exact guarded RDMSR/WRMSR instructions. */
    cmpq $13, %rdi
    jne 1f
    testq %rsi, %rsi
    jne 1f
    leaq .Lsafe_rdmsr_instruction(%rip), %rax
    cmpq %rax, %rdx
    jne 3f
    leaq .Lsafe_rdmsr_failed(%rip), %rax
    movq %rax, 136(%r12)
    jmp 2f
3:
    leaq .Lsafe_wrmsr_instruction(%rip), %rax
    cmpq %rax, %rdx
    jne 1f
    leaq .Lsafe_wrmsr_failed(%rip), %rax
    movq %rax, 136(%r12)
    jmp 2f
1:
    andq $-16, %rsp
    call interrupt_handler
2:

    movq %r12, %rsp

    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rbp
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax

    addq $16, %rsp
    iretq

.global irq0_stub
irq0_stub:
    cld

    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %rbp
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15

    movq %rsp, %rdi

    andq $-16, %rsp
    call timer_irq_handler

    /* RAX contains the selected task's saved interrupt frame. */
    movq %rax, %rsp

    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rbp
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax

    iretq

.global apic_spurious_stub
apic_spurious_stub:
    iretq

/* int x86_read_msr_safe(uint32_t number, uint64_t *out) */
.global x86_read_msr_safe
x86_read_msr_safe:
    testq %rsi, %rsi
    jz .Lsafe_rdmsr_failed
    movl %edi, %ecx
.Lsafe_rdmsr_instruction:
    rdmsr
    shlq $32, %rdx
    orq %rdx, %rax
    movq %rax, (%rsi)
    movl $1, %eax
    ret
.Lsafe_rdmsr_failed:
    xorl %eax, %eax
    ret

/* Fault-guarded HWP request write. Caller checks hardware capability. */
.global x86_write_hwp_request_safe
x86_write_hwp_request_safe:
    movl $0x774, %ecx
    jmp .Lsafe_wrmsr_value

/* Same fault fixup, fixed AMD CPPC request MSR (not a general writer). */
.global x86_write_amd_cppc_request_safe
x86_write_amd_cppc_request_safe:
    movl $0xc00102b3, %ecx
    jmp .Lsafe_wrmsr_value

/* Fixed legacy P-state command register, not a P-state definition writer. */
.global x86_write_amd_pstate_safe
x86_write_amd_pstate_safe:
    movl $0xc0010062, %ecx
.Lsafe_wrmsr_value:
    movl %edi, %eax
    movq %rdi, %rdx
    shrq $32, %rdx
.Lsafe_wrmsr_instruction:
    wrmsr
    movl $1, %eax
    ret
.Lsafe_wrmsr_failed:
    xorl %eax, %eax
    ret

/* AP local timer: preserve the same frame layout as the BSP scheduler. */
.extern power_ap_timer_tick
.global power_ap_timer_stub
power_ap_timer_stub:
    cld
    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %rbp
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp,%rdi
    andq $-16,%rsp
    call power_ap_timer_tick
    movq %rax,%rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rbp
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax
    iretq

.section .note.GNU-stack,"",@progbits
