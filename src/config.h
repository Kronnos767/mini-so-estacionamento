#ifndef CONFIG_H
#define CONFIG_H

#include <stddef.h>
#include <stdio.h>

typedef struct {
    int capacity;
    int interval_ms;
} Config;

typedef enum { LINE_OK, LINE_INVALID, LINE_END, LINE_ERROR } LineStatus;

LineStatus read_line(FILE *stream, char *buffer, size_t capacity);
int load_config(const char *path, Config *config);

#endif
