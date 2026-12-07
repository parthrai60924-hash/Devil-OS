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
extern void timer_init_mp(void);
#include "ata.h"
#include "block_device.h"
#include "vfs.h"
#include "scheduler.h"
#include "smp_work.h"
#include "smp_preempt.h"
#include "smp_migrate.h"
#include "boot_screen.h"
#include "network.h"
#include "audio.h"
#include "vga.h"
#include "virtio_gpu.h"
#include "gpu3d.h"
#include "soft3d.h"
#include "gpu_inventory.h"
#include "vulkan_boot.h"
#include "intel_gen6_native.h"
#include "intel_gen6_provider.h"
#include "amd_navi10.h"
#include "pci.h"
#include "xhci.h"
#include "ehci.h"
#include "ar9285_init.h"
#include "cpu_power.h"
#include "acpi_power.h"
#include "thermal_decode.h"
#include "mmio.h"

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

/* SMN index selection is confined to this documented temperature register.
 * No SMN data writes. Only the BSP touches PCI configuration ports. */
static void power_out32(uint16_t port,uint32_t v){
    __asm__ volatile("outl %0,%w1"::"a"(v),"Nd"(port):"memory");
}
static uint32_t power_in32(uint16_t port){
    uint32_t v;__asm__ volatile("inl %w1,%0":"=a"(v):"Nd"(port):"memory");return v;
}
static int amd_package_tctl(int *out){
    uint32_t a,b,c,d;
    __asm__ volatile("cpuid":"=a"(a),"=b"(b),"=c"(c),"=d"(d):"a"(1),"c"(0));
    if(c&(1u<<31))return 0; /* no indirect accesses on a virtual CPU */
    unsigned family=(a>>8)&15;
    if(family==15)family+=(a>>20)&255;
    if(family!=0x17&&family!=0x19)return 0;
    const pci_device_t *root=0;
    for(unsigned i=0;i<pci_device_count();i++){
        const pci_device_t *p=pci_device_get(i);
        if(!p||p->bus||p->slot||p->function||p->vendor_id!=0x1022||
           p->class_code!=6||p->subclass!=0)continue;
        switch(p->device_id){
            case 0x1450:case 0x15d0:case 0x1480:case 0x1630:
            case 0x14b5:case 0x14d8:root=p;break;
        }
    }
    if(!root)return 0;
    uint64_t flags;
    __asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
    uint32_t old_address=power_in32(0xcf8);
    power_out32(0xcf8,0x80000060u);
    uint32_t old_index=power_in32(0xcfc);
    uint32_t raw=UINT32_MAX;
    if(old_index!=UINT32_MAX){
        power_out32(0xcfc,0x00059800u);
        power_out32(0xcf8,0x80000064u);
        raw=power_in32(0xcfc);
        power_out32(0xcf8,0x80000060u);
        power_out32(0xcfc,old_index);
    }
    power_out32(0xcf8,old_address);
    if(flags&(1u<<9))__asm__ volatile("sti":::"memory");
    return amd_zen_tctl_decode(raw,out);
}
static void report_amd_tctl(void){
    int t;
    if(!amd_package_tctl(&t))return;
    serial_print("CPU: AMD package Tctl: ");
    if(t<0){serial_write_char('-');t=-t;}
    print_number((unsigned)t/1000);serial_print(" C (control temperature)\r\n");
}

/* Opt-in AP power service. APs own their local MSRs, never enter the
 * BSP scheduler, and never touch PCI or the serial driver. */
__attribute__((used, section(".requests")))
static volatile struct limine_mp_request power_mp={
    .id=LIMINE_MP_REQUEST_ID,.revision=0,.flags=1
};
enum {POWER_AP_MAX=64, POWER_IPI=0xf1, POWER_TIMER=0xf2};
enum {POWER_SAMPLE=0, POWER_AUTO=1, POWER_TARGET=2, POWER_WORK=3, POWER_SAVE=4, POWER_RESTORE=5, POWER_PREEMPT_START=6, POWER_PREEMPT_CHECK=7, POWER_MIGRATE_START=8, POWER_MIGRATE_STOP=9};
static smp_work_queue power_work_queue;
static acpi_cppc shared_cppc;
static unsigned power_sleep_pending,shared_saved_valid;
static uint32_t shared_saved_desired;
static struct __attribute__((packed)){uint16_t limit;uint64_t base;} power_ap_idt;
static struct __attribute__((packed)){
    uint16_t lo,cs;uint8_t ist,flags;uint16_t mid;uint32_t hi,reserved;
} power_gates[256];
static uint16_t power_ap_cs;
static uint64_t power_ap_cr3;
static volatile uint32_t *power_lapic __attribute__((used));
static unsigned power_x2;
static uint64_t power_apic_read_msr(unsigned reg){uint32_t a,d;__asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(reg));return ((uint64_t)d<<32)|a;}
static void power_apic_write_msr(unsigned reg,uint64_t val){__asm__ volatile("wrmsr"::"c"(reg),"a"((uint32_t)val),"d"((uint32_t)(val>>32)):"memory");}
static uint32_t power_lapic_read(unsigned reg){return power_x2?(uint32_t)power_apic_read_msr(0x800u+(reg>>4)):power_lapic[reg/4];}
static void power_lapic_write(unsigned reg,uint32_t val){if(power_x2)power_apic_write_msr(0x800u+(reg>>4),val);else power_lapic[reg/4]=val;}
extern int x86_read_msr_safe(uint32_t,uint64_t *);
static struct {
    unsigned ready,seq,ack,command,pressure;
    unsigned lapic,amd,cppc,counters,policy,ratio,ratio_valid;
    uint64_t previous_a,previous_r;
    unsigned previous_valid;
    cpu_power_saved_policy saved;
    unsigned saved_valid;
} power_ap[POWER_AP_MAX];
static unsigned power_ap_count;
static smp_preempt_cpu ap_scheduler[POWER_AP_MAX];
static smp_migrate_pool ap_migrate;
static unsigned ap_migrate_mode[POWER_AP_MAX],ap_quantum[POWER_AP_MAX];
static unsigned migration_started,migration_observed;
static uint16_t migration_ss;
static smp_migrate_ticket desktop_background_ticket;
static unsigned desktop_background_active,desktop_background_ready;
static struct { unsigned started[2], observed[2]; } ap_preempt_test[POWER_AP_MAX];
static unsigned ap_test_arg[POWER_AP_MAX][2];
extern void power_ap_timer_stub(void);

__attribute__((naked,used)) static void power_ap_irq(void){
    __asm__ volatile("pushq %rax\n"
                     "movq power_lapic(%rip),%rax\n"
                     "movl $0,0xb0(%rax)\n"
                     "popq %rax\n"
                     "iretq\n");
}
__attribute__((naked,used)) static void power_ap_irq_x2(void){
    __asm__ volatile("pushq %rax\n"
                     "pushq %rcx\n"
                     "pushq %rdx\n"
                     "movl $0x80b,%ecx\n"
                     "xorl %eax,%eax\n"
                     "xorl %edx,%edx\n"
                     "wrmsr\n"
                     "popq %rdx\n"
                     "popq %rcx\n"
                     "popq %rax\n"
                     "iretq\n");
}
static void power_ap_gate(unsigned v,void (*handler)(void)){
    uint64_t addr=(uint64_t)handler;
    power_gates[v].lo=(uint16_t)addr;power_gates[v].cs=power_ap_cs;
    power_gates[v].ist=0;power_gates[v].flags=0x8e;
    power_gates[v].mid=(uint16_t)(addr>>16);
    power_gates[v].hi=(uint32_t)(addr>>32);power_gates[v].reserved=0;
}
static unsigned power_local_index(void){
    unsigned raw=power_lapic_read(0x20),id=power_x2?raw:raw>>24;
    for(unsigned i=0;i<power_ap_count;i++)if(power_ap[i].lapic==id)return i;
    return POWER_AP_MAX;
}
uint64_t *power_ap_timer_tick(uint64_t *frame){
    power_lapic_write(0xb0,0);
    unsigned i=power_local_index();
    if(i>=POWER_AP_MAX)return frame;
    return ap_migrate_mode[i]?smp_migrate_tick(&ap_migrate,i,frame):smp_preempt_tick(&ap_scheduler[i],frame);
}
static void power_thread_bootstrap(void){
    unsigned i=power_local_index();smp_thread_fn fn;void *ctx;
    if(i<POWER_AP_MAX&&smp_preempt_entry(&ap_scheduler[i],&fn,&ctx))fn(ctx);
    __asm__ volatile("cli":::"memory");
    if(i<POWER_AP_MAX)(void)smp_preempt_exit(&ap_scheduler[i]);
    for(;;)__asm__ volatile("sti; hlt":::"memory");
}
static void power_preempt_worker(void *arg){
    unsigned v=*(unsigned *)arg,i=v/2,j=v%2;
    if(i>=POWER_AP_MAX)return;
    __atomic_store_n(&ap_preempt_test[i].started[j],1,__ATOMIC_RELEASE);
    for(unsigned k=0;k<100000000;k++){
        if(__atomic_load_n(&ap_preempt_test[i].started[1-j],__ATOMIC_ACQUIRE)){
            __atomic_store_n(&ap_preempt_test[i].observed[j],1,__ATOMIC_RELEASE);break;
        }
        __asm__ volatile("pause");
    }
}
/* Calibrate the local periodic timer against the monotonic platform clock.
 * The AP is in its mailbox/idle context, with interrupts disabled. */
static int power_preempt_start(unsigned i){
    if(i>=POWER_AP_MAX||ap_scheduler[i].ready)return 0;
    uint16_t ss;__asm__ volatile("mov %%ss,%0":"=r"(ss));
    power_lapic_write(0x320,(1u<<16)|POWER_TIMER);
    power_lapic_write(0x3e0,3);
    uint64_t start=timer_monotonic_ticks(),elapsed=0;
    power_lapic_write(0x380,UINT32_MAX);
    for(unsigned k=0;k<10000000;k++){
        elapsed=timer_monotonic_ticks()-start;
        if(elapsed>=3)break;
        __asm__ volatile("pause");
    }
    uint32_t current=power_lapic_read(0x390);
    power_lapic_write(0x380,0);
    if(elapsed<3||!current||current==UINT32_MAX)return 0;
    uint32_t quantum=(uint32_t)((UINT32_MAX-current)/elapsed);
    if(quantum<100)return 0;
    ap_quantum[i]=quantum;
    smp_preempt_init(&ap_scheduler[i],power_ap_cs,ss);
    for(unsigned j=0;j<2;j++){
        ap_test_arg[i][j]=i*2+j;
        if(!smp_preempt_spawn(&ap_scheduler[i],power_preempt_worker,&ap_test_arg[i][j],power_thread_bootstrap))return 0;
    }
    power_lapic_write(0x320,(1u<<17)|POWER_TIMER);
    power_lapic_write(0x380,quantum);
    return 1;
}
static int power_preempt_check(unsigned i){
    smp_preempt_cpu *s=&ap_scheduler[i];
    if(!s->ready||s->current||s->task[1].state!=SMP_TASK_EXITED||s->task[2].state!=SMP_TASK_EXITED)return 0;
    power_lapic_write(0x320,(1u<<16)|POWER_TIMER);
    power_lapic_write(0x380,0);
    return s->switches>=3&&ap_preempt_test[i].observed[0]&&ap_preempt_test[i].observed[1];
}
static void power_migrate_bootstrap(void){
    __asm__ volatile("cli":::"memory");
    unsigned i=power_local_index();smp_thread_fn fn;void *ctx;
    int ok=i<POWER_AP_MAX&&smp_migrate_entry(&ap_migrate,i,&fn,&ctx);
    __asm__ volatile("sti":::"memory");
    if(ok)fn(ctx);
    __asm__ volatile("cli":::"memory");
    /* The thread may have moved while executing its callback. */
    i=power_local_index();
    if(i<POWER_AP_MAX)(void)smp_migrate_exit(&ap_migrate,i);
    for(;;)__asm__ volatile("sti; hlt":::"memory");
}
static int power_migrate_start(unsigned i){
    if(!ap_quantum[i]||ap_migrate_mode[i]||!smp_migrate_attach(&ap_migrate,i))return 0;
    ap_migrate_mode[i]=1;
    power_lapic_write(0x3e0,3);
    power_lapic_write(0x320,(1u<<17)|POWER_TIMER);
    power_lapic_write(0x380,ap_quantum[i]);return 1;
}
static int power_migrate_stop(unsigned i){
    if(!ap_migrate_mode[i]||ap_migrate.cpu[i].current!=SMP_MIGRATE_IDLE||
       ap_migrate.cpu[i].pending!=SMP_MIGRATE_IDLE)return 0;
    power_lapic_write(0x320,(1u<<16)|POWER_TIMER);power_lapic_write(0x380,0);
    ap_migrate_mode[i]=0;return 1;
}
static void power_migrate_worker(void *ctx){
    (void)ctx;
    unsigned first=power_local_index();
    __atomic_store_n(&migration_started,first+1,__ATOMIC_RELEASE);
    for(unsigned k=0;k<200000000;k++){
        if(power_local_index()!=first){
            __atomic_store_n(&migration_observed,1,__ATOMIC_RELEASE);return;
        }
        __asm__ volatile("pause");
    }
}
static void power_ap_entry(struct limine_mp_info *cpu){
    __asm__ volatile("cli":::"memory");
    unsigned i=(unsigned)cpu->extra_argument;
    uint16_t cs;uint64_t cr3,apic;
    __asm__ volatile("mov %%cs,%0":"=r"(cs));
    __asm__ volatile("mov %%cr3,%0":"=r"(cr3));
    if(i>=POWER_AP_MAX||cs!=power_ap_cs||cr3!=power_ap_cr3)
        for(;;)__asm__ volatile("cli; hlt":::"memory");
    __asm__ volatile("lidt %0"::"m"(power_ap_idt):"memory");
    if(!x86_read_msr_safe(0x1b,&apic)||(apic&0xc00)!=(power_x2?0xc00u:0x800u)||
       (power_x2?power_lapic_read(0x20):power_lapic_read(0x20)>>24)!=cpu->lapic_id)
        for(;;)__asm__ volatile("cli; hlt":::"memory");
    unsigned max_lvt=(power_lapic_read(0x30)>>16)&255;
    /* Disable AP-local timer and interrupt sources; only mailbox IPIs wake AP. */
    power_lapic_write(0x320,power_lapic_read(0x320)|(1u<<16));
    power_lapic_write(0x350,power_lapic_read(0x350)|(1u<<16));
    power_lapic_write(0x360,power_lapic_read(0x360)|(1u<<16));
    if(max_lvt>=3)power_lapic_write(0x370,power_lapic_read(0x370)|(1u<<16));
    if(max_lvt>=4)power_lapic_write(0x340,power_lapic_read(0x340)|(1u<<16));
    if(max_lvt>=5)power_lapic_write(0x330,power_lapic_read(0x330)|(1u<<16));
    if(max_lvt>=6)power_lapic_write(0x2f0,power_lapic_read(0x2f0)|(1u<<16));
    power_lapic_write(0x80,0);
    power_lapic_write(0xf0,(power_lapic_read(0xf0)&~255u)|0x1ffu);
    cpu_power_caps caps=cpu_power_capabilities();
    power_ap[i].amd=caps.amd;power_ap[i].cppc=caps.amd_cppc;
    __atomic_store_n(&power_ap[i].ready,1,__ATOMIC_RELEASE);
    unsigned seen=0;
    for(;;){
        unsigned seq=__atomic_load_n(&power_ap[i].seq,__ATOMIC_ACQUIRE);
        if(seq==seen){
            /* IF is clear while checking mailbox. STI/HLT prevents lost wakeups. */
            __asm__ volatile("sti; hlt; cli":::"memory");
            continue;
        }
        uint64_t a,r;unsigned ratio;
        power_ap[i].counters=cpu_read_perf_counters(&a,&r);
        power_ap[i].ratio_valid=0;
        if(power_ap[i].counters){
            if(power_ap[i].previous_valid&&cpu_perf_ratio_percent(
               power_ap[i].previous_a,power_ap[i].previous_r,a,r,&ratio)){
                power_ap[i].ratio=ratio;power_ap[i].ratio_valid=1;
            }
            power_ap[i].previous_a=a;power_ap[i].previous_r=r;
        }
        power_ap[i].previous_valid=power_ap[i].counters;
        unsigned cmd=power_ap[i].command;
        if(cmd==POWER_SAVE){
            power_ap[i].saved_valid=cpu_power_policy_save(&power_ap[i].saved);
            power_ap[i].policy=power_ap[i].saved_valid;
        }else if(cmd==POWER_RESTORE){
            power_ap[i].policy=!power_ap[i].saved_valid||cpu_power_policy_restore(&power_ap[i].saved);
            if(power_ap[i].policy)power_ap[i].saved_valid=0;
            power_ap[i].previous_valid=0;
        }else if(cmd==POWER_PREEMPT_START)power_ap[i].policy=power_preempt_start(i);
        else if(cmd==POWER_PREEMPT_CHECK)power_ap[i].policy=power_preempt_check(i);
        else if(cmd==POWER_MIGRATE_START)power_ap[i].policy=power_migrate_start(i);
        else if(cmd==POWER_MIGRATE_STOP)power_ap[i].policy=power_migrate_stop(i);
        else power_ap[i].policy=cmd==POWER_AUTO?cpu_enable_amd_cppc_auto():
                           cmd==POWER_TARGET?cpu_amd_governor_update(power_ap[i].pressure):
                           cmd==POWER_WORK?smp_work_run(&power_work_queue,i,4):0;
        seen=seq;
        __atomic_store_n(&power_ap[i].ack,seen,__ATOMIC_RELEASE);
    }
}
static int power_send_ipi(unsigned lapic){
    if(power_x2){power_apic_write_msr(0x830,((uint64_t)lapic<<32)|POWER_IPI);return 1;}
    if(lapic>255)return 0;
    uint64_t flags;
    __asm__ volatile("pushfq; popq %0; cli":"=r"(flags)::"memory");
    unsigned tries;
    for(tries=0;tries<100000;tries++){
        if(!(power_lapic[0x300/4]&(1u<<12)))break;
        __asm__ volatile("pause");
    }
    if(tries<100000){
        power_lapic[0x310/4]=lapic<<24;
        power_lapic[0x300/4]=POWER_IPI;
    }
    if(flags&(1u<<9))__asm__ volatile("sti":::"memory");
    return tries<100000;
}
static unsigned power_mp_request(unsigned cmd,unsigned pressure,unsigned *applied){
    unsigned sent[POWER_AP_MAX];
    for(unsigned i=0;i<POWER_AP_MAX;i++) ((volatile unsigned *)sent)[i]=0;
    unsigned good=0;*applied=0;
    for(unsigned i=0;i<power_ap_count;i++){
        if(!__atomic_load_n(&power_ap[i].ready,__ATOMIC_ACQUIRE))continue;
        unsigned seq=__atomic_load_n(&power_ap[i].seq,__ATOMIC_RELAXED);
        if(__atomic_load_n(&power_ap[i].ack,__ATOMIC_ACQUIRE)!=seq){
            /* Re-notify an outstanding request without replacing its data. */
            power_send_ipi(power_ap[i].lapic);
            continue;
        }
        power_ap[i].command=cmd;power_ap[i].pressure=pressure;
        sent[i]=seq+1;
        if(!sent[i])sent[i]=1;
        __atomic_store_n(&power_ap[i].seq,sent[i],__ATOMIC_RELEASE);
        if(!power_send_ipi(power_ap[i].lapic))sent[i]=0;
    }
    uint64_t start=timer_monotonic_ticks();
    for(unsigned tries=0;tries<10000000;tries++){
        unsigned pending=0;
        for(unsigned i=0;i<power_ap_count;i++)if(sent[i]&&
            __atomic_load_n(&power_ap[i].ack,__ATOMIC_ACQUIRE)!=sent[i])pending++;
        if(!pending||timer_monotonic_ticks()-start>=200)break;
        __asm__ volatile("pause");
    }
    for(unsigned i=0;i<power_ap_count;i++)if(sent[i]&&
        __atomic_load_n(&power_ap[i].ack,__ATOMIC_ACQUIRE)==sent[i]){
        good++;*applied+=power_ap[i].policy;
        if(power_ap[i].ratio_valid){
            serial_print("CPU: AP ");print_number(power_ap[i].lapic);
            serial_print(" effective/reference percent: ");print_number(power_ap[i].ratio);
            serial_print("\r\n");
        }
    }
    return good;
}
/* Calls are serialized by the BSP ACPI coordinator. An unavailable policy
 * is not a successful save. Failed saves have not changed hardware. */
static int power_all_save(void *ctx){
    (void)ctx;
    if(power_sleep_pending||desktop_background_active)return 0;
    shared_saved_valid=0;
    if(shared_cppc.ready){
        acpi_cppc_info info;if(!acpi_cppc_read(&shared_cppc,&info))return 0;
        shared_saved_desired=info.desired;
        if(info.desired<info.min||info.desired>info.max)return 0;
        shared_saved_valid=1;
    }
    if(power_ap_count){
        unsigned applied;
        unsigned replies=power_mp_request(POWER_SAVE,0,&applied);
        if(replies!=power_ap_count||applied!=power_ap_count){shared_saved_valid=0;return 0;}
    }
    power_sleep_pending=1;return 1;
}
static int power_all_restore(void *ctx){
    (void)ctx;
    if(!power_sleep_pending)return 1;
    if(shared_saved_valid){
        if(!acpi_cppc_set_desired(&shared_cppc,shared_saved_desired))return 0;
        shared_saved_valid=0;
    }
    if(power_ap_count){
        unsigned applied;
        unsigned replies=power_mp_request(POWER_RESTORE,0,&applied);
        if(replies!=power_ap_count||applied!=power_ap_count)return 0;
    }
    power_sleep_pending=0;return 1;
}
static unsigned work_input[POWER_AP_MAX];
static uint64_t power_work_test_fn(void *ctx,unsigned cpu){
    unsigned input=*(const unsigned *)ctx;
    return (uint64_t)(input+1)*(cpu+1);
}
static void power_mp_scheduler_test(void){
    smp_work_ticket ticket[POWER_AP_MAX];
    unsigned n=power_ap_count,queued=0,applied=0;
    for(unsigned i=0;i<n;i++){
        work_input[i]=i+7;
        if(!smp_work_submit(&power_work_queue,UINT64_C(1)<<i,power_work_test_fn,&work_input[i],&ticket[i]))break;
        queued++;
    }
    unsigned done=power_mp_request(POWER_WORK,0,&applied);
    unsigned verified=0;
    for(unsigned i=0;i<queued;i++){
        uint64_t result;unsigned cpu;
        if(smp_work_collect(&power_work_queue,ticket[i],&result,&cpu)){
            if(cpu==i&&result==(uint64_t)(i+8)*(i+1))verified++;
        }else smp_work_cancel(&power_work_queue,ticket[i]);
    }
    serial_print("CPU: AP scheduled work verified: ");print_number(verified);
    serial_print("/");print_number(n);serial_print("\r\n");
    if(queued==n&&done==n&&applied==n&&verified==n)
        serial_print("CPU: SMP bounded work scheduler verified.\r\n");
}
/* This bounded self-test changes a running thread's affinity from AP0
 * to AP1, proving its saved execution context continues on the other AP. */
static int desktop_background_submit(void (*fn)(void *),void *ctx){
    if(!desktop_background_ready||desktop_background_active||power_sleep_pending||!fn||!power_ap_count)return 0;
    uint64_t mask=power_ap_count==64?UINT64_MAX:(UINT64_C(1)<<power_ap_count)-1;
    if(!smp_migrate_spawn(&ap_migrate,mask,fn,ctx,power_migrate_bootstrap,
                          power_ap_cs,migration_ss,&desktop_background_ticket))return 0;
    desktop_background_active=1;return 1;
}
static int desktop_background_collect(void){
    unsigned moves;uint64_t ticks;
    if(!desktop_background_active||!smp_migrate_collect(&ap_migrate,desktop_background_ticket,&moves,&ticks))return 0;
    desktop_background_active=0;return 1;
}
static void power_mp_migration_test(void){
    if(power_ap_count<2)return;
    unsigned applied;
    if(power_mp_request(POWER_MIGRATE_START,0,&applied)!=power_ap_count||applied!=power_ap_count)return;
    __asm__ volatile("mov %%ss,%0":"=r"(migration_ss));
    smp_migrate_ticket ticket;
    if(!smp_migrate_spawn(&ap_migrate,1,power_migrate_worker,0,power_migrate_bootstrap,
                         power_ap_cs,migration_ss,&ticket))return;
    uint64_t start=timer_monotonic_ticks();
    for(unsigned k=0;k<20000000;k++){
        if(__atomic_load_n(&migration_started,__ATOMIC_ACQUIRE))break;
        if(timer_monotonic_ticks()-start>=200)break;
        __asm__ volatile("pause");
    }
    int moved=__atomic_load_n(&migration_started,__ATOMIC_ACQUIRE)==1&&
              smp_migrate_set_affinity(&ap_migrate,ticket,2);
    unsigned moves=0;uint64_t ticks=0;int collected=0;
    start=timer_monotonic_ticks();
    for(unsigned k=0;k<50000000;k++){
        if(smp_migrate_collect(&ap_migrate,ticket,&moves,&ticks)){collected=1;break;}
        if(timer_monotonic_ticks()-start>=300)break;
        __asm__ volatile("pause");
    }
    if(collected){
        if(moved&&moves&&ticks>=2&&__atomic_load_n(&migration_observed,__ATOMIC_ACQUIRE)){
            serial_print("CPU: SMP cross-core thread migration verified.\r\n");
            /* Keep the verified AP scheduler active only in opt-in MP boot. */
            const scheduler_background_ops ops={desktop_background_submit,desktop_background_collect};
            desktop_background_ready=1;
            if(scheduler_bind_background(&ops))
                serial_print("CPU: desktop SMP background scheduler connected.\r\n");
        }else (void)power_mp_request(POWER_MIGRATE_STOP,0,&applied);
    }
}
static void power_mp_probe(void){
    struct limine_mp_response *mp=power_mp.response;
    uint64_t apic;
    if(!mp||!mp->cpus){serial_print("CPU: Limine MP response unavailable.\r\n");return;}
    power_x2=(mp->flags&1)!=0;
    if(!x86_read_msr_safe(0x1b,&apic)||(apic&0xc00)!=(power_x2?0xc00u:0x800u)){
        serial_print("CPU: BSP local APIC mode unavailable.\r\n");return;
    }
    if(!power_x2){
        power_lapic=mmio_map_boot_window(apic&UINT64_C(0xffffff000),4096);
        if(!power_lapic)return;
    }
    serial_print(power_x2?"CPU: x2APIC power mailbox mode.\r\n":"CPU: xAPIC power mailbox mode.\r\n");
    struct __attribute__((packed)){uint16_t limit;uint64_t base;} bsp_idt;
    __asm__ volatile("sidt %0":"=m"(bsp_idt));
    __asm__ volatile("mov %%cs,%0":"=r"(power_ap_cs));
    __asm__ volatile("mov %%cr3,%0":"=r"(power_ap_cr3));
    if(bsp_idt.limit+1u<sizeof(power_gates))return;
    const unsigned char *src=(const unsigned char *)bsp_idt.base;
    unsigned char *dst=(unsigned char *)power_gates;
    for(unsigned i=0;i<sizeof(power_gates);i++)dst[i]=src[i];
    /* Use a dedicated AP IDT: no external IRQ ever invokes the BSP scheduler. */
    for(unsigned i=32;i<255;i++)power_ap_gate(i,power_x2?power_ap_irq_x2:power_ap_irq);
    power_ap_gate(POWER_TIMER,power_ap_timer_stub);
    power_ap_idt.limit=sizeof(power_gates)-1;power_ap_idt.base=(uint64_t)power_gates;
    unsigned n=0;
    for(uint64_t i=0;i<mp->cpu_count&&n<POWER_AP_MAX;i++){
        struct limine_mp_info *cpu=mp->cpus[i];
        if(!cpu||cpu->lapic_id==mp->bsp_lapic_id||(!power_x2&&cpu->lapic_id>255))continue;
        power_ap[n].lapic=cpu->lapic_id;cpu->extra_argument=n++;
        __atomic_store_n(&cpu->goto_address,power_ap_entry,__ATOMIC_RELEASE);
    }
    power_ap_count=n;
    uint64_t start=timer_monotonic_ticks();
    for(unsigned tries=0;tries<10000000;tries++){
        unsigned ready=0;
        for(unsigned i=0;i<n;i++)ready+=__atomic_load_n(&power_ap[i].ready,__ATOMIC_ACQUIRE);
        if(ready==n||timer_monotonic_ticks()-start>=200)break;
        __asm__ volatile("pause");
    }
    unsigned ready=0,amd=0,applied=0;
    for(unsigned i=0;i<n;i++)if(__atomic_load_n(&power_ap[i].ready,__ATOMIC_ACQUIRE)){
        ready++;amd+=power_ap[i].amd;
    }
    serial_print("CPU: AP power service ready: ");print_number(ready);
    serial_print("/");print_number(n);serial_print(" AMD: ");print_number(amd);serial_print("\r\n");
    unsigned done=power_mp_request(POWER_SAMPLE,0,&applied);
    serial_print("CPU: AP sample acknowledgments: ");print_number(done);serial_print("/");print_number(n);serial_print("\r\n");
    done=power_mp_request(POWER_AUTO,0,&applied);
    serial_print("CPU: AP policy acknowledgments: ");print_number(done);serial_print("/");print_number(n);
    serial_print(" CPPC requests verified: ");print_number(applied);serial_print("\r\n");
    if(n&&ready==n&&done==n){
        serial_print("CPU: AP power mailbox round trip verified.\r\n");
        power_mp_scheduler_test();
        unsigned started=0;
        unsigned replies=power_mp_request(POWER_PREEMPT_START,0,&started);
        if(replies==n&&started==n){
            uint64_t deadline=timer_monotonic_ticks();
            unsigned verified=0;
            for(unsigned tries=0;tries<64;tries++){
                replies=power_mp_request(POWER_PREEMPT_CHECK,0,&verified);
                if(replies==n&&verified==n){
                    serial_print("CPU: SMP AP timer preemption verified.\r\n");
                    power_mp_migration_test();break;
                }
                if(timer_monotonic_ticks()-deadline>=500)break;
                uint64_t t=timer_monotonic_ticks();
                for(unsigned k=0;k<1000000&&timer_monotonic_ticks()==t;k++)__asm__ volatile("pause");
            }
        }
    }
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
    if(boot_option("power-mp-test")||boot_option("power-mp-governor-test"))timer_init_mp();
    else timer_init();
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

    int boot_memory_ready=memory_init();
    if (!boot_memory_ready)
        serial_print("BOOT WARNING: Memory map or PMM unavailable.\r\n");

    platform_acpi_init();
    if(boot_memory_ready&&!boot_option("amd-gpu-disable"))amd_navi10_boot_probe();
    if(boot_memory_ready&&!boot_option("intel-gpu-disable")){
        (void)intel_gen6_provider_install();
        if(intel_gen6_boot_activate())serial_print("Intel Gen6: native backend registered.\r\n");
        else serial_print("Intel Gen6: no ready native engine; framebuffer fallback.\r\n");
    }
    if (devil_vk_boot_scan()) serial_print("Vulkan: native engine candidates matched (API unavailable).\r\n");
    else serial_print("Vulkan: no registered native engine.\r\n");
    if(boot_memory_ready&&!boot_option("ar9285-disable")){
        if(boot_option("ar9285-probe"))ar9285_probe();
        else ar9285_boot_activate();
    }
    cpu_power_caps power=cpu_power_capabilities();
    int power_monitor=power.amd&&(boot_option("power-test")||boot_option("power-governor-test")||boot_option("power-mp-test")||boot_option("power-mp-governor-test"));
    int power_governor=power.amd&&(boot_option("power-governor-test")||boot_option("power-mp-governor-test"));
    const acpi_cpu_policy_ops sleep_policy={0,power_all_save,power_all_restore};
    (void)acpi_power_bind_cpu_policy(&sleep_policy);
    if(power.amd){
        serial_print("CPU: AMD power-management path.\r\n");
        if(power_monitor)report_amd_tctl();
        /* The direct shared-memory fallback is opt-in and matched to the
         * boot CPU's ACPI Processor ID; never guess a firmware namespace. */
        if(power_monitor&&!power.amd_cppc&&power_mp.response&&power_mp.response->cpus){
            struct limine_mp_response *mp=power_mp.response;
            for(uint64_t i=0;i<mp->cpu_count;i++){
                struct limine_mp_info *p=mp->cpus[i];
                if(p&&p->lapic_id==mp->bsp_lapic_id){
                    if(acpi_power_cppc_open(p->processor_id,&shared_cppc))
                        serial_print("CPU: ACPI direct shared-memory CPPC available.\r\n");
                    break;
                }
            }
        }
        if(boot_option("power-mp-test")||boot_option("power-mp-governor-test"))power_mp_probe();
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
    if(boot_option("power-mp-test")&&desktop_background_ready){
        if(scheduler_background_selftest())
            serial_print("CPU: desktop SMP application completion verified.\r\n");
        else serial_print("CPU: desktop SMP application self-test failed.\r\n");
    }
    uint64_t last_input_tick=timer_get_ticks(),prev_a=0,prev_r=0;
    unsigned pressure=500;
    int prev_valid=0;

    for (;;) {
        scheduler_background_poll();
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
        if(key||mouse_event)last_input_tick=ticks;

        uint64_t seconds = timer_get_seconds();

        if (seconds != last_reported_second) {
            last_reported_second = seconds;
            if(power_governor&&!power_sleep_pending){
                if(ticks-last_input_tick<200)pressure=1000;
                else pressure=pressure>250?pressure-250:0;
                int updated;
                if(shared_cppc.ready){
                    acpi_cppc_info info;
                    updated=acpi_cppc_read(&shared_cppc,&info)&&
                        acpi_cppc_set_desired(&shared_cppc,info.min+(uint32_t)(((uint64_t)(info.max-info.min)*pressure+500)/1000));
                }else updated=cpu_amd_governor_update(pressure);
                if(!updated){
                    power_governor=0;
                    serial_print("CPU: experimental governor stopped: policy unavailable.\r\n");
                }
            }
            if(power_monitor){
                uint64_t a,r;unsigned ratio;
                if(cpu_read_perf_counters(&a,&r)){
                    if(prev_valid&&cpu_perf_ratio_percent(prev_a,prev_r,a,r,&ratio)){
                        serial_print("CPU: AMD effective/reference percent: ");
                        print_number(ratio);serial_print("\r\n");
                    }
                    prev_a=a;prev_r=r;prev_valid=1;
                }else prev_valid=0;
                if(seconds%5==0){
                    report_amd_tctl();
                    if(power_ap_count&&!power_sleep_pending){
                        unsigned applied;
                        unsigned replies=power_mp_request(power_governor?POWER_TARGET:POWER_SAMPLE,pressure,&applied);
                        serial_print("CPU: AP periodic acknowledgments: ");print_number(replies);serial_print("/");print_number(power_ap_count);serial_print("\r\n");
                    }
                }
            }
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

#include "amd_navi10_boot.inc"
