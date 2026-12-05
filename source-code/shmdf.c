
#include "shmdf.h"

static volatile sig_atomic_t exitRQ = 0;

pthread_mutex_t custom_proc_lock = PTHREAD_MUTEX_INITIALIZER;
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

static void* poll_custom_proc_pid_handler(void* arg);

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

    system_metrics_t system = {0};
    cpu_metrics_t previous_cpu = {0};
    bool previous_cpu_valid = false;
    char *proc_buffer = NULL;
    size_t proc_capacity = 0;
    process_metrics_t process;

    pthread_t poll_custom_proc_pid;
    pthread_create(&poll_custom_proc_pid, NULL, poll_custom_proc_pid_handler, "Thread for polling custom process PIDs");

    while(!exitRQ) {
        if(collect_cpu_metrics(fd_proc_stat, fd_proc_loadavg, &system.cpu, &previous_cpu, &previous_cpu_valid, &proc_buffer, &proc_capacity) == EXIT_FAILURE) {
            syslog(LOG_ERR, "CPU collection failed: %s", strerror(errno));
            exit_proc = EXIT_FAILURE;
            goto FREE_HEAP_ALLOC;
        }

        if(collect_memory_metrics(fd_proc_meminfo, &system.memory, &proc_buffer, &proc_capacity) == EXIT_FAILURE) {
            syslog(LOG_ERR, "Memory collection failed: %s", strerror(errno));
            exit_proc = EXIT_FAILURE;
            goto FREE_HEAP_ALLOC;
        }

        if(collect_filesystem_metrics(fd_proc_mounts, &system, &proc_buffer, &proc_capacity) == EXIT_FAILURE) {
            syslog(LOG_ERR, "Filesystem collection failed: %s", strerror(errno));
            exit_proc = EXIT_FAILURE;
            goto FREE_HEAP_ALLOC;
        }

        pthread_mutex_lock(&custom_proc_lock);
        int tmp_custom_proc_idx = custom_proc_idx;
        pthread_mutex_unlock(&custom_proc_lock);
        for(int idx = 0; idx < tmp_custom_proc_idx; idx++) {
            pthread_mutex_lock(&custom_proc_lock);
            int fdx = custom_proc_fd[idx];
            pthread_mutex_unlock(&custom_proc_lock);
            if(fdx != -1) {
                uint8_t iter;
                for(iter = 0U; (iter < DEFAULT_RETRIES) && (collect_process_metrics(fdx, &process, &proc_buffer, &proc_capacity) == EXIT_FAILURE); iter++) {
                    syslog(LOG_WARNING, "Custom process(%d) collection failed. Retry (%hhu/%hhu): %s", fdx, (iter + 1U), DEFAULT_RETRIES, strerror(errno));
                }
                if(iter == DEFAULT_RETRIES) {
                    syslog(LOG_ERR, "Custom process(%d) collection failed after %hhu retries. Closing entry: %s", fdx, DEFAULT_RETRIES, strerror(errno));
                    close(fdx);
                    pthread_mutex_lock(&custom_proc_lock);
                    custom_proc_fd[idx] = -1;
                    pthread_mutex_unlock(&custom_proc_lock);
                    exit_proc = EXIT_FAILURE;
                    goto FREE_HEAP_ALLOC;
                }
            }
        }
    }

JOIN_THREAD:
    pthread_join(poll_custom_proc_pid, NULL);

FREE_HEAP_ALLOC:
    free(proc_buffer);
    free(system.filesystems);

CLOSE_FILES:
    closeFiles();

CLOSE_LOG:
    closelog();

EXIT_PROCESS:
    return exit_proc;
}

static void* poll_custom_proc_pid_handler(void* arg) {
    int fd_cdev = open(FILEPATH_CUSTOM_PROC_PID_CDEV, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if(fd_cdev == -1) {
        syslog(LOG_ERR, "openfile(%d) failed: %s", fd_cdev, strerror(errno));
        return NULL;
    }

    while(!exitRQ) {
        int retval = -1;
        if(read(fd_cdev, &retval, sizeof(int)) == -1) {
            if(errno == EINTR || exitRQ != 0) {
                close(fd_cdev);
                return NULL;
            }
            else if(errno != EAGAIN && errno != EWOULDBLOCK) {
                syslog(LOG_ERR, "read(%d) failed: %s", fd_cdev, strerror(errno));
                close(fd_cdev);
                return NULL;
            }
        }
        else {
            if(retval != -1) {
                pthread_mutex_lock(&custom_proc_lock);
                if(custom_proc_idx < CUSTOM_PROC_LEN) {
                    custom_proc_fd[custom_proc_idx++] = retval;
                }
                else {
                    syslog(LOG_ERR, "Custom process registration limit reached. Closing entry: %d", retval);
                    close(retval);
                }
                pthread_mutex_unlock(&custom_proc_lock);
            }
        }
    }

    return NULL;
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
        syslog(LOG_ERR, "openfile(%d) failed: %s", fd, strerror(errno));
        return EXIT_FAILURE;
    }
    fd_proc_stat = fd;
    fd = open(FILEPATH_CPU_2, O_RDONLY | O_CLOEXEC);
    if(fd == -1) {
        syslog(LOG_ERR, "openfile(%d) failed: %s", fd, strerror(errno));
        close(fd_proc_stat);
        return EXIT_FAILURE;
    }
    fd_proc_loadavg = fd;
    fd = open(FILEPATH_MEMORY, O_RDONLY | O_CLOEXEC);
    if(fd == -1) {
        syslog(LOG_ERR, "openfile(%d) failed: %s", fd, strerror(errno));
        close(fd_proc_stat);
        close(fd_proc_loadavg);
        return EXIT_FAILURE;
    }
    fd_proc_meminfo = fd;
    fd = open(FILEPATH_STORAGE, O_RDONLY | O_CLOEXEC);
    if(fd == -1) {
        syslog(LOG_ERR, "openfile(%d) failed: %s", fd, strerror(errno));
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
        syslog(LOG_ERR, "sigaction(SIGINT) failed: %s", strerror(errno));
        return EXIT_FAILURE;
    }
    if (sigaction(SIGTERM, &sa, NULL) == -1) {
        syslog(LOG_ERR, "sigaction(SIGTERM) failed: %s", strerror(errno));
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
