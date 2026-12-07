#ifndef QUEUE_H
#define QUEUE_H

#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { QUEUE_CAPACITY = 16, MESSAGE_SIZE = 192 };

typedef enum {
    ENTRY, EXIT_CAR, STATUS, INVALID, AUDIT, SENSOR_FAILURE, RECORD, REPLY
} Kind;

typedef struct {
    Kind kind;
    uint64_t ticks;
    char text[MESSAGE_SIZE];
} Message;

typedef struct {
    Message slots[QUEUE_CAPACITY];
    size_t head, count;
    bool closed;
    pthread_mutex_t mutex;
    pthread_cond_t readable, writable;
} Queue;

int queue_init(Queue *queue);
bool queue_push(Queue *queue, Message message);
bool queue_pop(Queue *queue, Message *message);
void queue_close(Queue *queue);
void queue_destroy(Queue *queue);

#endif
