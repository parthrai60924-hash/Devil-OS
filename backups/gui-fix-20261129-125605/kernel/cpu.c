
#include <stdint.h>

#include "cpu.h"
#include "serial.h"

static char vendor[13];
static char brand[49];

static uint32_t logical_processors = 1;
static int detected = 0;

static void cpuid(uint32_t leaf,
                  uint32_t *a,
                  uint32_t *b,
                  uint32_t *c,
                  uint32_t *d)
{
    __asm__ volatile (
        "cpuid"
        : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d)
        : "a"(leaf), "c"(0)
    );
}

static void cpu_detect(void)
{
    if (detected)
        return;

    uint32_t a, b, c, d;
    uint32_t max_basic_leaf;
    uint32_t max_extended_leaf;

    cpuid(0, &max_basic_leaf, &b, &c, &d);

    vendor[0]  = (char)b;
    vendor[1]  = (char)(b >> 8);
    vendor[2]  = (char)(b >> 16);
    vendor[3]  = (char)(b >> 24);

    vendor[4]  = (char)d;
    vendor[5]  = (char)(d >> 8);
    vendor[6]  = (char)(d >> 16);
    vendor[7]  = (char)(d >> 24);

    vendor[8]  = (char)c;
    vendor[9]  = (char)(c >> 8);
    vendor[10] = (char)(c >> 16);
    vendor[11] = (char)(c >> 24);
    vendor[12] = '\0';

    cpuid(1, &a, &b, &c, &d);

    if (max_basic_leaf >= 1) {
        uint32_t count = (b >> 16) & 0xFF;

        if (count > 0)
            logical_processors = count;
    }

    cpuid(0x80000000, &max_extended_leaf, &b, &c, &d);

    if (max_extended_leaf >= 0x80000004) {
        uint32_t *words = (uint32_t *)brand;

        for (uint32_t leaf = 0; leaf < 3; leaf++) {
            cpuid(0x80000002 + leaf, &a, &b, &c, &d);

            words[leaf * 4]     = a;
            words[leaf * 4 + 1] = b;
            words[leaf * 4 + 2] = c;
            words[leaf * 4 + 3] = d;
        }

        brand[48] = '\0';

        for (int i = 47; i >= 0; i--) {
            if (brand[i] == ' ' || brand[i] == '\0')
                brand[i] = '\0';
            else
                break;
        }
    } else {
        const char *unknown = "CPU BRAND UNKNOWN";

        for (int i = 0; unknown[i]; i++)
            brand[i] = unknown[i];

        brand[48] = '\0';
    }

    detected = 1;
}

const char *cpu_get_vendor(void)
{
    cpu_detect();
    return vendor;
}

const char *cpu_get_brand(void)
{
    cpu_detect();
    return brand;
}

uint32_t cpu_get_logical_processors(void)
{
    cpu_detect();
    return logical_processors;
}

void cpu_print_vendor(void)
{
    cpu_detect();

    serial_print("CPU vendor: ");
    serial_print(vendor);
    serial_print("\r\n");

    serial_print("CPU model: ");
    serial_print(brand);
    serial_print("\r\n");
}
