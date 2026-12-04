
#include "shmdf.h"

static volatile sig_atomic_t exitRQ = 0;
static int custom_proc_fd[CUSTOM_PROC_LEN] = {0};

int fd_proc_stat, fd_proc_loadavg, fd_proc_uptime;
int fd_proc_meminfo, fd_proc_vmstat, fd_proc_swaps;
int fd_proc_mounts, fd_proc_diskstats;
int fd_dev_kmsg;

static void signal_handler(int signo);
static int8_t signals_init(void);
static void closeFiles(void);
static int8_t openFiles(void);

int main(void) {
    openlog(__FILE__, LOG_PID | LOG_CONS, LOG_DAEMON);

    if(signals_init() == FAIL) {
        goto CLOSE_LOG;
    }

    if(openFiles() == FAIL) {
        goto CLOSE_FILES;
    }

    while(!exitRQ) {

    }


    return PASS;

CLOSE_FILES:
    closeFiles();

CLOSE_LOG:
    closelog();

    return FAIL;
}

static void closeFiles(void) {

}

static int8_t openFiles(void) {
    int fd = open(FILEPATH_CPU_1, O_RDONLY);
    if(fd == -1) {
        syslog(LOG_ERR, "openfile(%d) failed: %s", fd, strerror(errno));
        return FAIL;
    }

    for(int iter = 0; iter < CUSTOM_PROC_LEN; iter++) {
        custom_proc_fd = -1;
    }

    return PASS;
}


static int8_t signals_init(void) {
    struct sigaction sa = {0};
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    if (sigaction(SIGINT, &sa, NULL) != PASS) {
        syslog(LOG_ERR, "sigaction(SIGINT) failed: %s", strerror(errno));
        return FAIL;
    }
    if (sigaction(SIGTERM, &sa, NULL) != PASS) {
        syslog(LOG_ERR, "sigaction(SIGTERM) failed: %s", strerror(errno));
        return FAIL;
    }

    return PASS;
}

static void signal_handler(int signo) {
    if (signo == SIGINT || signo == SIGTERM) {
        exitRQ = signo;
    }
}
