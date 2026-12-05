#ifndef DEVIL_SCHEDULER_H
#define DEVIL_SCHEDULER_H

#include <stdint.h>

void scheduler_init(void);
uint64_t *scheduler_tick(uint64_t *frame);
int scheduler_execute(const char *command);


#define SCHEDULER_TASK_NAME_SIZE 16

typedef struct {
    uint32_t id;
    char name[SCHEDULER_TASK_NAME_SIZE];
    uint32_t state;
    uint32_t priority;
    uint64_t ticks;
} scheduler_task_info_t;

typedef struct {
    uint32_t total;
    uint32_t ready;
    uint32_t running;
    uint32_t paused;
    uint32_t terminated;
    uint64_t context_switches;
    uint64_t total_task_ticks;
    uint64_t pit_ticks;
} scheduler_stats_t;

int scheduler_process_create(const char *name);
int scheduler_process_pause(uint32_t id);
int scheduler_process_resume(uint32_t id);
int scheduler_process_stop(uint32_t id);
uint32_t scheduler_process_state(uint32_t id);

uint32_t scheduler_get_snapshot(
    scheduler_task_info_t *output,
    uint32_t capacity,
    scheduler_stats_t *stats
);

#endif
