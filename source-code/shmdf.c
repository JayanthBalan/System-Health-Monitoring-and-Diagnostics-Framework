
#include "shmdf.h"

static volatile sig_atomic_t exitRQ = 0;
static int custom_proc_fd[CUSTOM_PROC_LEN];
static int custom_proc_idx = 0;

static struct timespec ts;
static struct tm tm_info;

int fd_proc_stat = -1, fd_proc_loadavg = -1;
int fd_proc_meminfo = -1;
int fd_proc_mounts = -1;

static void signal_handler(int signo);
static int signals_init(void);
static void closeFiles(void);
static int openFiles(void);
static inline int daemon_init(void);

int main(void) {
    int exit_proc = EXIT_SUCCESS;

    if(daemon_init() == EXIT_FAILURE) {
        exit_proc = EXIT_FAILURE;
        goto EXIT_PROCESS;
    }
    
    openlog("__shmdf__", LOG_PID | LOG_CONS, LOG_DAEMON);

    if(signals_init() == EXIT_FAILURE) {
        exit_proc = EXIT_FAILURE;
        goto CLOSE_LOG;
    }

    if(openFiles() == EXIT_FAILURE) {
        exit_proc = EXIT_FAILURE;
        goto CLOSE_LOG;
    }

    while(!exitRQ) {

    }

CLOSE_FILES:
    closeFiles();

CLOSE_LOG:
    closelog();

EXIT_PROCESS:
    return exit_proc;
}

static inline int daemon_init(void) {
    if (daemon(0, 0) == -1) {
        perror("daemon");
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

static void closeFiles(void) {
    close(fd_proc_stat);
    close(fd_proc_loadavg);
    close(fd_proc_meminfo);
    close(fd_proc_mounts);

    for(int idx = 0; idx < CUSTOM_PROC_LEN; idx++) {
        if(custom_proc_fd[idx] != -1) {
            close(custom_proc_fd[idx]);
            custom_proc_fd[idx] = -1;
        }
    }

    return;
}

static int openFiles(void) {
    int fd;

    for(int iter = 0; iter < CUSTOM_PROC_LEN; iter++) {
        custom_proc_fd[iter] = -1;
    }

    fd = open(FILEPATH_CPU_1, O_RDONLY | O_CLOEXEC);
    if(fd == -1) {
        syslog(LOG_ERR, "openfile(%d) EXIT_FAILUREed: %s", fd, strerror(errno));
        return EXIT_FAILURE;
    }
    fd_proc_stat = fd;
    fd = open(FILEPATH_CPU_2, O_RDONLY | O_CLOEXEC);
    if(fd == -1) {
        syslog(LOG_ERR, "openfile(%d) EXIT_FAILUREed: %s", fd, strerror(errno));
        close(fd_proc_stat);
        return EXIT_FAILURE;
    }
    fd_proc_loadavg = fd;
    fd = open(FILEPATH_MEMORY, O_RDONLY | O_CLOEXEC);
    if(fd == -1) {
        syslog(LOG_ERR, "openfile(%d) EXIT_FAILUREed: %s", fd, strerror(errno));
        close(fd_proc_stat);
        close(fd_proc_loadavg);
        return EXIT_FAILURE;
    }
    fd_proc_meminfo = fd;
    fd = open(FILEPATH_STORAGE, O_RDONLY | O_CLOEXEC);
    if(fd == -1) {
        syslog(LOG_ERR, "openfile(%d) EXIT_FAILUREed: %s", fd, strerror(errno));
        close(fd_proc_stat);
        close(fd_proc_loadavg);
        close(fd_proc_meminfo);
        return EXIT_FAILURE;
    }
    fd_proc_mounts = fd;

    return EXIT_SUCCESS;
}

static int signals_init(void) {
    struct sigaction sa = {0};
    sa.sa_handler = signal_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    if (sigaction(SIGINT, &sa, NULL) == -1) {
        syslog(LOG_ERR, "sigaction(SIGINT) EXIT_FAILUREed: %s", strerror(errno));
        return EXIT_FAILURE;
    }
    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        syslog(LOG_ERR, "sigaction(SIGTERM) EXIT_FAILUREed: %s", strerror(errno));
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

static void signal_handler(int signo) {
    if (signo == SIGINT || signo == SIGTERM) {
        exitRQ = signo;
    }

    return;
}
