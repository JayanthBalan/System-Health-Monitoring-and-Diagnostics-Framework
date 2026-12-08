
CC ?= $(CROSS_COMPILE)gcc
CFLAGS ?= -g -Wall -Wextra -Werror -pthread
LDFLAGS ?= -lrt

all: dummy-proc

dummy-proc: dummy-proc.c
	$(CC) $(CFLAGS) dummy-proc.c -o dummy-proc $(LDFLAGS)

clean: 
	rm -f dummy-proc

.PHONY: all clean
