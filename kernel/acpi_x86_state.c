#include "acpi_resume.h"
_Static_assert(sizeof(acpi_x86_descriptor)==10,"x86 descriptor table operand");
static int interrupts_disabled(void){uint64_t r;__asm__ volatile("pushfq; popq %0":"=r"(r));return !(r&(1u<<9));}
int acpi_x86_capture(acpi_x86_state *s){
    if(!s||!interrupts_disabled())return 0;
    __asm__ volatile("mov %%cr0,%0":"=r"(s->cr0));
    __asm__ volatile("mov %%cr3,%0":"=r"(s->cr3));
    __asm__ volatile("mov %%cr4,%0":"=r"(s->cr4));
    __asm__ volatile("sgdt %0":"=m"(s->gdtr));
    __asm__ volatile("sidt %0":"=m"(s->idtr));
    return 1;
}
int acpi_x86_restore_tables(const acpi_x86_state *s){
    if(!s||!interrupts_disabled()||!s->gdtr.base||!s->idtr.base||s->gdtr.limit<23||s->idtr.limit<15)return 0;
    uint64_t cr0,cr3,cr4;__asm__ volatile("mov %%cr0,%0":"=r"(cr0));__asm__ volatile("mov %%cr3,%0":"=r"(cr3));__asm__ volatile("mov %%cr4,%0":"=r"(cr4));
    /* Do not change paging modes on an unverified wake path. */
    if(cr0!=s->cr0||cr3!=s->cr3||cr4!=s->cr4)return 0;
    __asm__ volatile("lgdt %0; lidt %1"::"m"(s->gdtr),"m"(s->idtr):"memory");
    return 1;
}
