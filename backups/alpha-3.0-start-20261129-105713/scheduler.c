#include <stdint.h>
#include "scheduler.h"
#include "gui.h"
#include "timer.h"
#include "serial.h"

#define SCHEDULER_MAX_TASKS 8
#define TASK_STACK_SIZE 16384

typedef void (*task_entry_t)(void);

typedef enum {
    TASK_UNUSED = 0,
    TASK_READY,
    TASK_RUNNING,
    TASK_TERMINATED
} task_state_t;

typedef struct {
    uint64_t *saved_rsp;
    task_entry_t entry;
    uint64_t ticks;
    task_state_t state;
    int used;
    char name[16];
    uint8_t stack[TASK_STACK_SIZE] __attribute__((aligned(16)));
} scheduler_task_t;

static scheduler_task_t tasks[SCHEDULER_MAX_TASKS];
static uint32_t current_task = 0;
static uint64_t context_switches = 0;
static uint16_t kernel_code_selector = 0;
static uint16_t kernel_data_selector = 0;

static volatile uint64_t worker_one_count = 0;
static volatile uint64_t worker_two_count = 0;

/* ALPHA26_DEMO_APPLICATION */
static volatile uint32_t demo_state = 0;
static volatile uint64_t demo_progress = 0;

/*
 * Demo states:
 * 0 = NOT LOADED
 * 1 = LOADED
 * 2 = RUNNING
 * 3 = COMPLETED
 */


static int text_equal(const char *a, const char *b)
{
    uint32_t i = 0;

    if (!a || !b)
        return 0;

    while (a[i] && b[i]) {
        if (a[i] != b[i])
            return 0;
        i++;
    }

    return a[i] == b[i];
}

static void copy_text(char *destination,
                      const char *source,
                      uint32_t capacity)
{
    uint32_t i = 0;

    while (source[i] && i + 1 < capacity) {
        destination[i] = source[i];
        i++;
    }

    destination[i] = '\0';
}

static void number_text(uint64_t value, char *output)
{
    char reverse[24];
    uint32_t length = 0;

    if (value == 0) {
        output[0] = '0';
        output[1] = '\0';
        return;
    }

    while (value && length < sizeof(reverse)) {
        reverse[length++] = (char)('0' + value % 10);
        value /= 10;
    }

    for (uint32_t i = 0; i < length; i++)
        output[i] = reverse[length - 1 - i];

    output[length] = '\0';
}

static const char *state_name(task_state_t state)
{
    switch (state) {
        case TASK_READY: return "READY";
        case TASK_RUNNING: return "RUNNING";
        case TASK_TERMINATED: return "TERMINATED";
        default: return "UNUSED";
    }
}

static void worker_one(void)
{
    for (;;) {
        worker_one_count++;
        __asm__ volatile ("pause");
    }
}

static void worker_two(void)
{
    for (;;) {
        worker_two_count++;
        __asm__ volatile ("pause");
    }
}

static void demo_application(void)
{
    /*
     * A bounded scheduler workload.
     * This is built into the kernel; it does not execute
     * arbitrary package or disk contents.
     */
    for (uint64_t i = 0; i < 1000000ULL; i++) {
        demo_progress = i + 1;
        __asm__ volatile ("pause");
    }

    demo_state = 3;
}

static void task_exit(void)
{
    __asm__ volatile ("cli" ::: "memory");

    if (current_task < SCHEDULER_MAX_TASKS)
        tasks[current_task].state = TASK_TERMINATED;

    for (;;) {
        __asm__ volatile ("sti; hlt" ::: "memory");
    }
}

static void task_bootstrap(void)
{
    task_entry_t entry = 0;

    if (current_task < SCHEDULER_MAX_TASKS)
        entry = tasks[current_task].entry;

    if (entry)
        entry();

    task_exit();
}

static int spawn_task(const char *name, task_entry_t entry)
{
    uint64_t flags;

    __asm__ volatile (
        "pushfq\n"
        "popq %0\n"
        "cli"
        : "=r"(flags)
        :
        : "memory"
    );

    int result = 0;

    for (uint32_t i = 1; i < SCHEDULER_MAX_TASKS; i++) {
        scheduler_task_t *task = &tasks[i];

        if (task->used)
            continue;

        task->used = 1;
        task->entry = entry;
        task->ticks = 0;
        task->state = TASK_READY;
        copy_text(task->name, name, sizeof(task->name));

        uintptr_t top =
            (uintptr_t)&task->stack[TASK_STACK_SIZE];

        top &= ~(uintptr_t)0xF;
        top -= sizeof(uint64_t);

        uint64_t *frame = (uint64_t *)top - 20;

        for (uint32_t j = 0; j < 20; j++)
            frame[j] = 0;

        frame[15] = (uint64_t)task_bootstrap;
        frame[16] = kernel_code_selector;
        frame[17] = 0x202;
        frame[18] = (uint64_t)top;
        frame[19] = kernel_data_selector;

        task->saved_rsp = frame;

        result = 1;
        break;
    }

    if (flags & (1ULL << 9))
        __asm__ volatile ("sti" ::: "memory");

    return result;
}

void scheduler_init(void)
{
    __asm__ volatile ("cli" ::: "memory");

    for (uint32_t i = 0; i < SCHEDULER_MAX_TASKS; i++) {
        tasks[i].used = 0;
        tasks[i].saved_rsp = 0;
        tasks[i].entry = 0;
        tasks[i].ticks = 0;
        tasks[i].state = TASK_UNUSED;
        tasks[i].name[0] = '\0';
    }

    __asm__ volatile ("mov %%cs, %0"
                      : "=r"(kernel_code_selector));

    __asm__ volatile ("mov %%ss, %0"
                      : "=r"(kernel_data_selector));

    tasks[0].used = 1;
    tasks[0].state = TASK_RUNNING;
    copy_text(tasks[0].name, "KERNEL", sizeof(tasks[0].name));

    current_task = 0;
    context_switches = 0;
    worker_one_count = 0;
    worker_two_count = 0;


}

uint64_t *scheduler_tick(uint64_t *frame)
{
    if (!frame)
        return frame;

    if (current_task >= SCHEDULER_MAX_TASKS)
        current_task = 0;

    scheduler_task_t *old = &tasks[current_task];

    old->saved_rsp = frame;
    old->ticks++;

    if (old->state == TASK_RUNNING)
        old->state = TASK_READY;

    uint32_t next = current_task;

    for (uint32_t step = 1; step <= SCHEDULER_MAX_TASKS; step++) {
        uint32_t candidate =
            (current_task + step) % SCHEDULER_MAX_TASKS;

        if (tasks[candidate].used &&
            tasks[candidate].state == TASK_READY &&
            tasks[candidate].saved_rsp) {
            next = candidate;
            break;
        }
    }

    if (tasks[next].state == TASK_TERMINATED ||
        !tasks[next].used ||
        !tasks[next].saved_rsp) {
        next = current_task;
    }

    if (next != current_task) {
        context_switches++;
    }

    current_task = next;
    tasks[current_task].state = TASK_RUNNING;

    return tasks[current_task].saved_rsp;
}

static void show_tasks(void)
{
    uint32_t total = 0;

    gui_console_add_line("DEVIL OS TASK LIST");
    gui_console_add_line("ID   NAME             STATE");

    for (uint32_t i = 0; i < SCHEDULER_MAX_TASKS; i++) {
        if (!tasks[i].used)
            continue;

        char line[64] = "";
        char number[24];
        uint32_t pos = 0;

        number_text(i, number);

        const char *prefix = "ID ";
        while (*prefix)
            line[pos++] = *prefix++;

        for (uint32_t j = 0; number[j]; j++)
            line[pos++] = number[j];

        line[pos++] = ' ';
        line[pos++] = ' ';

        for (uint32_t j = 0;
             tasks[i].name[j] && pos < 35; j++)
            line[pos++] = tasks[i].name[j];

        line[pos++] = ' ';
        line[pos++] = ' ';

        const char *state = state_name(tasks[i].state);

        while (*state && pos < sizeof(line) - 1)
            line[pos++] = *state++;

        line[pos] = '\0';
        gui_console_add_line(line);
        total++;
    }

    char line[40] = "TOTAL TASKS: ";
    char number[24];
    number_text(total, number);

    uint32_t pos = 13;
    for (uint32_t i = 0; number[i]; i++)
        line[pos++] = number[i];

    line[pos] = '\0';
    gui_console_add_line(line);
}

static void show_scheduler_info(void)
{
    char line[64];
    char number[24];

    gui_console_add_line("DEVIL OS ROUND-ROBIN SCHEDULER");
    gui_console_add_line("MODE: PREEMPTIVE KERNEL TASKS");
    gui_console_add_line("TIMER: PIT 100 HZ");

    number_text(context_switches, number);
    copy_text(line, "CONTEXT SWITCHES: ", sizeof(line));
    uint32_t pos = 18;

    for (uint32_t i = 0; number[i]; i++)
        line[pos++] = number[i];

    line[pos] = '\0';
    gui_console_add_line(line);

    number_text(timer_get_ticks(), number);
    copy_text(line, "PIT TICKS: ", sizeof(line));
    pos = 11;

    for (uint32_t i = 0; number[i]; i++)
        line[pos++] = number[i];

    line[pos] = '\0';
    gui_console_add_line(line);

    number_text(worker_one_count, number);
    copy_text(line, "WORKER 1 COUNT: ", sizeof(line));
    pos = 16;

    for (uint32_t i = 0; number[i]; i++)
        line[pos++] = number[i];

    line[pos] = '\0';
    gui_console_add_line(line);

    number_text(worker_two_count, number);
    copy_text(line, "WORKER 2 COUNT: ", sizeof(line));
    pos = 16;

    for (uint32_t i = 0; number[i]; i++)
        line[pos++] = number[i];

    line[pos] = '\0';
    gui_console_add_line(line);
}

static void show_apps(void)
{
    char line[48];
    char number[24];

    gui_console_add_line("DEVIL OS APPLICATION MANAGER");
    gui_console_add_line("APPLICATION: DEMO");

    if (demo_state == 0)
        gui_console_add_line("STATUS: NOT LOADED");
    else if (demo_state == 1)
        gui_console_add_line("STATUS: LOADED");
    else if (demo_state == 2)
        gui_console_add_line("STATUS: RUNNING");
    else
        gui_console_add_line("STATUS: COMPLETED");

    number_text(demo_progress, number);
    copy_text(line, "WORK UNITS: ", sizeof(line));

    uint32_t pos = 12;

    for (uint32_t i = 0; number[i] && pos < sizeof(line) - 1; i++)
        line[pos++] = number[i];

    line[pos] = '\0';
    gui_console_add_line(line);

    gui_console_add_line("USE TASKS TO VIEW SCHEDULER TASKS");
}

int scheduler_execute(const char *command)
{
    if (text_equal(command, "TASKIN")) {
        gui_console_add_line("================================");
        gui_console_add_line("DEVIL OS TASKIN DIAGNOSTIC");
        gui_console_add_line("RUNNING AVAILABLE TESTS");
        gui_console_add_line("================================");

        gui_console_add_line("[1] TASKTEST");
        scheduler_execute("TASKTEST");

        gui_console_add_line("[2] TASKS");
        scheduler_execute("TASKS");

        gui_console_add_line("[3] TASKSTATS");
        gui_console_add_line("NOT IMPLEMENTED IN ALPHA 2.0");

        gui_console_add_line("[4] TASKINFO 1");
        gui_console_add_line("NOT IMPLEMENTED IN ALPHA 2.0");

        gui_console_add_line("[5] TASKPRIORITY 1 5");
        gui_console_add_line("NOT IMPLEMENTED IN ALPHA 2.0");

        gui_console_add_line("[6] TASKPAUSE 1");
        gui_console_add_line("NOT IMPLEMENTED IN ALPHA 2.0");

        gui_console_add_line("[7] TASKRESUME 1");
        gui_console_add_line("NOT IMPLEMENTED IN ALPHA 2.0");

        gui_console_add_line("[8] TASKSTOP 1");
        gui_console_add_line("NOT IMPLEMENTED IN ALPHA 2.0");

        gui_console_add_line("[9] SCHEDTEST");
        gui_console_add_line("NOT IMPLEMENTED IN ALPHA 2.0");
        gui_console_add_line("CURRENT SCHEDULER REPORT:");
        scheduler_execute("SCHED");

        gui_console_add_line("[10] APPLOAD DEMO");
        scheduler_execute("APPLOAD DEMO");

        gui_console_add_line("[11] APPRUN DEMO");
        scheduler_execute("APPRUN DEMO");

        gui_console_add_line("[12] APPS");
        scheduler_execute("APPS");

        gui_console_add_line("[13] APPSTOP DEMO");
        gui_console_add_line("NOT IMPLEMENTED IN ALPHA 2.0");

        gui_console_add_line("================================");
        gui_console_add_line("TASKIN DIAGNOSTIC FINISHED");
        gui_console_add_line("================================");
        return 1;
    }

    if (text_equal(command, "APPLOAD DEMO")) {
        if (demo_state == 0) {
            demo_state = 1;
            demo_progress = 0;
            gui_console_add_line("DEMO APPLICATION LOADED");
        } else if (demo_state == 1) {
            gui_console_add_line("DEMO APPLICATION ALREADY LOADED");
        } else {
            gui_console_add_line("DEMO APPLICATION ALREADY STARTED");
        }

        return 1;
    }

    if (text_equal(command, "APPRUN DEMO")) {
        if (demo_state == 0) {
            gui_console_add_line("RUN APPLOAD DEMO FIRST");
            return 1;
        }

        if (demo_state == 2) {
            gui_console_add_line("DEMO APPLICATION ALREADY RUNNING");
            return 1;
        }

        if (demo_state == 3) {
            gui_console_add_line("DEMO APPLICATION ALREADY COMPLETED");
            return 1;
        }

        demo_state = 2;

        if (spawn_task("APP-DEMO", demo_application)) {
            gui_console_add_line("DEMO TASK CREATED");
            gui_console_add_line("DEMO RUNNING ON SCHEDULER");
        } else {
            demo_state = 1;
            gui_console_add_line("ERROR: NO TASK SLOT AVAILABLE");
        }

        return 1;
    }

    if (text_equal(command, "APPS")) {
        show_apps();
        return 1;
    }

    if (text_equal(command, "TASKS")) {
        show_tasks();
        return 1;
    }

    if (text_equal(command, "SCHED")) {
        show_scheduler_info();
        return 1;
    }

    if (text_equal(command, "TASKTEST")) {
        int first = spawn_task("WORKER1", worker_one);
        int second = spawn_task("WORKER2", worker_two);

        if (first)
            gui_console_add_line("WORKER1 CREATED");

        if (second)
            gui_console_add_line("WORKER2 CREATED");

        if (!first && !second)
            gui_console_add_line("NO TASK SLOTS AVAILABLE");
        else if (!first || !second)
            gui_console_add_line("ONLY ONE TASK SLOT AVAILABLE");

        gui_console_add_line("TASKS WILL RUN ON PIT TICKS");
        return 1;
    }

    if (text_equal(command, "YIELD")) {
        gui_console_add_line("YIELDING CPU");
        __asm__ volatile ("int $0x20" ::: "memory");
        return 1;
    }

    return 0;
}
