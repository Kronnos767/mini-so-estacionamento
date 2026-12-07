#include "config.h"

#include <ctype.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

LineStatus read_line(FILE *stream, char *buffer, size_t capacity)
{
    size_t length = 0;
    bool invalid = false;
    int ch;
    while ((ch = fgetc(stream)) != EOF && ch != '\n') {
        if (ch == '\0' || length + 1 >= capacity) {
            invalid = true;
        } else {
            buffer[length++] = (char)ch;
        }
    }
    buffer[length] = '\0';
    if (ferror(stream)) {
        return LINE_ERROR;
    }
    if (ch == EOF && length == 0 && !invalid) {
        return LINE_END;
    }
    return invalid ? LINE_INVALID : LINE_OK;
}

static char *trim(char *text)
{
    while (isspace((unsigned char)*text)) {
        ++text;
    }
    size_t length = strlen(text);
    while (length > 0 && isspace((unsigned char)text[length - 1])) {
        text[--length] = '\0';
    }
    return text;
}

static bool set_value(Config *config, const char *key, const char *text)
{
    if (!isdigit((unsigned char)text[0])) {
        return false;
    }
    char *end;
    long value = strtol(text, &end, 10);
    if (*end != '\0') {
        return false;
    }
    if (strcmp(key, "capacidade") == 0 && !config->capacity &&
        value >= 1 && value <= 1000) {
        config->capacity = (int)value;
        return true;
    }
    if (strcmp(key, "intervalo_ms") == 0 && !config->interval_ms &&
        value >= 100 && value <= 60000) {
        config->interval_ms = (int)value;
        return true;
    }
    return false;
}

int load_config(const char *path, Config *config)
{
    FILE *file = fopen(path, "r");
    if (!file) {
        perror(path);
        return -1;
    }
    *config = (Config){0};
    char buffer[128];
    LineStatus status;
    size_t line = 0;
    int result = 0;
    while ((status = read_line(file, buffer, sizeof buffer)) != LINE_END) {
        ++line;
        char *input = trim(buffer);
        if (status == LINE_OK && (*input == '\0' || *input == '#')) {
            continue;
        }
        char *equals = strchr(input, '=');
        if (status == LINE_OK && equals) {
            *equals = '\0';
            if (set_value(config, trim(input), trim(equals + 1))) {
                continue;
            }
        }
        fprintf(stderr, "%s:%zu: configuração inválida.\n", path, line);
        result = -1;
        break;
    }
    if (fclose(file) != 0) {
        perror(path);
        result = -1;
    }
    if (result == 0 && (!config->capacity || !config->interval_ms)) {
        fprintf(stderr, "%s: informe capacidade e intervalo_ms.\n", path);
        result = -1;
    }
    return result;
}
