#ifndef INCLUDE_EXEC_WAIT_QUEUE_H_
#define INCLUDE_EXEC_WAIT_QUEUE_H_

#include <queue.h>

typedef struct wait_queue {
    queue_t processes;
} wait_queue_t;

uint8_t wait_queue_init(wait_queue_t* wq);
void wait_queue_destroy(wait_queue_t* wq);
uint8_t wait_queue_wait(wait_queue_t* wq);
uint8_t wait_queue_wake_one(wait_queue_t* wq);
size_t wait_queue_wake_all(wait_queue_t* wq);
uint8_t wait_queue_empty(wait_queue_t* wq);

#endif
