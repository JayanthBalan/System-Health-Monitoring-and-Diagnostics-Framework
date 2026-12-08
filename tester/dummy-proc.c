
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <signal.h>
#include <errno.h>
#include <string.h>
#include <time.h>

#define DEVICE_PATH "/dev/process-register"
#define LOG_FILEPATH "/tmp/dummy-process.log"

#define NORMAL_DURATION 5
#define CPU_BURST_DURATION 15

static volatile sig_atomic_t stop_requested = 0;

static void handle_signal(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

static void log_message(FILE *log, const char *message)
{
    printf("%s\n", message);
    fflush(stdout);

    if(log) {
        fprintf(log, "%s\n", message);
        fflush(log);
    }
}

static int register_process(void)
{
    int fd;
    pid_t pid = getpid();
    ssize_t written;

    fd = open(DEVICE_PATH, O_WRONLY);
    if(fd < 0) {
        perror("Failed to open process register");
        return -1;
    }

    do {
        written = write(fd, &pid, sizeof(pid));
    } while(written < 0 && errno == EINTR);

    if(written != sizeof(pid)) {
        if(written < 0) {
            perror("Failed to register PID");
        }
        else {
            fprintf(stderr, "Incomplete PID registration\n");
        }

        close(fd);
        return -1;
    }

    close(fd);

    printf("Successfully registered PID: %d\n", (int)pid);
    return 0;
}

static void normal_activity(FILE *log)
{
    char message[128];

    for(int i = 0; i < NORMAL_DURATION && !stop_requested; i++) {
        snprintf(message, sizeof(message), "PID %d: Normal operation, iteration %d", (int)getpid(), i + 1);
        log_message(log, message);
        sleep(1);
    }
}

static void cpu_stress(FILE *log)
{
    volatile uint64_t counter = 0;
    time_t start_time = time(NULL);
    char message[128];

    snprintf(message, sizeof(message), "PID %d: Starting CPU stress test", (int)getpid());
    log_message(log, message);

    while(!stop_requested) {
        counter++;

        if((counter & 0xFFFFF) == 0) {
            if(time(NULL) - start_time >= CPU_BURST_DURATION) {
                break;
            }
        }
    }

    snprintf(message, sizeof(message), "PID %d: CPU stress test completed, iterations: %llu", (int)getpid(), (unsigned long long)counter);
    log_message(log, message);
}

int main(void)
{
    struct sigaction action;
    FILE *log;

    memset(&action, 0, sizeof(action));
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);

    sigaction(SIGTERM, &action, NULL);
    sigaction(SIGINT, &action, NULL);

    log = fopen(LOG_FILEPATH, "a");

    printf("\nDummy Process Started. PID: %d\n", (int)getpid());

    if(register_process() < 0) {
        if(log) {
            fclose(log);
        }
        return EXIT_FAILURE;
    }

    log_message(log, "Dummy process registered successfully");

    while(!stop_requested) {
        normal_activity(log);

        if(stop_requested) {
            break;
        }

        cpu_stress(log);
    }

    log_message(log, "Dummy process shutting down");

    if(log) {
        fclose(log);
    }

    return EXIT_SUCCESS;
}
