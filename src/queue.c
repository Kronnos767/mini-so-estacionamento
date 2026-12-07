#include "queue.h"

int queue_init(Queue *queue)
{
    queue->head = 0;
    queue->count = 0;
    queue->closed = false;

    int error = pthread_mutex_init(&queue->mutex, NULL);
    if (error != 0) {
        return error;
    }
    error = pthread_cond_init(&queue->readable, NULL);
    if (error != 0) {
        pthread_mutex_destroy(&queue->mutex);
        return error;
    }
    error = pthread_cond_init(&queue->writable, NULL);
    if (error != 0) {
        pthread_cond_destroy(&queue->readable);
        pthread_mutex_destroy(&queue->mutex);
    }
    return error;
}

bool queue_push(Queue *queue, Message message)
{
    pthread_mutex_lock(&queue->mutex);
    while (queue->count == QUEUE_CAPACITY && !queue->closed) {
        pthread_cond_wait(&queue->writable, &queue->mutex);
    }
    bool accepted = !queue->closed;
    if (accepted) {
        size_t tail = (queue->head + queue->count) % QUEUE_CAPACITY;
        queue->slots[tail] = message;
        ++queue->count;
        pthread_cond_signal(&queue->readable);
    }
    pthread_mutex_unlock(&queue->mutex);
    return accepted;
}

bool queue_pop(Queue *queue, Message *message)
{
    pthread_mutex_lock(&queue->mutex);
    while (queue->count == 0 && !queue->closed) {
        pthread_cond_wait(&queue->readable, &queue->mutex);
    }
    bool available = queue->count != 0;
    if (available) {
        *message = queue->slots[queue->head];
        queue->head = (queue->head + 1) % QUEUE_CAPACITY;
        --queue->count;
        pthread_cond_signal(&queue->writable);
    }
    pthread_mutex_unlock(&queue->mutex);
    return available;
}

void queue_close(Queue *queue)
{
    pthread_mutex_lock(&queue->mutex);
    queue->closed = true;
    pthread_cond_broadcast(&queue->readable);
    pthread_cond_broadcast(&queue->writable);
    pthread_mutex_unlock(&queue->mutex);
}

void queue_destroy(Queue *queue)
{
    pthread_cond_destroy(&queue->writable);
    pthread_cond_destroy(&queue->readable);
    pthread_mutex_destroy(&queue->mutex);
}
