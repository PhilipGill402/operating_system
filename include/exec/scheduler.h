#ifndef INCLUDE_EXEC_SCHEDULER_H_
#define INCLUDE_EXEC_SCHEDULER_H_

#include <stdint.h>
#include "exec/process.h"

uint8_t scheduler_init(void);
_Noreturn void scheduler_start(void);
uint8_t scheduler_admit(process_t* proc);
process_t* scheduler_get_current(void);
void scheduler_schedule(void);
void scheduler_yield(void);
_Noreturn void scheduler_exit_current(void);
void scheduler_block_current(void);
uint8_t scheduler_wake(process_t* proc);
void scheduler_tick(void);

#endif // !INCLUDE_EXEC_SCHEDULER_H_
