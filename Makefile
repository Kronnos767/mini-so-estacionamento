CC ?= cc
CFLAGS ?= -O2
CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -pthread
CPPFLAGS += -D_POSIX_C_SOURCE=200809L

.PHONY: all clean
all: mini_so

mini_so: src/main.c src/config.c src/queue.c src/config.h src/queue.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) src/main.c src/config.c src/queue.c $(LDLIBS) -o $@

clean:
	rm -f mini_so
