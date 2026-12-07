
CC ?= $(CROSS_COMPILE)gcc
CFLAGS ?= -g -Wall -Wextra -Werror -pthread
LDFLAGS ?= -pthread -lrt

all: shmdf-poll

shmdf-poll: shmdf.c shmdf.h diag-helper.c
	$(CC) $(CFLAGS) shmdf.c diag-helper.c -o shmdf-poll $(LDFLAGS)

clean: 
	rm -f shmdf-poll

.PHONY: all clean
