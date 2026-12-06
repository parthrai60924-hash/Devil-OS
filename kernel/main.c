#include <stdint.h>
#include <limine.h>

#include "cpu.h"
#include "memory.h"
#include "framebuffer.h"
#include "serial.h"
#include "gui.h"
#include "keyboard.h"
#include "mouse.h"
#include "shell.h"
#include "interrupts.h"
#include "timer.h"
#include "ata.h"
#include "block_device.h"
#include "vfs.h"
#include "scheduler.h"
#include "boot_screen.h"
#include "network.h"
#include "audio.h"
#include "vga.h"
#include "virtio_gpu.h"
#include "gpu3d.h"
#include "soft3d.h"
#include "gpu_inventory.h"
#include "pci.h"
#include "xhci.h"
#include "ehci.h"
#include "ar9285.h"
#include "cpu_power.h"

__attribute__((used, section(".requests_start")))
static volatile uint64_t request_start_marker[4] = {
    0xf6b8f4b39de7d1ae,
    0xfab91a6940fcb9cf,
    0x785c6ed015d3e316,
    0x181e920a7852b9d9
};

__attribute__((used, section(".requests")))
static volatile uint64_t base_revision[3] = {
    0xf9562b2d5c95a6c8,
    0x6a7b384944536bdc,
    6
};

__attribute__((used, section(".requests_end")))
static volatile uint64_t request_end_marker[2] = {
    0xadc0e0531bb10d03,
    0x9572709f31764c62
};

static void print_number(uint64_t value)
{
    char buffer[24];
    char reverse[24];
    uint32_t length = 0;

    if (value == 0) {
        serial_print("0");
        return;
    }

    while (value && length < sizeof(reverse)) {
        reverse[length++] = (char)('0' + value % 10);
        value /= 10;
    }

    for (uint32_t i = 0; i < length; i++)
        buffer[i] = reverse[length - 1 - i];

    buffer[length] = '\0';
    serial_print(buffer);
}

__attribute__((used, section(".requests")))
static volatile struct limine_executable_cmdline_request boot_command_line = {
    .id = LIMINE_EXECUTABLE_CMDLINE_REQUEST_ID,
    .revision = 0
};

static int boot_option(const char *option)
{
    const char *command = boot_command_line.response ? boot_command_line.response->cmdline : 0;
    if (!command)
        return 0;
    unsigned i=0;
    while(option[i] && command[i]==option[i]) i++;
    return !option[i] && !command[i];
}

/* Give the artwork time to be seen, even if no timer ticks arrive. */
static void keep_splash_visible(uint64_t start)
{
    const uint64_t minimum_ticks = 150; /* 1.5 seconds at 100 Hz. */
    uint64_t last = timer_get_ticks();
    unsigned idle_polls = 0;
    while (last - start < minimum_ticks) {
        uint64_t now = timer_get_ticks();
        if (now != last) {
            last = now;
            idle_polls = 0;
            boot_screen_animate((unsigned)(now - start));
        } else if (++idle_polls == 5000000u) {
            serial_print("BOOT WARNING: PIT stalled while displaying splash.\r\n");
            break;
        }
        __asm__ volatile ("pause");
    }
}

void kernel_main(void)
{
    uint64_t last_reported_second = UINT64_MAX;

    serial_init();
    serial_print("\r\nDEVIL OS Alpha 1.6\r\n");

    if (base_revision[2] != 0) {
        serial_print("ERROR: Limine revision unavailable\r\n");
        for (;;)
            __asm__ volatile ("cli; hlt");
    }

    interrupts_init();

    if (!framebuffer_init()) {
        serial_print("ERROR: Framebuffer unavailable\r\n");
        for (;;)
            __asm__ volatile ("cli; hlt");
    }

    boot_screen_init();
    serial_print("BOOT: Framebuffer and startup screen ready.\r\n");

    scheduler_init();
    timer_init();
    boot_screen_progress(20);
    uint64_t startup_ticks = timer_get_ticks();
    __asm__ volatile ("sti" ::: "memory");

    cpu_print_vendor();
    ata_init();
    pci_probe();
    network_probe();
    boot_screen_progress(45);
    if(boot_option("touchpad-test")) mouse_enable_touchpad_test();
    int mouse_ok = mouse_init((int)framebuffer_width(), (int)framebuffer_height());
    serial_print(mouse_ok ? "BOOT: PS/2 mouse ready.\r\n"
                          : "BOOT WARNING: PS/2 mouse unavailable.\r\n");

    if (!memory_init())
        serial_print("BOOT WARNING: Memory map or PMM unavailable.\r\n");

    platform_acpi_init();
    if(boot_option("ar9285-probe"))ar9285_probe();
    cpu_power_caps power=cpu_power_capabilities();
    if(power.amd){
        serial_print("CPU: AMD power-management path.\r\n");
        unsigned state;
        cpu_amd_cppc_info info;
        uint64_t actual,reference;
        if(cpu_amd_read_pstate(&state)){
            serial_print("CPU: AMD current P-state: ");print_number(state);serial_print("\r\n");
        }
        if(cpu_amd_read_cppc(&info)){
            serial_print("CPU: AMD CPPC firmware limits: ");print_number(info.min);
            serial_print("-");print_number(info.max);serial_print("\r\n");
        }
        if(cpu_read_perf_counters(&actual,&reference))
            serial_print("CPU: AMD performance counters readable.\r\n");
        if(boot_option("power-test"))
            serial_print(cpu_enable_amd_cppc_auto()?"CPU: AMD CPPC autonomous request verified.\r\n":"CPU: AMD CPPC autonomous request unavailable.\r\n");
    }else if(boot_option("power-test"))
        serial_print(cpu_enable_hwp_auto()?"CPU: Intel HWP autonomous policy active.\r\n":"CPU: Intel HWP autonomous policy unavailable.\r\n");
    if (ehci_probe()) serial_print("USB: EHCI root port inventory available.\r\n");
    if(boot_option("ehci-test"))ehci_descriptor_test();
    int temp;
    if (cpu_temperature_celsius(&temp)) {
        serial_print("CPU: Intel DTS temperature: ");
        if (temp < 0) { serial_write_char('-'); temp=-temp; }
        print_number((uint64_t)temp); serial_print(" C\r\n");
    }
    xhci_init(boot_option("xhci-test"));
    unsigned storage = boot_option("ahci-dvfs-test") ? BLOCK_AHCI_RW : boot_option("nvme-dvfs-test") ? BLOCK_NVME_RW : boot_option("ahci-ro") ? BLOCK_AHCI_RO : boot_option("nvme-ro") ? BLOCK_NVME_RO : BLOCK_ATA;
    /* Explicit USB Test only: select read-only USB storage when present.
     * Normal desktop boot continues to use its original disk backend. */
    if(boot_option("xhci-test")){
        unsigned slot;uint64_t generation;uint32_t last;
        if(xhci_storage_first(&slot,&generation,&last))storage=BLOCK_USB_RO;
    }
    block_device_select(storage);
    if(storage==BLOCK_USB_RO&&block_device_present()){
        uint16_t sector[256];
        static const char marker[]="DEVIL-XHCI-READ-TEST";
        if(block_device_read(0,sector)){
            unsigned match=1;
            for(unsigned i=0;i<sizeof(marker)-1;i++)if(((const uint8_t *)sector)[i]!=(uint8_t)marker[i])match=0;
            if(match&&block_device_read_only())serial_print("USB: xHCI read-only block backend fixture verified.\r\n");
        }
    }
    if (storage != BLOCK_ATA) serial_print(!block_device_present()?"STORAGE: requested backend unavailable.\r\n":block_device_read_only()?"STORAGE: read-only backend ready.\r\n":"STORAGE: marked DVFS writable backend ready.\r\n");
    if(storage!=BLOCK_ATA&&block_device_present()){
        uint16_t sector[256];static const char marker[]="DEVILTEST";
        if(block_device_read(0,sector)){
            unsigned match=1;for(unsigned i=0;i<sizeof(marker)-1;i++)if(((uint8_t *)sector)[i]!=(uint8_t)marker[i])match=0;
            if(match)serial_print("STORAGE: test sector marker verified.\r\n");
        }
    }
    if(boot_option("ahci-write-test")||boot_option("nvme-write-test")){
        int nvme=boot_option("nvme-write-test");
        uint16_t expected[256],actual[256];
        for(unsigned i=0;i<256;i++)expected[i]=(uint16_t)(0x5a00u^i);
        int ok=nvme?ata_nvme_fixture_write(1,expected):ata_ahci_fixture_write(1,expected);
        if(ok)ok=nvme?ata_nvme_read_sector(1,actual):ata_ahci_read_sector(1,actual);
        if(ok)for(unsigned i=0;i<256;i++)if(expected[i]!=actual[i])ok=0;
        serial_print(ok?"STORAGE: fixture write, flush and readback passed.\r\n":"STORAGE: fixture write test failed or refused.\r\n");
    }
    network_init();
    if(boot_option("network-test")) serial_print(network_dhcp()?"NETWORK: DHCP smoke passed.\r\n":"NETWORK: DHCP smoke failed.\r\n");
    audio_init();
    if(boot_option("audio-test")){
        unsigned peak=0;
        if(audio_test_input(&peak))serial_print("AUDIO: capture DMA smoke passed.\r\n");
        if(peak)serial_print("AUDIO: nonzero input samples received.\r\n");
    }
    if(boot_option("gpu-inventory"))gpu_inventory_report();
    vga_init();
    if(boot_option("gpu-test")&&virtio_gpu_init())
        mouse_set_bounds((int)framebuffer_width(),(int)framebuffer_height());
    if(boot_option("gpu3d-test")){
        serial_print("GPU3D: offscreen test selected.\r\n");
        gpu3d_init();serial_print("GPU3D: ");serial_print(gpu3d_status());serial_print("\r\n");
    }
    if(boot_option("soft3d-test")){
        static uint32_t rgb[4096],depth[4096];
        if(soft3d_demo(rgb,depth,4096)){
            for(unsigned y=0;y<64;y++)for(unsigned x=0;x<64;x++)framebuffer_write_pixel((int)x,(int)y,rgb[y*64+x]);
            serial_print("GPU3D: native CPU triangle and depth demo verified.\r\n");
        }else serial_print("GPU3D: native CPU demo failed.\r\n");
    }
    boot_screen_progress(70);
    keyboard_init();
    if(boot_option("battery-test")) gui_enable_native_battery();
    gui_init();
    shell_init();
    if(storage==BLOCK_AHCI_RW||storage==BLOCK_NVME_RW){
        static const char data[]="DEVIL DVFS persistence test";
        char readback[64];uint32_t size=0;
        int ok=!block_device_read_only()&&vfs_write_file("/driver-test",data);
        if(ok){vfs_init();ok=vfs_read_file("/driver-test",readback,sizeof(readback),&size)&&size==sizeof(data)-1;}
        if(ok)for(unsigned i=0;i<sizeof(data);i++)if(readback[i]!=data[i])ok=0;
        serial_print(ok?"STORAGE: DVFS persisted file reload passed.\r\n":"STORAGE: DVFS persistence failed or refused.\r\n");
    }
    gui_load_preferences();
    boot_screen_progress(90);
    serial_print("BOOT: Keyboard, desktop state, shell and VFS initialized.\r\n");

    char rtc_time[9];
    char rtc_date[9];
    if (timer_read_rtc(rtc_time, rtc_date))
        gui_set_clock(rtc_time, rtc_date);
    else
        serial_print("BOOT WARNING: CMOS clock unavailable.\r\n");

    keep_splash_visible(startup_ticks);
    boot_screen_finish();

    if (timer_get_ticks() == startup_ticks)
        serial_print("BOOT WARNING: No PIT interrupt observed during startup.\r\n");
    else
        serial_print("BOOT: PIT interrupts observed during startup.\r\n");

    gui_draw();
    serial_print("Desktop displayed.\r\n");

    for (;;) {
        xhci_poll();
        char key = keyboard_poll();

        if (key && gui_handle_key(key)) {
                /* Built-in GUI application handled the key. */
            } else if (key && gui_app_manager_accepts_keyboard()) {
            serial_print("APP MANAGER KEY: ");
            serial_write_char(key);
            serial_print("\r\n");
            gui_app_manager_handle_key(key);
        } else if (key && gui_accepts_keyboard()) {
            serial_print("KEY RECEIVED: ");
            serial_write_char(key);
            serial_print("\r\n");
            shell_handle_key(key);
        }

        int mouse_event = mouse_poll();
        if (mouse_event) {
            gui_handle_mouse(
                mouse_get_x(),
                mouse_get_y(),
                mouse_get_buttons()
            );
        }

        uint64_t ticks = timer_get_ticks();

        uint64_t seconds = timer_get_seconds();

        if (seconds != last_reported_second) {
            last_reported_second = seconds;
            if(seconds%30==0) gui_refresh_native_battery();

            gui_set_system_info(
                cpu_get_brand(),
                memory_get_usable_bytes() / (1024ULL * 1024ULL),
                ticks,
                seconds
            );
            gui_update_dynamic();
            if(virtio_gpu_active())virtio_gpu_present();

            serial_print("PIT ticks: ");
            print_number(timer_get_ticks());
            serial_print(" | uptime: ");
            print_number(seconds);
            serial_print(" seconds\r\n");

            char rtc_time[9];
            char rtc_date[9];

            if (timer_read_rtc(rtc_time, rtc_date)) {
                gui_set_clock(rtc_time, rtc_date);
                gui_update_clock();

                serial_print("RTC: ");
                serial_print(rtc_date);
                serial_print(" ");
                serial_print(rtc_time);
                serial_print("\r\n");
            } else {
                serial_print("RTC: read unavailable\r\n");
            }
        }

        __asm__ volatile ("pause");
    }
}
