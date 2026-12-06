
CC ?= $(CROSS_COMPILE)gcc
CFLAGS ?= -g -Wall -Wextra -Werror
LDFLAGS ?= -pthread -lrt

all: shmdf-poll

shmdf-poll: shmdf.c shmdf.h helper.c
	$(CC) $(CFLAGS) shmdf.c helper.c -o shmdf-poll $(LDFLAGS)

clean: 
	rm -f shmdf-poll

.PHONY: all clean
