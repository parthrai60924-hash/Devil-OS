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
    TASK_PAUSED,
    TASK_TERMINATED
} task_state_t;

typedef struct {
    uint64_t *saved_rsp;
    task_entry_t entry;
    uint64_t ticks;
    task_state_t state;
    int used;
    uint8_t priority;
    char name[16];
    uint8_t stack[TASK_STACK_SIZE] __attribute__((aligned(16)));
} scheduler_task_t;

static scheduler_task_t tasks[SCHEDULER_MAX_TASKS];
static uint32_t current_task = 0;
static uint64_t context_switches = 0;
static uint32_t priority_cursor = 0;
static uint32_t reap_mask = 0;
static uint16_t kernel_code_selector = 0;
static uint16_t kernel_data_selector = 0;

static volatile uint64_t worker_one_count = 0;
static volatile uint64_t worker_two_count = 0;

/* ALPHA26_DEMO_APPLICATION */
static volatile uint32_t demo_state = 0;
static volatile uint64_t demo_progress = 0;
static scheduler_background_ops background;
static unsigned demo_remote, demo_cancel;
int scheduler_bind_background(const scheduler_background_ops *ops){
    if(!ops||!ops->submit||!ops->collect||demo_remote)return 0;
    background.submit=ops->submit;background.collect=ops->collect;return 1;
}
void scheduler_background_poll(void){
    if(demo_remote&&background.collect()){
        demo_remote=0;demo_state=__atomic_load_n(&demo_cancel,__ATOMIC_ACQUIRE)?1:3;
    }
}
static void demo_ap_application(void *ctx){
    (void)ctx;
    for(uint64_t i=0;i<1000000ULL;i++){
        if(__atomic_load_n(&demo_cancel,__ATOMIC_ACQUIRE))break;
        __atomic_store_n(&demo_progress,i+1,__ATOMIC_RELAXED);
        __asm__ volatile("pause");
    }
}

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
        case TASK_PAUSED: return "PAUSED";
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


/*
 * Alpha 3.1 managed process placeholder.
 * This is a real scheduler task, but not a userspace executable.
 */
static void managed_process_entry(void)
{
    for (;;) {
        __asm__ volatile ("sti; hlt" ::: "memory");
    }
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
        task->priority = 3;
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

        result = (int)i;
        break;
    }

    if (flags & (1ULL << 9))
        __asm__ volatile ("sti" ::: "memory");

    return result;
}


int scheduler_process_create(const char *name)
{
    if (!name || !name[0])
        return 0;

    return spawn_task(name, managed_process_entry);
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
        tasks[i].priority = 0;
        tasks[i].name[0] = '\0';
    }

    __asm__ volatile ("mov %%cs, %0"
                      : "=r"(kernel_code_selector));

    __asm__ volatile ("mov %%ss, %0"
                      : "=r"(kernel_data_selector));

    tasks[0].used = 1;
    tasks[0].state = TASK_RUNNING;
    tasks[0].priority = 3;
    copy_text(tasks[0].name, "KERNEL", sizeof(tasks[0].name));

    current_task = 0;
    context_switches = 0;
    priority_cursor = 0;
    reap_mask = 0;
    worker_one_count = 0;
    worker_two_count = 0;


}


static void release_task_slot(uint32_t id)
{
    if (id == 0 || id >= SCHEDULER_MAX_TASKS ||
        id == current_task)
        return;

    scheduler_task_t *task = &tasks[id];

    task->used = 0;
    task->saved_rsp = 0;
    task->entry = 0;
    task->ticks = 0;
    task->priority = 0;
    task->state = TASK_UNUSED;
    task->name[0] = '\0';

    reap_mask &= ~(1U << id);
}

uint64_t *scheduler_tick(uint64_t *frame)
{
    if (!frame)
        return frame;

    if (current_task >= SCHEDULER_MAX_TASKS)
        current_task = 0;

    /*
     * Reap tasks marked during an earlier interrupt.
     * The current interrupt is now running on another task's stack.
     */
    for (uint32_t i = 1; i < SCHEDULER_MAX_TASKS; i++) {
        if (!(reap_mask & (1U << i)))
            continue;

        if (i != current_task &&
            tasks[i].used &&
            tasks[i].state == TASK_TERMINATED) {
            release_task_slot(i);
        } else if (!tasks[i].used) {
            reap_mask &= ~(1U << i);
        }
    }

    uint32_t old_id = current_task;
    scheduler_task_t *old = &tasks[old_id];

    old->saved_rsp = frame;
    old->ticks++;

    if (old->state == TASK_RUNNING)
        old->state = TASK_READY;

    /*
     * Weighted round-robin scheduling.
     * Every READY task receives CPU time proportional to priority.
     * Priority is bounded to 1..9.
     */
    uint32_t total_weight = 0;

    for (uint32_t i = 0; i < SCHEDULER_MAX_TASKS; i++) {
        scheduler_task_t *task = &tasks[i];

        if (task->used &&
            task->state == TASK_READY &&
            task->saved_rsp) {
            uint32_t weight = task->priority;

            if (weight < 1)
                weight = 1;
            if (weight > 9)
                weight = 9;

            total_weight += weight;
        }
    }

    uint32_t next = SCHEDULER_MAX_TASKS;

    if (total_weight) {
        priority_cursor %= total_weight;

        uint32_t slot = priority_cursor;
        priority_cursor = (priority_cursor + 1) % total_weight;

        for (uint32_t i = 0; i < SCHEDULER_MAX_TASKS; i++) {
            scheduler_task_t *task = &tasks[i];

            if (!task->used ||
                task->state != TASK_READY ||
                !task->saved_rsp)
                continue;

            uint32_t weight = task->priority;

            if (weight < 1)
                weight = 1;
            if (weight > 9)
                weight = 9;

            if (slot < weight) {
                next = i;
                break;
            }

            slot -= weight;
        }
    }

    /*
     * The kernel task is the permanent fallback.
     */
    if (next == SCHEDULER_MAX_TASKS &&
        tasks[0].used &&
        tasks[0].state != TASK_TERMINATED &&
        tasks[0].saved_rsp) {
        next = 0;
    }

    if (next == SCHEDULER_MAX_TASKS) {
        if (old->state != TASK_TERMINATED && old->saved_rsp)
            next = old_id;
        else
            return frame;
    }

    if (next != old_id)
        context_switches++;

    current_task = next;
    tasks[next].state = TASK_RUNNING;

    /*
     * Do not clear the old stack here. This code is still executing
     * on it. Mark it for reclamation on a later timer interrupt.
     */
    if (old_id != next && old->state == TASK_TERMINATED)
        reap_mask |= (1U << old_id);

    return tasks[next].saved_rsp;
}


static int command_starts_with(const char *text, const char *prefix)
{
    if (!text || !prefix)
        return 0;

    while (*prefix) {
        if (*text++ != *prefix++)
            return 0;
    }

    return 1;
}

static void skip_spaces(const char **cursor)
{
    while (**cursor == ' ')
        (*cursor)++;
}

static int parse_uint_argument(const char **cursor, uint32_t *value)
{
    const char *p = *cursor;
    uint32_t result = 0;
    int digits = 0;

    skip_spaces(&p);

    while (*p >= '0' && *p <= '9') {
        uint32_t digit = (uint32_t)(*p - '0');

        if (result > (0xFFFFFFFFU - digit) / 10U)
            return 0;

        result = result * 10U + digit;
        p++;
        digits = 1;
    }

    if (!digits || (*p && *p != ' '))
        return 0;

    *cursor = p;
    *value = result;
    return 1;
}

static int parse_one_argument(
    const char *command,
    const char *prefix,
    uint32_t *first)
{
    if (!command_starts_with(command, prefix))
        return 0;

    while (*prefix++)
        command++;

    const char *cursor = command;

    if (!parse_uint_argument(&cursor, first))
        return 0;

    skip_spaces(&cursor);
    return *cursor == '\0';
}

static int parse_two_arguments(
    const char *command,
    const char *prefix,
    uint32_t *first,
    uint32_t *second)
{
    if (!command_starts_with(command, prefix))
        return 0;

    while (*prefix++)
        command++;

    const char *cursor = command;

    if (!parse_uint_argument(&cursor, first))
        return 0;

    if (!parse_uint_argument(&cursor, second))
        return 0;

    skip_spaces(&cursor);
    return *cursor == '\0';
}

static uint64_t scheduler_irq_save(void)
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

    return flags;
}

static void scheduler_irq_restore(uint64_t flags)
{
    if (flags & (1ULL << 9))
        __asm__ volatile ("sti" ::: "memory");
}

int scheduler_process_pause(uint32_t id)
{
    uint64_t flags = scheduler_irq_save();

    if (id == 0 || id >= SCHEDULER_MAX_TASKS ||
        !tasks[id].used || id == current_task ||
        tasks[id].state == TASK_TERMINATED) {
        scheduler_irq_restore(flags);
        return 0;
    }

    if (tasks[id].state == TASK_PAUSED) {
        scheduler_irq_restore(flags);
        return 0;
    }

    tasks[id].state = TASK_PAUSED;
    scheduler_irq_restore(flags);
    return 1;
}

int scheduler_process_resume(uint32_t id)
{
    uint64_t flags = scheduler_irq_save();

    if (id == 0 || id >= SCHEDULER_MAX_TASKS ||
        !tasks[id].used ||
        tasks[id].state != TASK_PAUSED) {
        scheduler_irq_restore(flags);
        return 0;
    }

    tasks[id].state = TASK_READY;
    scheduler_irq_restore(flags);
    return 1;
}

int scheduler_process_stop(uint32_t id)
{
    uint64_t flags = scheduler_irq_save();

    if (id == 0 || id >= SCHEDULER_MAX_TASKS ||
        !tasks[id].used || id == current_task ||
        tasks[id].state == TASK_TERMINATED) {
        scheduler_irq_restore(flags);
        return 0;
    }

    tasks[id].state = TASK_TERMINATED;
    reap_mask |= (1U << id);

    scheduler_irq_restore(flags);
    return 1;
}

uint32_t scheduler_process_state(uint32_t id)
{
    uint64_t flags = scheduler_irq_save();

    uint32_t result = 0;

    if (id < SCHEDULER_MAX_TASKS && tasks[id].used)
        result = (uint32_t)tasks[id].state;

    scheduler_irq_restore(flags);
    return result;
}

uint32_t scheduler_get_snapshot(
    scheduler_task_info_t *output,
    uint32_t capacity,
    scheduler_stats_t *stats)
{
    uint64_t flags = scheduler_irq_save();

    scheduler_stats_t local = {0};
    uint32_t copied = 0;

    local.context_switches = context_switches;
    local.pit_ticks = timer_get_ticks();

    for (uint32_t i = 0; i < SCHEDULER_MAX_TASKS; i++) {
        scheduler_task_t *task = &tasks[i];

        if (!task->used)
            continue;

        local.total++;
        local.total_task_ticks += task->ticks;

        switch (task->state) {
            case TASK_READY:
                local.ready++;
                break;
            case TASK_RUNNING:
                local.running++;
                break;
            case TASK_PAUSED:
                local.paused++;
                break;
            case TASK_TERMINATED:
                local.terminated++;
                break;
            default:
                break;
        }

        if (output && copied < capacity) {
            output[copied].id = i;
            output[copied].state = (uint32_t)task->state;
            output[copied].priority = task->priority;
            output[copied].ticks = task->ticks;

            copy_text(
                output[copied].name,
                task->name,
                SCHEDULER_TASK_NAME_SIZE
            );

            copied++;
        }
    }

    if (stats)
        *stats = local;

    scheduler_irq_restore(flags);
    return copied;
}


static void show_value_line(const char *label, uint64_t value)
{
    char line[64];
    char number[24];

    copy_text(line, label, sizeof(line));

    uint32_t pos = 0;
    while (line[pos] && pos < sizeof(line) - 1)
        pos++;

    number_text(value, number);

    for (uint32_t i = 0; number[i] && pos < sizeof(line) - 1; i++)
        line[pos++] = number[i];

    line[pos] = '\0';
    gui_console_add_line(line);
}

static void show_text_line(const char *label, const char *value)
{
    char line[64];

    copy_text(line, label, sizeof(line));

    uint32_t pos = 0;
    while (line[pos] && pos < sizeof(line) - 1)
        pos++;

    for (uint32_t i = 0; value[i] && pos < sizeof(line) - 1; i++)
        line[pos++] = value[i];

    line[pos] = '\0';
    gui_console_add_line(line);
}

static void show_task_stats(void)
{
    uint32_t total = 0;
    uint32_t ready = 0;
    uint32_t running = 0;
    uint32_t paused = 0;
    uint32_t terminated = 0;
    uint64_t total_task_ticks = 0;

    for (uint32_t i = 0; i < SCHEDULER_MAX_TASKS; i++) {
        if (!tasks[i].used)
            continue;

        total++;
        total_task_ticks += tasks[i].ticks;

        switch (tasks[i].state) {
            case TASK_READY: ready++; break;
            case TASK_RUNNING: running++; break;
            case TASK_PAUSED: paused++; break;
            case TASK_TERMINATED: terminated++; break;
            default: break;
        }
    }

    gui_console_add_line("DEVIL OS TASK STATISTICS");
    show_value_line("TOTAL TASKS: ", total);
    show_value_line("READY: ", ready);
    show_value_line("RUNNING: ", running);
    show_value_line("PAUSED: ", paused);
    show_value_line("TERMINATED: ", terminated);
    show_value_line("CONTEXT SWITCHES: ", context_switches);
    show_value_line("PIT TICKS: ", timer_get_ticks());
    show_value_line("TASK CPU TICKS: ", total_task_ticks);
}

static void show_task_info(uint32_t id)
{
    if (id >= SCHEDULER_MAX_TASKS || !tasks[id].used) {
        gui_console_add_line("TASK NOT FOUND");
        return;
    }

    gui_console_add_line("DEVIL OS TASK INFORMATION");
    show_value_line("TASK ID: ", id);
    show_text_line("NAME: ", tasks[id].name);
    show_text_line("STATE: ", state_name(tasks[id].state));
    show_value_line("PRIORITY: ", tasks[id].priority);
    show_value_line("CPU TICKS: ", tasks[id].ticks);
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

    number_text(__atomic_load_n(&demo_progress,__ATOMIC_RELAXED), number);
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
    scheduler_background_poll();
    if (text_equal(command, "TASKIN")) {
        gui_console_add_line("================================");
        gui_console_add_line("DEVIL OS ALPHA 3.0 TASK DIAGNOSTIC");
        gui_console_add_line("RUNNING SCHEDULER TESTS");
        gui_console_add_line("================================");

        gui_console_add_line("[1] TASKTEST");
        scheduler_execute("TASKTEST");

        gui_console_add_line("[2] TASKS");
        scheduler_execute("TASKS");

        gui_console_add_line("[3] TASKSTATS");
        scheduler_execute("TASKSTATS");

        gui_console_add_line("[4] TASKINFO 1");
        scheduler_execute("TASKINFO 1");

        gui_console_add_line("[5] TASKPRIORITY 1 5");
        scheduler_execute("TASKPRIORITY 1 5");

        gui_console_add_line("[6] TASKPAUSE 1");
        scheduler_execute("TASKPAUSE 1");

        gui_console_add_line("[7] TASKRESUME 1");
        scheduler_execute("TASKRESUME 1");

        gui_console_add_line("[8] TASKSTOP 1");
        scheduler_execute("TASKSTOP 1");

        gui_console_add_line("[9] SCHEDTEST");
        scheduler_execute("SCHEDTEST");

        gui_console_add_line("[10] APPLOAD DEMO");
        scheduler_execute("APPLOAD DEMO");

        gui_console_add_line("[11] APPRUN DEMO");
        scheduler_execute("APPRUN DEMO");

        gui_console_add_line("[12] APPS");
        scheduler_execute("APPS");

        gui_console_add_line("[13] APPSTOP DEMO");
        scheduler_execute("APPSTOP DEMO");

        gui_console_add_line("================================");
        gui_console_add_line("TASKIN DIAGNOSTIC FINISHED");
        gui_console_add_line("================================");
        return 1;
    }

    if (text_equal(command, "TASKSTATS")) {
        show_task_stats();
        return 1;
    }

    if (command_starts_with(command, "TASKINFO ")) {
        uint32_t id;

        if (!parse_one_argument(command, "TASKINFO ", &id)) {
            gui_console_add_line("USAGE: TASKINFO ID");
            return 1;
        }

        show_task_info(id);
        return 1;
    }

    if (command_starts_with(command, "TASKPRIORITY ")) {
        uint32_t id;
        uint32_t priority;

        if (!parse_two_arguments(
                command, "TASKPRIORITY ", &id, &priority)) {
            gui_console_add_line("USAGE: TASKPRIORITY ID 1-9");
            return 1;
        }

        if (id == 0 || id >= SCHEDULER_MAX_TASKS ||
            priority < 1 || priority > 9) {
            gui_console_add_line("INVALID TASK OR PRIORITY");
            return 1;
        }

        uint64_t flags = scheduler_irq_save();

        if (!tasks[id].used ||
            tasks[id].state == TASK_TERMINATED) {
            scheduler_irq_restore(flags);
            gui_console_add_line("TASK NOT AVAILABLE");
            return 1;
        }

        tasks[id].priority = (uint8_t)priority;
        scheduler_irq_restore(flags);

        gui_console_add_line("TASK PRIORITY UPDATED");
        return 1;
    }

    if (command_starts_with(command, "TASKPAUSE ")) {
        uint32_t id;

        if (!parse_one_argument(command, "TASKPAUSE ", &id)) {
            gui_console_add_line("USAGE: TASKPAUSE ID");
            return 1;
        }

        uint64_t flags = scheduler_irq_save();

        if (id == 0 || id >= SCHEDULER_MAX_TASKS ||
            !tasks[id].used || id == current_task ||
            tasks[id].state == TASK_TERMINATED) {
            scheduler_irq_restore(flags);
            gui_console_add_line("CANNOT PAUSE TASK");
            return 1;
        }

        if (tasks[id].state == TASK_PAUSED) {
            scheduler_irq_restore(flags);
            gui_console_add_line("TASK ALREADY PAUSED");
            return 1;
        }

        tasks[id].state = TASK_PAUSED;
        scheduler_irq_restore(flags);

        gui_console_add_line("TASK PAUSED");
        return 1;
    }

    if (command_starts_with(command, "TASKRESUME ")) {
        uint32_t id;

        if (!parse_one_argument(command, "TASKRESUME ", &id)) {
            gui_console_add_line("USAGE: TASKRESUME ID");
            return 1;
        }

        uint64_t flags = scheduler_irq_save();

        if (id == 0 || id >= SCHEDULER_MAX_TASKS ||
            !tasks[id].used ||
            tasks[id].state != TASK_PAUSED) {
            scheduler_irq_restore(flags);
            gui_console_add_line("TASK IS NOT PAUSED");
            return 1;
        }

        tasks[id].state = TASK_READY;
        scheduler_irq_restore(flags);

        gui_console_add_line("TASK RESUMED");
        return 1;
    }

    if (command_starts_with(command, "TASKSTOP ")) {
        uint32_t id;

        if (!parse_one_argument(command, "TASKSTOP ", &id)) {
            gui_console_add_line("USAGE: TASKSTOP ID");
            return 1;
        }

        uint64_t flags = scheduler_irq_save();

        if (id == 0 || id >= SCHEDULER_MAX_TASKS ||
            !tasks[id].used || id == current_task) {
            scheduler_irq_restore(flags);
            gui_console_add_line("KERNEL OR CURRENT TASK PROTECTED");
            return 1;
        }

        if (tasks[id].state == TASK_TERMINATED) {
            scheduler_irq_restore(flags);
            gui_console_add_line("TASK ALREADY STOPPING");
            return 1;
        }

        tasks[id].state = TASK_TERMINATED;
        reap_mask |= (1U << id);
        scheduler_irq_restore(flags);

        gui_console_add_line("TASK STOP REQUESTED");
        gui_console_add_line("SAFE RECLAMATION PENDING");
        return 1;
    }

    if (text_equal(command, "SCHEDTEST")) {
        gui_console_add_line("SCHEDULER SELF-TEST");
        gui_console_add_line("CHECK: KERNEL TASK PRESENT");

        if (tasks[0].used &&
            tasks[0].state != TASK_TERMINATED) {
            gui_console_add_line("RESULT: PASS");
        } else {
            gui_console_add_line("RESULT: FAIL");
        }

        gui_console_add_line("CHECK: TASK SLOT LIMIT");
        show_task_stats();
        return 1;
    }

    if (text_equal(command, "APPSTOP DEMO")) {
        if(demo_remote){
            __atomic_store_n(&demo_cancel,1,__ATOMIC_RELEASE);
            gui_console_add_line("DEMO SMP STOP REQUESTED");
            return 1;
        }
        int found = 0;
        uint64_t flags = scheduler_irq_save();

        for (uint32_t i = 1; i < SCHEDULER_MAX_TASKS; i++) {
            if (tasks[i].used &&
                text_equal(tasks[i].name, "APP-DEMO") &&
                tasks[i].state != TASK_TERMINATED) {
                tasks[i].state = TASK_TERMINATED;
                reap_mask |= (1U << i);
                found = 1;
                break;
            }
        }

        if (found)
            demo_state = 1;

        scheduler_irq_restore(flags);

        if (found)
            gui_console_add_line("DEMO STOP REQUESTED");
        else
            gui_console_add_line("DEMO TASK NOT RUNNING");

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
        if(background.submit){
            __atomic_store_n(&demo_cancel,0,__ATOMIC_RELEASE);
            __atomic_store_n(&demo_progress,0,__ATOMIC_RELAXED);
            if(background.submit(demo_ap_application,0)){
                demo_remote=1;
                gui_console_add_line("DEMO RUNNING ON SMP BACKGROUND SCHEDULER");
                return 1;
            }
        }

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

    if (text_equal(command, "TASKMAN")) {
        show_tasks();
        show_task_stats();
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

/* Only invoked by the explicit MP smoke-test boot. Keep normal application
 * state unchanged after successful execution, and never free a live task. */
int scheduler_background_selftest(void){
    if(!background.submit||!background.collect||demo_remote||demo_state!=0)return 0;
    if(!scheduler_execute("APPLOAD DEMO")||!scheduler_execute("APPRUN DEMO")||!demo_remote)return 0;
    uint64_t start=timer_monotonic_ticks();
    for(unsigned i=0;i<50000000;i++){
        scheduler_background_poll();
        if(!demo_remote)break;
        if(timer_monotonic_ticks()-start>=500)break;
        __asm__ volatile("pause");
    }
    if(demo_remote){
        __atomic_store_n(&demo_cancel,1,__ATOMIC_RELEASE);
        return 0;
    }
    if(demo_state!=3||__atomic_load_n(&demo_progress,__ATOMIC_RELAXED)!=1000000ULL)return 0;
    demo_state=0;
    __atomic_store_n(&demo_progress,0,__ATOMIC_RELAXED);
    return 1;
}
