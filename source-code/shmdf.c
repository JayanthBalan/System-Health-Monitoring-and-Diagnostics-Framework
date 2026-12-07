
#define _GNU_SOURCE
#include "shmdf.h"

static volatile sig_atomic_t exitRQ = 0;

pthread_mutex_t custom_proc_lock = PTHREAD_MUTEX_INITIALIZER;
static monitored_process_t custom_proc[CUSTOM_PROC_LEN];
static int custom_proc_idx = 0;

pthread_mutex_t diagnostics_lock = PTHREAD_MUTEX_INITIALIZER;

int fd_proc_stat = -1, fd_proc_loadavg = -1;
int fd_proc_meminfo = -1;
int fd_proc_mounts = -1;

static void signal_handler(int signo);
static int signals_init(void);
static void closeFiles(void);
static int openFiles(void);
static inline int daemon_init(void);
static void* poll_custom_proc_pid_handler(void *arg);

static process_health_t monitor_proc_status(monitored_process_t *process, char **buffer, size_t *capacity);
static int proc_recover(monitored_process_t *process, char **buffer, size_t *capacity);
static int terminate_process(pid_t pid, uint64_t start_time, char **buffer, size_t *capacity);
static int capture_process_args(pid_t pid, char *path, size_t path_size, char *cmdline, size_t cmdline_size, char **argv, size_t argv_size, char *cwd, size_t cwd_size);
static int capture_process_env(pid_t pid, char *env_buffer, size_t env_buffer_size, char **envp, size_t envp_size);

static void* log_diagnostics_handler(void *arg);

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

    pthread_t poll_custom_proc_pid;
    int thread_result = pthread_create(&poll_custom_proc_pid, NULL, poll_custom_proc_pid_handler, NULL);
    if(thread_result != 0) {
        syslog(LOG_ERR, "pthread_create() failed: %s", strerror(thread_result));
        exit_proc = EXIT_FAILURE;
        goto FREE_HEAP_ALLOC;
    }

    pthread_t log_diagnostics;
    thread_result = pthread_create(&log_diagnostics, NULL, log_diagnostics_handler, &system);
    if(thread_result != 0) {
        syslog(LOG_ERR, "pthread_create() failed: %s", strerror(thread_result));
        exit_proc = EXIT_FAILURE;
        goto JOIN_THREAD1;
    }

    long cpu_count = sysconf(_SC_NPROCESSORS_ONLN);
    if(cpu_count <= 0) {
        cpu_count = 1;
    }
    
    while(!exitRQ) {
        pthread_mutex_lock(&diagnostics_lock);
        if(collect_cpu_metrics(fd_proc_stat, fd_proc_loadavg, &system.cpu, &previous_cpu, &previous_cpu_valid, &proc_buffer, &proc_capacity) == EXIT_FAILURE) {
            syslog(LOG_ERR, "CPU collection failed: %s", strerror(errno));
            exit_proc = EXIT_FAILURE;
            pthread_mutex_unlock(&diagnostics_lock);
            goto JOIN_THREAD2;
        }

        if(collect_memory_metrics(fd_proc_meminfo, &system.memory, &proc_buffer, &proc_capacity) == EXIT_FAILURE) {
            syslog(LOG_ERR, "Memory collection failed: %s", strerror(errno));
            exit_proc = EXIT_FAILURE;
            pthread_mutex_unlock(&diagnostics_lock);
            goto JOIN_THREAD2;
        }

        if(collect_filesystem_metrics(fd_proc_mounts, &system, &proc_buffer, &proc_capacity) == EXIT_FAILURE) {
            syslog(LOG_ERR, "Filesystem collection failed: %s", strerror(errno));
            exit_proc = EXIT_FAILURE;
            pthread_mutex_unlock(&diagnostics_lock);
            goto JOIN_THREAD2;
        }
        pthread_mutex_unlock(&diagnostics_lock);

        pthread_mutex_lock(&custom_proc_lock);
        int tmp_custom_proc_idx = custom_proc_idx;
        pthread_mutex_unlock(&custom_proc_lock);

        for(int idx = 0; idx < tmp_custom_proc_idx; idx++) {
            pthread_mutex_lock(&custom_proc_lock);

            if(!custom_proc[idx].registered) {
                pthread_mutex_unlock(&custom_proc_lock);
                continue;
            }

            pid_t registered_pid = custom_proc[idx].metrics.pid;
            uint8_t iter;

            for(iter = 0U; iter < DEFAULT_RETRIES; iter++) {
                if(collect_process_metrics(registered_pid, &custom_proc[idx].metrics, &proc_buffer, &proc_capacity) == EXIT_SUCCESS) {
                    break;
                }

                syslog(LOG_WARNING, "Custom process(%d) collection failed. Retry (%hhu/%hhu): %s", (int)registered_pid, (unsigned int)(iter + 1U), (unsigned int)DEFAULT_RETRIES, strerror(errno));
            }

            if(iter >= DEFAULT_RETRIES) {
                syslog(LOG_ERR, "Custom process(%d) collection failed after %u retries: %s", (int)registered_pid, (unsigned int)DEFAULT_RETRIES, strerror(errno));
                custom_proc[idx].registered = false;
                pthread_mutex_unlock(&custom_proc_lock);
                continue;
            }

            if(custom_proc[idx].metrics.pid != registered_pid) {
                custom_proc[idx].registered = false;
                pthread_mutex_unlock(&custom_proc_lock);
                continue;
            }

            uint64_t process_ticks = custom_proc[idx].metrics.user_time + custom_proc[idx].metrics.system_time;
            uint64_t system_ticks = system.cpu.user + system.cpu.nice + system.cpu.system + system.cpu.idle + system.cpu.iowait + system.cpu.irq + system.cpu.softirq + system.cpu.steal;

            if(custom_proc[idx].cpu_sample_valid && system_ticks > custom_proc[idx].previous_system_ticks && process_ticks >= custom_proc[idx].previous_cpu_ticks) {
                uint64_t process_delta = process_ticks - custom_proc[idx].previous_cpu_ticks;
                uint64_t system_delta = system_ticks - custom_proc[idx].previous_system_ticks;
                if(system_delta > 0) {
                    custom_proc[idx].metrics.cpu_usage_percent = 100.0 * (double)process_delta * (double)cpu_count / (double)system_delta;
                }
            }
            else {
                custom_proc[idx].metrics.cpu_usage_percent = 0.0;
            }

            if(system.memory.total_kb > 0) {
                custom_proc[idx].metrics.memory_usage_percent = 100.0 * (double)custom_proc[idx].metrics.vm_rss_kb / (double)system.memory.total_kb;
            }

            custom_proc[idx].previous_cpu_ticks = process_ticks;
            custom_proc[idx].previous_system_ticks = system_ticks;
            custom_proc[idx].cpu_sample_valid = true;

            monitor_proc_status(&custom_proc[idx], &proc_buffer, &proc_capacity);

            pthread_mutex_unlock(&custom_proc_lock);
        }

        usleep(MONITOR_INTERVAL_US);
    }

JOIN_THREAD2:
    pthread_cancel(log_diagnostics);
    pthread_join(log_diagnostics, NULL);

JOIN_THREAD1:
    pthread_cancel(poll_custom_proc_pid);
    pthread_join(poll_custom_proc_pid, NULL);

FREE_HEAP_ALLOC:
    free(proc_buffer);
    free(system.filesystems);

    closeFiles();

    pthread_mutex_destroy(&custom_proc_lock);
    pthread_mutex_destroy(&diagnostics_lock);

CLOSE_LOG:
    closelog();

EXIT_PROCESS:
    return exit_proc;
}

static void* log_diagnostics_handler(void *arg) {
    if(arg == NULL) {
        errno = EINVAL;
        return NULL;
    }
    
    const system_metrics_t *system = (system_metrics_t *)arg;
    uint32_t log_file_ptr = 0U;

    FILE *log_file = fopen(FILEPATH_LOG, "w");
    if(log_file == NULL) {
        syslog(LOG_ERR, "Failed to open diagnostics log: %s", strerror(errno));
        return NULL;
    }

    while(!exitRQ) {
        fseek(log_file, log_file_ptr, SEEK_SET);

        time_t current_time = time(NULL);
        struct tm timestamp = {0};

        if(localtime_r(&current_time, &timestamp) == NULL) {
            syslog(LOG_ERR, "Failed to obtain diagnostics timestamp: %s", strerror(errno));
            fclose(log_file);
            return NULL;
        }

        char time_buffer[32];
        if(strftime(time_buffer, sizeof(time_buffer), "%Y-%m-%d %H:%M:%S", &timestamp) == 0) {
            syslog(LOG_ERR, "Failed to format diagnostics timestamp");
            fclose(log_file);
            return NULL;
        }

        pthread_mutex_lock(&diagnostics_lock);

        fprintf(log_file, "\n====================\n");
        fprintf(log_file, "Timestamp: %s\n", time_buffer);

        fprintf(log_file, "\n[SYSTEM CPU]\n");
        fprintf(log_file, "Usage: %.2f%%\n", system->cpu.usage_percent);
        fprintf(log_file, "Load Average: %.2f %.2f %.2f\n", system->cpu.load_avg_1min, system->cpu.load_avg_5min, system->cpu.load_avg_15min);
        fprintf(log_file, "Tasks: %llu / %llu\n", (unsigned long long)system->cpu.runnable_tasks, (unsigned long long)system->cpu.total_tasks);

        fprintf(log_file, "\n[SYSTEM MEMORY]\n");
        fprintf(log_file, "Total: %llu kB\n", (unsigned long long)system->memory.total_kb);
        fprintf(log_file, "Available: %llu kB\n", (unsigned long long)system->memory.available_kb);
        fprintf(log_file, "Free: %llu kB\n", (unsigned long long)system->memory.free_kb);
        fprintf(log_file, "Used: %llu kB\n", (unsigned long long)(system->memory.total_kb - system->memory.available_kb));
        fprintf(log_file, "Swap Total: %llu kB\n", (unsigned long long)system->memory.swap_total_kb);
        fprintf(log_file, "Swap Free: %llu kB\n", (unsigned long long)system->memory.swap_free_kb);

        fprintf(log_file, "\n[FILESYSTEMS]\n");

        for(size_t idx = 0; idx < system->filesystem_count; idx++) {
            fprintf(log_file, "Device: %s | Mount: %s | Type: %s | Total: %llu MB | Used: %llu MB | Available: %llu MB | Usage: %.2f%%\n",
                    system->filesystems[idx].device,
                    system->filesystems[idx].mount_point,
                    system->filesystems[idx].filesystem_type,
                    (unsigned long long)(system->filesystems[idx].total_bytes / (1024ULL * 1024ULL)),
                    (unsigned long long)(system->filesystems[idx].used_bytes / (1024ULL * 1024ULL)),
                    (unsigned long long)(system->filesystems[idx].available_bytes / (1024ULL * 1024ULL)),
                    system->filesystems[idx].usage_percent);
        }

        fprintf(log_file, "\n[MONITORED PROCESSES]\n");

        pthread_mutex_unlock(&diagnostics_lock);
        pthread_mutex_lock(&custom_proc_lock);

        for(int idx = 0; idx < custom_proc_idx; idx++) {
            if(!custom_proc[idx].registered) {
                continue;
            }

            fprintf(log_file, "PID: %d | Name: %s | State: %c | CPU: %.2f%% | Memory: %.2f%% | RSS: %llu kB | Threads: %u | Health: %d | Recovery Attempts: %u\n",
                    (int)custom_proc[idx].metrics.pid,
                    custom_proc[idx].metrics.name,
                    custom_proc[idx].metrics.state,
                    custom_proc[idx].metrics.cpu_usage_percent,
                    custom_proc[idx].metrics.memory_usage_percent,
                    (unsigned long long)custom_proc[idx].metrics.vm_rss_kb,
                    (unsigned int)custom_proc[idx].metrics.num_threads,
                    custom_proc[idx].fault_state,
                    (unsigned int)custom_proc[idx].recovery_attempts);
        }

        pthread_mutex_unlock(&custom_proc_lock);

        fprintf(log_file, "=======================================\n\n");

        log_file_ptr = (uint32_t)ftell(log_file);

        usleep(LOG_INTERVAL_US);
    }

    if(fclose(log_file) == EOF) {
        syslog(LOG_ERR, "Failed to close diagnostics log: %s", strerror(errno));
        return NULL;
    }

    return NULL;
}

static int capture_process_env(pid_t pid, char *env_buffer, size_t env_buffer_size, char **envp, size_t envp_size) {
    char proc_path[PATH_LEN];

    if(env_buffer_size < 2 || envp_size == 0) {
        errno = EINVAL;
        return EXIT_FAILURE;
    }

    if((size_t)snprintf(proc_path, sizeof(proc_path), "%s/%d/environ", PROC_FILEPATH_DIR, (int)pid) >= sizeof(proc_path)) {
        errno = ENAMETOOLONG;
        return EXIT_FAILURE;
    }

    int fd = open(proc_path, O_RDONLY | O_CLOEXEC);
    if(fd == -1) {
        return EXIT_FAILURE;
    }

    size_t bytes = 0;

    while(bytes < env_buffer_size - 1) {
        ssize_t result = read(fd, &env_buffer[bytes], env_buffer_size - 1 - bytes);

        if(result == -1) {
            if(errno == EINTR) {
                continue;
            }

            int saved_errno = errno;
            close(fd);
            errno = saved_errno;
            return EXIT_FAILURE;
        }

        if(result == 0) {
            break;
        }

        bytes += (size_t)result;
    }

    if(bytes == env_buffer_size - 1) {
        char extra_byte;
        ssize_t result;

        do {
            result = read(fd, &extra_byte, 1);
        } while(result == -1 && errno == EINTR);

        if(result != 0) {
            int saved_errno = result == -1 ? errno : E2BIG;
            close(fd);
            errno = saved_errno;
            return EXIT_FAILURE;
        }
    }

    close(fd);

    if(bytes > 0 && env_buffer[bytes - 1] != '\0') {
        errno = EINVAL;
        return EXIT_FAILURE;
    }

    env_buffer[bytes] = '\0';

    size_t envc = 0;
    size_t idx = 0;

    while(idx < bytes) {
        if(envc >= envp_size - 1) {
            errno = E2BIG;
            return EXIT_FAILURE;
        }

        envp[envc++] = &env_buffer[idx];

        while(idx < bytes && env_buffer[idx] != '\0') {
            idx++;
        }

        if(idx >= bytes) {
            errno = EINVAL;
            return EXIT_FAILURE;
        }

        idx++;
    }

    envp[envc] = NULL;

    return EXIT_SUCCESS;
}

static int capture_process_args(pid_t pid, char *path, size_t path_size, char *cmdline, size_t cmdline_size, char **argv, size_t argv_size, char *cwd, size_t cwd_size) {
    char proc_path[PATH_LEN];

    if(path_size < 2 || cmdline_size < 2 || argv_size == 0 || cwd_size < 2) {
        errno = EINVAL;
        return EXIT_FAILURE;
    }

    if((size_t)snprintf(proc_path, sizeof(proc_path), "%s/%d/exe", PROC_FILEPATH_DIR, (int)pid) >= sizeof(proc_path)) {
        errno = ENAMETOOLONG;
        return EXIT_FAILURE;
    }

    ssize_t path_length = readlink(proc_path, path, path_size - 1);
    if(path_length == -1 || (size_t)path_length >= path_size - 1) {
        return EXIT_FAILURE;
    }
    path[path_length] = '\0';

    if((size_t)snprintf(proc_path, sizeof(proc_path), "%s/%d/cmdline", PROC_FILEPATH_DIR, (int)pid) >= sizeof(proc_path)) {
        errno = ENAMETOOLONG;
        return EXIT_FAILURE;
    }

    int fd = open(proc_path, O_RDONLY | O_CLOEXEC);

    if(fd == -1) {
        return EXIT_FAILURE;
    }

    size_t bytes = 0;

    while(bytes < cmdline_size - 1) {
        ssize_t result = read(fd, &cmdline[bytes], cmdline_size - 1 - bytes);

        if(result == -1) {
            if(errno == EINTR) {
                continue;
            }

            int saved_errno = errno;
            close(fd);
            errno = saved_errno;
            return EXIT_FAILURE;
        }

        if(result == 0) {
            break;
        }

        bytes += (size_t)result;
    }

    close(fd);

    if(bytes == 0 || bytes == cmdline_size - 1) {
        errno = E2BIG;
        return EXIT_FAILURE;
    }

    cmdline[bytes] = '\0';

    size_t argc = 0;
    size_t idx = 0;

    while(idx < bytes) {
        if(argc >= argv_size - 1) {
            errno = E2BIG;
            return EXIT_FAILURE;
        }

        argv[argc++] = &cmdline[idx];

        while(idx < bytes && cmdline[idx] != '\0') {
            idx++;
        }

        if(idx >= bytes) {
            errno = EINVAL;
            return EXIT_FAILURE;
        }

        idx++;
    }

    if(argc == 0) {
        errno = EINVAL;
        return EXIT_FAILURE;
    }

    argv[argc] = NULL;

    if((size_t)snprintf(proc_path, sizeof(proc_path), "%s/%d/cwd", PROC_FILEPATH_DIR, (int)pid) >= sizeof(proc_path)) {
        errno = ENAMETOOLONG;
        return EXIT_FAILURE;
    }

    ssize_t cwd_length = readlink(proc_path, cwd, cwd_size - 1);

    if(cwd_length == -1 || (size_t)cwd_length >= cwd_size - 1) {
        return EXIT_FAILURE;
    }

    cwd[cwd_length] = '\0';

    return EXIT_SUCCESS;
}

static int terminate_process(pid_t pid, uint64_t start_time, char **buffer, size_t *capacity) {
    process_metrics_t current = {0};

    if(collect_process_metrics(pid, &current, buffer, capacity) == EXIT_FAILURE) {
        if(errno == ENOENT || errno == ESRCH) {
            return EXIT_SUCCESS;
        }
        return EXIT_FAILURE;
    }

    if(current.start_time != start_time || current.state == 'Z' || current.state == 'X') {
        return EXIT_SUCCESS;
    }

    if(kill(pid, SIGTERM) == -1 && errno != ESRCH) {
        return EXIT_FAILURE;
    }

    struct timespec delay = {0, 100000000};

    for(int iter = 0; iter < 20; iter++) {
        nanosleep(&delay, NULL);

        if(collect_process_metrics(pid, &current, buffer, capacity) == EXIT_FAILURE) {
            if(errno == ENOENT || errno == ESRCH) {
                return EXIT_SUCCESS;
            }
            return EXIT_FAILURE;
        }

        if(current.start_time != start_time || current.state == 'Z' || current.state == 'X') {
            return EXIT_SUCCESS;
        }
    }

    if(kill(pid, SIGKILL) == -1 && errno != ESRCH) {
        return EXIT_FAILURE;
    }

    for(int iter = 0; iter < 20; iter++) {
        nanosleep(&delay, NULL);

        if(collect_process_metrics(pid, &current, buffer, capacity) == EXIT_FAILURE) {
            if(errno == ENOENT || errno == ESRCH) {
                return EXIT_SUCCESS;
            }
            return EXIT_FAILURE;
        }

        if(current.start_time != start_time || current.state == 'Z' || current.state == 'X') {
            return EXIT_SUCCESS;
        }
    }

    errno = ETIMEDOUT;
    return EXIT_FAILURE;
}

static int proc_recover(monitored_process_t *process, char **buffer, size_t *capacity) {
    pid_t old_pid = process->metrics.pid;
    uint64_t start_time = process->metrics.start_time;

    if(process->recovery_attempts >= DEFAULT_RETRIES) {
        if(terminate_process(old_pid, start_time, buffer, capacity) == EXIT_FAILURE) {
            syslog(LOG_ERR, "Failed to terminate process after recovery limit: PID %d: %s", (int)old_pid, strerror(errno));
            process->registered = false;
            return EXIT_FAILURE;
        }

        process->registered = false;
        process->fault_state = PROCESS_HEALTH_CRITICAL;
        syslog(LOG_ERR, "Process permanently terminated after %u recovery attempts: PID %d", (unsigned int)DEFAULT_RETRIES, (int)old_pid);
        return EXIT_SUCCESS;
    }

    char executable[PATH_LEN];
    char cmdline[4096];
    char *argv[128];
    char cwd[PATH_LEN];
    char env_buffer[32768];
    char *envp[256];

    if(capture_process_args(old_pid, executable, sizeof(executable), cmdline, sizeof(cmdline), argv, sizeof(argv) / sizeof(argv[0]), cwd, sizeof(cwd)) == EXIT_FAILURE) {
        syslog(LOG_ERR, "Failed to capture process execution information: PID %d: %s", (int)old_pid, strerror(errno));
        process->registered = false;
        return EXIT_FAILURE;
    }

    if(capture_process_env(old_pid, env_buffer, sizeof(env_buffer), envp, sizeof(envp) / sizeof(envp[0])) == EXIT_FAILURE) {
        syslog(LOG_ERR, "Failed to capture process environment: PID %d: %s", (int)old_pid, strerror(errno));
        process->registered = false;
        return EXIT_FAILURE;
    }

    posix_spawn_file_actions_t actions;
    int result = posix_spawn_file_actions_init(&actions);
    if(result != 0) {
        syslog(LOG_ERR, "posix_spawn_file_actions_init() failed: %s", strerror(result));
        process->registered = false;
        return EXIT_FAILURE;
    }

    result = posix_spawn_file_actions_addchdir_np(&actions, cwd);
    if(result != 0) {
        syslog(LOG_ERR, "posix_spawn_file_actions_addchdir_np() failed: %s", strerror(result));
        posix_spawn_file_actions_destroy(&actions);
        process->registered = false;
        return EXIT_FAILURE;
    }

    if(terminate_process(old_pid, start_time, buffer, capacity) == EXIT_FAILURE) {
        syslog(LOG_ERR, "Failed to terminate process: PID %d: %s", (int)old_pid, strerror(errno));
        posix_spawn_file_actions_destroy(&actions);
        process->registered = false;
        return EXIT_FAILURE;
    }

    pid_t new_pid;
    result = posix_spawn(&new_pid, executable, &actions, NULL, argv, envp);
    posix_spawn_file_actions_destroy(&actions);

    if(result != 0) {
        syslog(LOG_ERR, "posix_spawn() failed for PID %d: %s", (int)old_pid, strerror(result));
        process->registered = false;
        return EXIT_FAILURE;
    }

    process->metrics.pid = new_pid;
    process->recovery_attempts++;
    process->cpu_sample_valid = false;
    process->fault_state = PROCESS_HEALTH_NORMAL;

    syslog(LOG_WARNING, "Process recovered: old PID %d, new PID %d, attempt %u", (int)old_pid, (int)new_pid, (unsigned int)process->recovery_attempts);

    return EXIT_SUCCESS;
}

static process_health_t monitor_proc_status(monitored_process_t *process, char **buffer, size_t *capacity) {
    process_health_t health = PROCESS_HEALTH_NORMAL;

    if(!process->registered) {
        return PROCESS_HEALTH_NORMAL;
    }

    if(process->metrics.state == 'Z' || process->metrics.state == 'X') {
        process->fault_state = PROCESS_HEALTH_CRITICAL;
        process->registered = false;
        syslog(LOG_WARNING, "Process exited or became a zombie. Unregistering PID %d", (int)process->metrics.pid);
        return PROCESS_HEALTH_CRITICAL;
    }
    else if(process->metrics.cpu_usage_percent >= DEFAULT_PROCESS_CPU_CRITICAL_PERCENT || process->metrics.memory_usage_percent >= DEFAULT_PROCESS_MEMORY_CRITICAL_PERCENT) {
        health = PROCESS_HEALTH_CRITICAL;
    }
    else if(process->metrics.cpu_usage_percent >= DEFAULT_PROCESS_CPU_WARNING_PERCENT || process->metrics.memory_usage_percent >= DEFAULT_PROCESS_MEMORY_WARNING_PERCENT) {
        health = PROCESS_HEALTH_WARNING;
    }

    if(health != process->fault_state) {
        syslog(LOG_WARNING, "Process health state changed: PID %d, state %d", (int)process->metrics.pid, health);
    }

    process->fault_state = health;

    if(health == PROCESS_HEALTH_CRITICAL) {
        if(proc_recover(process, buffer, capacity) == EXIT_FAILURE) {
            syslog(LOG_ERR, "Process recovery failed: PID %d", (int)process->metrics.pid);
        }
    }

    return health;
}

static void* poll_custom_proc_pid_handler(void *arg) {
    (void)arg;

    int fd_cdev = open(FILEPATH_CUSTOM_PROC_PID_CDEV, O_RDONLY | O_CLOEXEC);

    if(fd_cdev == -1) {
        syslog(LOG_ERR, "open(%s) failed: %s", FILEPATH_CUSTOM_PROC_PID_CDEV, strerror(errno));
        return NULL;
    }

    while(!exitRQ) {
        pid_t retval = -1;
        ssize_t bytes = read(fd_cdev, &retval, sizeof(pid_t));

        if(bytes == -1) {
            if(errno == EINTR || exitRQ != 0) {
                break;
            }
            syslog(LOG_ERR, "read(%d) failed: %s", fd_cdev, strerror(errno));
            break;
        }

        if(bytes != sizeof(pid_t) || retval <= 0) {
            continue;
        }

        pthread_mutex_lock(&custom_proc_lock);

        bool duplicate = false;

        for(int idx = 0; idx < custom_proc_idx; idx++) {
            if(custom_proc[idx].registered && custom_proc[idx].metrics.pid == retval) {
                duplicate = true;
                break;
            }
        }

        if(!duplicate && custom_proc_idx < CUSTOM_PROC_LEN) {
            custom_proc[custom_proc_idx].metrics.pid = retval;
            custom_proc[custom_proc_idx].registered = true;
            custom_proc[custom_proc_idx].fault_state = PROCESS_HEALTH_NORMAL;
            custom_proc[custom_proc_idx].cpu_sample_valid = false;
            custom_proc_idx++;
        }
        else if(!duplicate) {
            syslog(LOG_ERR, "Custom process registration limit reached. PID rejected: %d", (int)retval);
        }

        pthread_mutex_unlock(&custom_proc_lock);

        usleep(POLL_PID_INTERVAL_US);
    }

    close(fd_cdev);
    return NULL;
}

static inline int daemon_init(void) {
    if(daemon(0, 0) == -1) {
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

    pthread_mutex_lock(&custom_proc_lock);

    for(int idx = 0; idx < CUSTOM_PROC_LEN; idx++) {
        custom_proc[idx].registered = false;
    }

    pthread_mutex_unlock(&custom_proc_lock);

    return;
}

static int openFiles(void) {
    int fd;

    for(int iter = 0; iter < CUSTOM_PROC_LEN; iter++) {
        memset(&custom_proc[iter], 0, sizeof(monitored_process_t));
    }

    custom_proc_idx = 0;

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

    if(sigaction(SIGINT, &sa, NULL) == -1) {
        syslog(LOG_ERR, "sigaction(SIGINT) failed: %s", strerror(errno));
        return EXIT_FAILURE;
    }

    if(sigaction(SIGTERM, &sa, NULL) == -1) {
        syslog(LOG_ERR, "sigaction(SIGTERM) failed: %s", strerror(errno));
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

static void signal_handler(int signo) {
    if(signo == SIGINT || signo == SIGTERM) {
        exitRQ = signo;
    }

    return;
}
