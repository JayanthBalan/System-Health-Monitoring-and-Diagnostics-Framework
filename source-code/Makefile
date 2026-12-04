
CC ?= $(CROSS_COMPILE)gcc
CFLAGS ?= -g -Wall -Wextra -Werror
LDFLAGS ?= -pthread -lrt

all: shmdf-poll

shmdf-poll: shmdf-poll.c shmdf-poll.h
	$(CC) $(CFLAGS) shmdf-poll.c -o shmdf-poll $(LDFLAGS)

clean:
	rm -f shmdf-poll

.PHONY: all clean
