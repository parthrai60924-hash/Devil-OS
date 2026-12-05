

#include <stdint.h>

#include "interrupts.h"
#include "serial.h"

#define IDT_ENTRIES 256
#define IRQ0_VECTOR 32

struct idt_entry {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t ist;
    uint8_t attributes;
    uint16_t offset_middle;
    uint32_t offset_high;
    uint32_t reserved;
} __attribute__((packed));

struct idt_pointer {
    uint16_t limit;
    uint64_t base;
} __attribute__((packed));

static struct idt_entry idt[IDT_ENTRIES];
static struct idt_pointer idtr;

/* IDT installation status */
static volatile int idt_ready = 0;

#define DECLARE_ISR(n) extern void isr##n(void)

DECLARE_ISR(0);
DECLARE_ISR(1);
DECLARE_ISR(2);
DECLARE_ISR(3);
DECLARE_ISR(4);
DECLARE_ISR(5);
DECLARE_ISR(6);
DECLARE_ISR(7);
DECLARE_ISR(8);
DECLARE_ISR(9);
DECLARE_ISR(10);
DECLARE_ISR(11);
DECLARE_ISR(12);
DECLARE_ISR(13);
DECLARE_ISR(14);
DECLARE_ISR(15);
DECLARE_ISR(16);
DECLARE_ISR(17);
DECLARE_ISR(18);
DECLARE_ISR(19);
DECLARE_ISR(20);
DECLARE_ISR(21);
DECLARE_ISR(22);
DECLARE_ISR(23);
DECLARE_ISR(24);
DECLARE_ISR(25);
DECLARE_ISR(26);
DECLARE_ISR(27);
DECLARE_ISR(28);
DECLARE_ISR(29);
DECLARE_ISR(30);
DECLARE_ISR(31);

extern void irq0_stub(void);

static void (*const exception_handlers[32])(void) = {
    isr0, isr1, isr2, isr3,
    isr4, isr5, isr6, isr7,
    isr8, isr9, isr10, isr11,
    isr12, isr13, isr14, isr15,
    isr16, isr17, isr18, isr19,
    isr20, isr21, isr22, isr23,
    isr24, isr25, isr26, isr27,
    isr28, isr29, isr30, isr31
};

static void idt_set_gate(uint8_t vector,
                         uint64_t handler,
                         uint16_t selector)
{
    idt[vector].offset_low = (uint16_t)handler;
    idt[vector].selector = selector;
    idt[vector].ist = 0;
    idt[vector].attributes = 0x8E;
    idt[vector].offset_middle = (uint16_t)(handler >> 16);
    idt[vector].offset_high = (uint32_t)(handler >> 32);
    idt[vector].reserved = 0;
}

static void print_number(uint64_t number)
{
    char buffer[21];
    uint32_t length = 0;

    if (number == 0) {
        serial_print("0");
        return;
    }

    while (number > 0 && length < sizeof(buffer)) {
        buffer[length++] = (char)('0' + number % 10);
        number /= 10;
    }

    while (length > 0)
        serial_write_char(buffer[--length]);
}


static void print_hex64(uint64_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    char buffer[16];

    for (int i = 15; i >= 0; i--) {
        buffer[i] = digits[value & 0xF];
        value >>= 4;
    }

    serial_print("0x");
    for (int i = 0; i < 16; i++)
        serial_write_char(buffer[i]);
}

void interrupts_init(void)
{
    uint16_t code_selector;

    __asm__ volatile ("cli");

    __asm__ volatile ("mov %%cs, %0"
                      : "=r"(code_selector));

    for (uint32_t i = 0; i < IDT_ENTRIES; i++) {
        idt[i].offset_low = 0;
        idt[i].selector = 0;
        idt[i].ist = 0;
        idt[i].attributes = 0;
        idt[i].offset_middle = 0;
        idt[i].offset_high = 0;
        idt[i].reserved = 0;
    }

    for (uint32_t i = 0; i < 32; i++) {
        idt_set_gate((uint8_t)i,
                     (uint64_t)exception_handlers[i],
                     code_selector);
    }

    idt_set_gate(IRQ0_VECTOR,
                 (uint64_t)irq0_stub,
                 code_selector);

    uint64_t irq0_address =
        (uint64_t)idt[IRQ0_VECTOR].offset_low |
        ((uint64_t)idt[IRQ0_VECTOR].offset_middle << 16) |
        ((uint64_t)idt[IRQ0_VECTOR].offset_high << 32);

    serial_print("IDT DEBUG: irq0_stub address = ");
    print_hex64((uint64_t)irq0_stub);
    serial_print("\r\n");

    serial_print("IDT DEBUG: IRQ0 gate address = ");
    print_hex64(irq0_address);
    serial_print("\r\n");

    serial_print("IDT DEBUG: IRQ0 selector = ");
    print_hex64(idt[IRQ0_VECTOR].selector);
    serial_print("\r\n");

    serial_print("IDT DEBUG: IRQ0 attributes = ");
    print_hex64(idt[IRQ0_VECTOR].attributes);
    serial_print("\r\n");

    idtr.limit = sizeof(idt) - 1;
    idtr.base = (uint64_t)&idt[0];

    __asm__ volatile ("lidt %0" : : "m"(idtr));

    /* Mark the IDT as installed after loading IDTR. */
    idt_ready = 1;

    serial_print("IDT: 256 entries cleared\r\n");
    serial_print("IDT: 32 CPU exception gates installed\r\n");
    serial_print("IDT: PIT IRQ0 gate installed at vector 32\r\n");
}

int interrupts_is_ready(void)
{
    return idt_ready;
}

void interrupt_handler(uint64_t vector)
{
    __asm__ volatile ("cli");

    serial_print("\r\n");
    serial_print("DEVIL OS: CPU EXCEPTION\r\n");
    uint64_t fault_address;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(fault_address));

    serial_print("\r\nFAULT CR2: ");
    print_hex64(fault_address);
    serial_print("\r\n");

    serial_print("Exception vector: ");
    print_number(vector);
    serial_print("\r\nKernel halted for safety.\r\n");

    for (;;)
        __asm__ volatile ("cli; hlt");
}
