#include <stdint.h>
#include "process.h"
#include "gui.h"
#include "scheduler.h"

#define PROCESS_MAX 32
#define PROCESS_NAME_SIZE 16

typedef enum {
    PROCESS_READY = 0,
    PROCESS_RUNNING,
    PROCESS_BLOCKED,
    PROCESS_TERMINATED
} process_state_t;

typedef struct {
    uint32_t pid;
    uint32_t task_id;
    char name[PROCESS_NAME_SIZE];
    process_state_t state;
    int used;
    int system;
} process_t;

static process_t process_table[PROCESS_MAX];
static uint32_t next_pid = 1;

static int text_equal(const char *a, const char *b)
{
    uint32_t i = 0;

    while (a[i] && b[i]) {
        if (a[i] != b[i])
            return 0;
        i++;
    }

    return a[i] == b[i];
}

static int starts_with(const char *text, const char *prefix)
{
    uint32_t i = 0;

    while (prefix[i]) {
        if (text[i] != prefix[i])
            return 0;
        i++;
    }

    return 1;
}

static void copy_name(char *destination, const char *source)
{
    uint32_t i = 0;

    while (source[i] && i < PROCESS_NAME_SIZE - 1) {
        destination[i] = source[i];
        i++;
    }

    destination[i] = '\0';
}

static void number_text(uint32_t number, char *output)
{
    char reverse[12];
    uint32_t length = 0;

    if (!number) {
        output[0] = '0';
        output[1] = '\0';
        return;
    }

    while (number && length < sizeof(reverse)) {
        reverse[length++] = (char)('0' + number % 10);
        number /= 10;
    }

    for (uint32_t i = 0; i < length; i++)
        output[i] = reverse[length - 1 - i];

    output[length] = '\0';
}

static const char *state_name(process_state_t state)
{
    switch (state) {
        case PROCESS_READY: return "READY";
        case PROCESS_RUNNING: return "RUNNING";
        case PROCESS_BLOCKED: return "BLOCKED";
        case PROCESS_TERMINATED: return "TERMINATED";
        default: return "UNKNOWN";
    }
}

static process_t *find_pid(uint32_t pid)
{
    for (uint32_t i = 0; i < PROCESS_MAX; i++) {
        if (process_table[i].used &&
            process_table[i].pid == pid)
            return &process_table[i];
    }

    return 0;
}

static process_t *create_process(
    const char *name,
    int system,
    uint32_t task_id)
{
    for (uint32_t i = 0; i < PROCESS_MAX; i++) {
        if (!process_table[i].used) {
            process_t *p = &process_table[i];

            p->used = 1;
            p->pid = next_pid++;
            p->task_id = task_id;
            p->state = system ? PROCESS_RUNNING : PROCESS_READY;
            p->system = system;
            copy_name(p->name, name);

            return p;
        }
    }

    return 0;
}

static int parse_pid(const char *text, uint32_t *pid)
{
    uint32_t value = 0;

    if (!text || !text[0])
        return 0;

    for (uint32_t i = 0; text[i]; i++) {
        if (text[i] < '0' || text[i] > '9')
            return 0;

        uint32_t digit = (uint32_t)(text[i] - '0');

        if (value > (0xFFFFFFFFU - digit) / 10U)
            return 0;

        value = value * 10U + digit;
    }

    if (!value)
        return 0;

    *pid = value;
    return 1;
}

static void sync_process_states(void)
{
    for (uint32_t i = 0; i < PROCESS_MAX; i++) {
        process_t *p = &process_table[i];

        if (!p->used || p->system)
            continue;

        uint32_t state = scheduler_process_state(p->task_id);

        switch (state) {
            case 1: p->state = PROCESS_READY; break;
            case 2: p->state = PROCESS_RUNNING; break;
            case 3: p->state = PROCESS_BLOCKED; break;
            case 4: p->state = PROCESS_TERMINATED; break;
            default: p->state = PROCESS_TERMINATED; break;
        }
    }
}

static void show_processes(void)
{
    sync_process_states();

    uint32_t count = 0;
    gui_console_add_line("PID  TASK NAME       STATE");

    for (uint32_t i = 0; i < PROCESS_MAX; i++) {
        process_t *p = &process_table[i];

        if (!p->used)
            continue;

        char line[64] = {0};
        char pid_text[12];
        char task_text[12];
        uint32_t pos = 0;

        number_text(p->pid, pid_text);
        number_text(p->task_id, task_text);

        const char *prefix = "PID ";
        while (*prefix)
            line[pos++] = *prefix++;

        for (uint32_t j = 0; pid_text[j]; j++)
            line[pos++] = pid_text[j];

        line[pos++] = ' ';
        line[pos++] = 'T';

        for (uint32_t j = 0; task_text[j] && pos < 20; j++)
            line[pos++] = task_text[j];

        line[pos++] = ' ';

        for (uint32_t j = 0;
             p->name[j] && pos < 37; j++)
            line[pos++] = p->name[j];

        line[pos++] = ' ';
        line[pos++] = ' ';

        const char *state = state_name(p->state);

        while (*state && pos < sizeof(line) - 1)
            line[pos++] = *state++;

        line[pos] = '\0';
        gui_console_add_line(line);
        count++;
    }

    char total[32] = "TOTAL PROCESSES: ";
    char number[12];
    number_text(count, number);

    uint32_t pos = 17;
    for (uint32_t i = 0; number[i]; i++)
        total[pos++] = number[i];

    total[pos] = '\0';
    gui_console_add_line(total);
}

static void show_process_info(void)
{
    sync_process_states();

    uint32_t ready = 0;
    uint32_t running = 0;
    uint32_t blocked = 0;
    uint32_t terminated = 0;
    uint32_t total = 0;

    for (uint32_t i = 0; i < PROCESS_MAX; i++) {
        if (!process_table[i].used)
            continue;

        total++;

        switch (process_table[i].state) {
            case PROCESS_READY: ready++; break;
            case PROCESS_RUNNING: running++; break;
            case PROCESS_BLOCKED: blocked++; break;
            case PROCESS_TERMINATED: terminated++; break;
        }
    }

    char number[12];
    char line[40];

    gui_console_add_line("DEVIL OS PROCESS MANAGER");
    gui_console_add_line("PROCESS TABLE CAPACITY: 32");

#define SHOW_COUNT(label, value) do { \
    number_text((value), number); \
    uint32_t q = 0; \
    const char *s = (label); \
    while (*s) line[q++] = *s++; \
    for (uint32_t z = 0; number[z]; z++) line[q++] = number[z]; \
    line[q] = '\0'; \
    gui_console_add_line(line); \
} while (0)

    SHOW_COUNT("TOTAL: ", total);
    SHOW_COUNT("READY: ", ready);
    SHOW_COUNT("RUNNING: ", running);
    SHOW_COUNT("BLOCKED: ", blocked);
    SHOW_COUNT("TERMINATED: ", terminated);

#undef SHOW_COUNT

    gui_console_add_line("MODE: SCHEDULER INTEGRATED");
    gui_console_add_line("TASKS: REAL KERNEL TASKS");
}

static int create_from_command(const char *argument)
{
    char name[PROCESS_NAME_SIZE];
    uint32_t i = 0;
    uint32_t n = 0;

    while (argument[i] == ' ')
        i++;

    if (!argument[i]) {
        gui_console_add_line("USAGE: CREATE NAME");
        return 1;
    }

    while (argument[i] && argument[i] != ' ') {
        if (n >= PROCESS_NAME_SIZE - 1) {
            gui_console_add_line("NAME TOO LONG (MAX 15)");
            return 1;
        }

        name[n++] = argument[i++];
    }

    name[n] = '\0';

    while (argument[i] == ' ')
        i++;

    if (argument[i]) {
        gui_console_add_line("USE ONE-WORD PROCESS NAME");
        return 1;
    }

    int task_id = scheduler_process_create(name);

    if (task_id <= 0) {
        gui_console_add_line("NO SCHEDULER TASK SLOT");
        return 1;
    }

    process_t *p = create_process(name, 0, (uint32_t)task_id);

    if (!p) {
        scheduler_process_stop((uint32_t)task_id);
        gui_console_add_line("PROCESS TABLE FULL");
        return 1;
    }

    char line[48] = "PROCESS CREATED PID: ";
    char number[12];
    number_text(p->pid, number);

    uint32_t pos = 22;
    for (uint32_t j = 0; number[j]; j++)
        line[pos++] = number[j];

    line[pos] = '\0';
    gui_console_add_line(line);

    gui_console_add_line("SCHEDULER TASK CREATED");
    return 1;
}

static int change_process_state(
    const char *argument,
    int operation)
{
    uint32_t pid;

    while (*argument == ' ')
        argument++;

    if (!parse_pid(argument, &pid)) {
        gui_console_add_line("INVALID PID");
        return 1;
    }

    process_t *p = find_pid(pid);

    if (!p) {
        gui_console_add_line("PROCESS NOT FOUND");
        return 1;
    }

    if (p->state == PROCESS_TERMINATED) {
        gui_console_add_line("PROCESS ALREADY TERMINATED");
        return 1;
    }

    if (p->system) {
        gui_console_add_line("SYSTEM PROCESS PROTECTED");
        return 1;
    }

    int success = 0;

    if (operation == 0) {
        success = scheduler_process_stop(p->task_id);

        if (success) {
            p->state = PROCESS_TERMINATED;
            gui_console_add_line("PROCESS STOP REQUESTED");
            gui_console_add_line("SAFE RECLAMATION PENDING");
        } else {
            gui_console_add_line("PROCESS STOP FAILED");
        }
    } else if (operation == 1) {
        success = scheduler_process_pause(p->task_id);

        if (success) {
            p->state = PROCESS_BLOCKED;
            gui_console_add_line("PROCESS BLOCKED");
        } else {
            gui_console_add_line("PROCESS CANNOT BE BLOCKED");
        }
    } else {
        success = scheduler_process_resume(p->task_id);

        if (success) {
            p->state = PROCESS_READY;
            gui_console_add_line("PROCESS UNBLOCKED");
        } else {
            gui_console_add_line("PROCESS IS NOT BLOCKED");
        }
    }

    return 1;
}

void process_init(void)
{
    for (uint32_t i = 0; i < PROCESS_MAX; i++) {
        process_table[i].used = 0;
        process_table[i].pid = 0;
        process_table[i].task_id = 0;
        process_table[i].name[0] = '\0';
        process_table[i].state = PROCESS_TERMINATED;
        process_table[i].system = 0;
    }

    next_pid = 1;

    /* Scheduler slot zero is the protected kernel task. */
    create_process("KERNEL", 1, 0);
}

int process_execute(const char *command)
{
    if (text_equal(command, "PS")) {
        show_processes();
        return 1;
    }

    if (text_equal(command, "PROC")) {
        show_process_info();
        return 1;
    }

    if (starts_with(command, "CREATE "))
        return create_from_command(command + 7);

    if (starts_with(command, "KILL "))
        return change_process_state(command + 5, 0);

    if (starts_with(command, "BLOCK "))
        return change_process_state(command + 6, 1);

    if (starts_with(command, "UNBLOCK "))
        return change_process_state(command + 8, 2);

    return scheduler_execute(command);
}
