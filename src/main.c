#include "config.h"
#include "queue.h"

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <poll.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    Config config;
    Queue events, records, replies;
    FILE *log;
    int timer, stop;
    atomic_bool failed;
} System;

static void record(System *system, const char *format, ...)
{
    Message message = {.kind = RECORD};
    va_list args;
    va_start(args, format);
    vsnprintf(message.text, sizeof message.text, format, args);
    va_end(args);
    queue_push(&system->records, message);
}

static FILE *open_log(const char *path, const struct stat *config_info)
{
    int fd = open(path, O_WRONLY | O_APPEND | O_CREAT | O_NOFOLLOW |
                       O_CLOEXEC | O_NONBLOCK, 0600);
    if (fd < 0) {
        return NULL;
    }
    struct stat info;
    if (fstat(fd, &info) < 0) {
        int error = errno;
        close(fd);
        errno = error;
        return NULL;
    }
    if (!S_ISREG(info.st_mode) || info.st_nlink != 1 ||
        (info.st_dev == config_info->st_dev && info.st_ino == config_info->st_ino)) {
        close(fd);
        errno = EINVAL;
        return NULL;
    }
    if (flock(fd, LOCK_EX | LOCK_NB) < 0 || fchmod(fd, 0600) < 0) {
        int error = errno;
        close(fd);
        errno = error;
        return NULL;
    }
    FILE *file = fdopen(fd, "a");
    if (!file) {
        int error = errno;
        close(fd);
        errno = error;
    }
    return file;
}

static void *logger(void *arg)
{
    System *system = arg;
    Message item;
    bool writable = true;
    while (queue_pop(&system->records, &item)) {
        if (!writable) {
            continue;  /* Continue draining to unblock the producers. */
        }
        char timestamp[32] = "hora-indisponivel";
        time_t now = time(NULL);
        struct tm local;
        if (localtime_r(&now, &local)) {
            strftime(timestamp, sizeof timestamp, "%Y-%m-%dT%H:%M:%S%z", &local);
        }
        if (fprintf(system->log, "%s | %s\n", timestamp, item.text) < 0 ||
            fflush(system->log) == EOF) {
            perror("falha na gravação do log");
            atomic_store(&system->failed, true);
            writable = false;
        }
    }
    return NULL;
}

static ssize_t read_counter(int fd, uint64_t *value)
{
    ssize_t bytes;
    do {
        bytes = read(fd, value, sizeof *value);
    } while (bytes < 0 && errno == EINTR);
    return bytes;
}

static void *monitor(void *arg)
{
    System *system = arg;
    struct pollfd fds[] = {
        {.fd = system->stop, .events = POLLIN},
        {.fd = system->timer, .events = POLLIN}
    };
    for (;;) {
        int ready = poll(fds, 2, -1);
        if (ready < 0 && errno == EINTR) {
            continue;
        }
        if (ready > 0 && (fds[0].revents & POLLIN)) {
            return NULL;
        }
        Message event = {.kind = AUDIT};
        if (ready <= 0 || fds[0].revents || !(fds[1].revents & POLLIN) ||
            read_counter(system->timer, &event.ticks) != sizeof event.ticks) {
            atomic_store(&system->failed, true);
            queue_push(&system->events, (Message){.kind = SENSOR_FAILURE});
            return NULL;
        }
        if (!queue_push(&system->events, event)) {
            return NULL;
        }
    }
}

static void *controller(void *arg)
{
    System *system = arg;
    int occupied = 0;
    int capacity = system->config.capacity;
    uint64_t audits = 0;
    Message item;
    record(system, "INICIO capacidade=%d intervalo_ms=%d", capacity,
           system->config.interval_ms);
    while (queue_pop(&system->events, &item)) {
        if (item.kind == AUDIT) {
            ++audits;
            record(system, "AUDITORIA_SENSOR periodos=%" PRIu64 " ocupadas=%d livres=%d",
                   item.ticks, occupied, capacity - occupied);
            continue;
        }
        if (item.kind == SENSOR_FAILURE) {
            record(system, "ERRO_SENSOR falha no temporizador ou na espera");
            continue;
        }

        const char *type;
        const char *description;
        switch (item.kind) {
        case ENTRY:
            if (occupied < capacity) {
                ++occupied;
                type = "ENTRADA_OK";
                description = "Cancela liberada: entrada registrada";
            } else {
                type = "ENTRADA_NEGADA";
                description = "Cancela fechada: estacionamento cheio";
            }
            break;
        case EXIT_CAR:
            if (occupied > 0) {
                --occupied;
                type = "SAIDA_OK";
                description = "Cancela liberada: saída registrada";
            } else {
                type = "SAIDA_NEGADA";
                description = "Cancela fechada: estacionamento vazio";
            }
            break;
        case STATUS:
            type = "CONSULTA";
            description = "Estado atual";
            break;
        default:
            type = "COMANDO_INVALIDO";
            description = "Comando inválido. Use 0, 1, 2 ou 3";
            break;
        }
        record(system, "%s ocupadas=%d livres=%d", type, occupied, capacity - occupied);
        Message reply = {.kind = REPLY};
        snprintf(reply.text, sizeof reply.text, "%s | Ocupadas: %d/%d | Livres: %d",
                 description, occupied, capacity, capacity - occupied);
        if (item.kind == STATUS) {
            size_t used = strlen(reply.text);
            snprintf(reply.text + used, sizeof reply.text - used,
                     " | Amostras do monitor: %" PRIu64, audits);
        }
        queue_push(&system->replies, reply);
    }
    record(system, "ENCERRAMENTO ocupadas=%d livres=%d", occupied, capacity - occupied);
    return NULL;
}

static int run_menu(System *system)
{
    char command[32];
    puts("Mini SO de Controle | Estacionamento");
    for (;;) {
        fputs("\n1 Entrada | 2 Saída | 3 Estado | 0 Encerrar\n> ", stdout);
        fflush(stdout);
        LineStatus status = read_line(stdin, command, sizeof command);
        if (status == LINE_END) {
            break;
        }
        if (status == LINE_ERROR) {
            perror("leitura da entrada");
            record(system, "ERRO_ENTRADA falha na leitura do terminal");
            return -1;
        }
        if (status == LINE_OK && strcmp(command, "0") == 0) {
            break;
        }
        Kind kind = INVALID;
        if (status == LINE_OK && command[0] && command[1] == '\0') {
            switch (command[0]) {
            case '1': kind = ENTRY; break;
            case '2': kind = EXIT_CAR; break;
            case '3': kind = STATUS; break;
            }
        }
        Message reply;
        if (!queue_push(&system->events, (Message){.kind = kind}) ||
            !queue_pop(&system->replies, &reply)) {
            return -1;
        }
        puts(reply.text);
    }
    return 0;
}

static int run_workers(System *system)
{
    pthread_t threads[3];
    void *(*const tasks[])(void *) = {logger, controller, monitor};
    size_t started = 0;
    for (; started < 3; ++started) {
        int error = pthread_create(&threads[started], NULL, tasks[started], system);
        if (error != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(error));
            record(system, "ERRO_INICIALIZACAO trabalhador=%zu codigo=%d", started, error);
            break;
        }
    }
    int result = started == 3 ? run_menu(system) : -1;

    /* Stop the producer, then drain events and finally drain log records. */
    if (started == 3) {
        uint64_t signal_value = 1;
        ssize_t bytes;
        do {
            bytes = write(system->stop, &signal_value, sizeof signal_value);
        } while (bytes < 0 && errno == EINTR);
        pthread_join(threads[2], NULL);
    }
    queue_close(&system->events);
    if (started >= 2) {
        pthread_join(threads[1], NULL);
    }
    queue_close(&system->records);
    if (started >= 1) {
        pthread_join(threads[0], NULL);
    }
    return result;
}

static int initialize_timer(System *system)
{
    system->timer = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC);
    if (system->timer < 0) {
        return -1;
    }
    int milliseconds = system->config.interval_ms;
    const struct timespec interval = {
        .tv_sec = milliseconds / 1000, .tv_nsec = (milliseconds % 1000) * 1000000L
    };
    struct itimerspec schedule = {.it_interval = interval, .it_value = interval};
    return timerfd_settime(system->timer, 0, &schedule, NULL);
}

int main(int argc, char **argv)
{
    if (argc > 3) {
        fprintf(stderr, "Uso: %s [config.txt] [eventos.log]\n", argv[0]);
        return EXIT_FAILURE;
    }
    const char *config_path = argc > 1 ? argv[1] : "config.txt";
    const char *log_path = argc > 2 ? argv[2] : "eventos.log";
    System system = {.timer = -1, .stop = -1};
    atomic_init(&system.failed, false);
    int result = EXIT_FAILURE;
    Queue *queues[] = {&system.events, &system.records, &system.replies};
    size_t initialized = 0;

    if (load_config(config_path, &system.config) != 0) {
        return result;
    }
    struct stat config_info;
    if (stat(config_path, &config_info) < 0) {
        perror(config_path);
        return result;
    }
    system.log = open_log(log_path, &config_info);
    if (!system.log) {
        perror(log_path);
        return result;
    }
    for (; initialized < 3; ++initialized) {
        int error = queue_init(queues[initialized]);
        if (error != 0) {
            fprintf(stderr, "Inicialização da fila: %s\n", strerror(error));
            goto cleanup;
        }
    }
    system.stop = eventfd(0, EFD_CLOEXEC);
    if (system.stop < 0 || initialize_timer(&system) < 0) {
        perror("Inicialização do monitor");
        goto cleanup;
    }
    if (run_workers(&system) == 0 && !atomic_load(&system.failed)) {
        result = EXIT_SUCCESS;
    }

cleanup:
    while (initialized > 0) {
        queue_destroy(queues[--initialized]);
    }
    if (system.timer >= 0) {
        close(system.timer);
    }
    if (system.stop >= 0) {
        close(system.stop);
    }
    if (fclose(system.log) == EOF) {
        perror("Fechamento do log");
        result = EXIT_FAILURE;
    }
    if (result == EXIT_SUCCESS) {
        puts("Sistema encerrado. Registros gravados.");
    }
    return result;
}
