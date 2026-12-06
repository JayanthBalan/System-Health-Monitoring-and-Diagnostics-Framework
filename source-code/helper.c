
#include "shmdf.h"

static void decode_mount_field(char *field);
static bool is_pseudo_filesystem(const char *type);
static int read_process_file(pid_t pid, const char *suffix, char **buffer, size_t *capacity);
static int parse_process_status(char *buffer, process_metrics_t *process);
static int parse_process_stat(char *buffer, process_metrics_t *process);

int collect_process_metrics(pid_t pid, process_metrics_t *process, char **buffer, size_t *capacity) {
    memset(process, 0, sizeof(*process));

    if(read_process_file(pid, FILEPATH_PROCESSES_STAT,
                         buffer, capacity) == EXIT_FAILURE) {
        return EXIT_FAILURE;
    }

    if(parse_process_stat(*buffer, process) == EXIT_FAILURE) {
        return EXIT_FAILURE;
    }

    if(read_process_file(pid, FILEPATH_PROCESSES_STATUS,
                         buffer, capacity) == EXIT_FAILURE) {
        return EXIT_FAILURE;
    }

    if(parse_process_status(*buffer, process) == EXIT_FAILURE) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

static int parse_process_status(char *buffer, process_metrics_t *process) {
    char *saveptr;
    char *line;
    char key[64];
    uint64_t value;

    line = strtok_r(buffer, "\n", &saveptr);

    while(line != NULL) {
        if(sscanf(line, "%63[^:]: %" SCNu64, key, &value) == 2) {

            if(strcmp(key, "VmPeak") == 0)
                process->vm_peak_kb = value;

            else if(strcmp(key, "VmSize") == 0)
                process->vm_size_kb = value;

            else if(strcmp(key, "VmHWM") == 0)
                process->vm_hwm_kb = value;

            else if(strcmp(key, "VmRSS") == 0)
                process->vm_rss_kb = value;

            else if(strcmp(key, "VmData") == 0)
                process->vm_data_kb = value;

            else if(strcmp(key, "VmStk") == 0)
                process->vm_stk_kb = value;

            else if(strcmp(key, "VmSwap") == 0)
                process->vm_swap_kb = value;

            else if(strcmp(key, "voluntary_ctxt_switches") == 0)
                process->voluntary_ctxt_switches = value;

            else if(strcmp(key, "nonvoluntary_ctxt_switches") == 0)
                process->nonvoluntary_ctxt_switches = value;
        }

        line = strtok_r(NULL, "\n", &saveptr);
    }

    return EXIT_SUCCESS;
}

static int parse_process_stat(char *buffer, process_metrics_t *process) {
    char *open_paren = strchr(buffer, '(');
    char *close_paren = strrchr(buffer, ')');

    if(open_paren == NULL || close_paren == NULL || close_paren <= open_paren) {
        return EXIT_FAILURE;
    }

    char *endptr;
    errno = 0;
    long parsed_pid = strtol(buffer, &endptr, 10);

    while(*endptr == ' ' || *endptr == '\t') {
        endptr++; // Changed: skip whitespace before the opening parenthesis
    }

    if(errno != 0 || endptr != open_paren || parsed_pid <= 0) {
        return EXIT_FAILURE;
    }

    process->pid = (pid_t)parsed_pid;

    size_t name_length = (size_t)(close_paren - open_paren - 1);

    if(name_length >= sizeof(process->name)) {
        name_length = sizeof(process->name) - 1;
    }

    memcpy(process->name, open_paren + 1, name_length);
    process->name[name_length] = '\0';

    char *saveptr;
    char *token;
    int field = 3;

    token = strtok_r(close_paren + 1, " \t\n", &saveptr); // Changed: handle tabs too

    while(token != NULL) {
        char *end = NULL; // Changed: initialize conversion end pointer
        bool numeric_field = true; // Changed: validate only fields converted below
        errno = 0;

        if(field == 3) {
            if(strlen(token) != 1) {
                return EXIT_FAILURE;
            }
            process->state = token[0];
            numeric_field = false;
        }
        else if(field == 4) {
            process->ppid = (pid_t)strtol(token, &end, 10);
        }
        else if(field == 14) {
            process->user_time = strtoull(token, &end, 10);
        }
        else if(field == 15) {
            process->system_time = strtoull(token, &end, 10);
        }
        else if(field == 18) {
            process->priority = strtoll(token, &end, 10);
        }
        else if(field == 19) {
            process->nice = strtoll(token, &end, 10);
        }
        else if(field == 20) {
            process->num_threads = (uint32_t)strtoul(token, &end, 10);
        }
        else if(field == 22) {
            process->start_time = strtoull(token, &end, 10);
        }
        else if(field == 23) {
            process->vsize_bytes = strtoull(token, &end, 10);
        }
        else if(field == 24) {
            process->rss_pages = strtoll(token, &end, 10);
        }
        else if(field == 39) {
            process->processor = (int32_t)strtol(token, &end, 10);
        }
        else {
            numeric_field = false; // Changed: ignore fields not parsed
        }

        if(numeric_field && (errno != 0 || end == token || *end != '\0')) {
            return EXIT_FAILURE; // Changed: validate successful numeric conversion
        }

        field++;
        token = strtok_r(NULL, " \t\n", &saveptr); // Changed: handle tabs too
    }

    if(field <= 39) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

static int read_process_file(pid_t pid, const char *suffix, char **buffer, size_t *capacity) {
    char path[PATH_LEN];

    if((size_t)snprintf(path, sizeof(path), "%s/%d%s", PROC_FILEPATH_DIR, pid, suffix) >= sizeof(path)) {
        errno = ENAMETOOLONG;
        return EXIT_FAILURE;
    }

    int fd = open(path, O_RDONLY | O_CLOEXEC);

    if(fd == -1) {
        return EXIT_FAILURE;
    }

    int result = read_proc_file(fd, buffer, capacity);
    int saved_errno = errno;

    close(fd);
    errno = saved_errno;

    return result;
}

int collect_filesystem_metrics(int fd_mounts, system_metrics_t *system, char **buffer, size_t *capacity) {
    char *saveptr;
    char *line;

    free(system->filesystems);
    system->filesystems = NULL;
    system->filesystem_count = 0;

    if(read_proc_file(fd_mounts, buffer, capacity) == EXIT_FAILURE) {
        return EXIT_FAILURE;
    }

    line = strtok_r(*buffer, "\n", &saveptr);

    while(line != NULL) {
        char *field_save;
        char *device = strtok_r(line, " ", &field_save);
        char *mount_point = strtok_r(NULL, " ", &field_save);
        char *filesystem_type = strtok_r(NULL, " ", &field_save);

        if(device != NULL && mount_point != NULL &&
           filesystem_type != NULL &&
           !is_pseudo_filesystem(filesystem_type)) {

            decode_mount_field(device);
            decode_mount_field(mount_point);

            struct statvfs fs;

            if(statvfs(mount_point, &fs) == 0) {
                filesystem_metrics_t *temp =
                    realloc(system->filesystems,
                            (system->filesystem_count + 1) *
                            sizeof(filesystem_metrics_t));

                if(temp == NULL) {
                    return EXIT_FAILURE;
                }

                system->filesystems = temp;

                filesystem_metrics_t *entry =
                    &system->filesystems[system->filesystem_count];

                memset(entry, 0, sizeof(*entry));

                snprintf(entry->device, sizeof(entry->device),
                         "%s", device);

                snprintf(entry->mount_point, sizeof(entry->mount_point),
                         "%s", mount_point);

                snprintf(entry->filesystem_type,
                         sizeof(entry->filesystem_type),
                         "%s", filesystem_type);

                uint64_t block_size = fs.f_frsize ?
                                      fs.f_frsize : fs.f_bsize;

                entry->total_bytes =
                    (uint64_t)fs.f_blocks * block_size;

                entry->free_bytes =
                    (uint64_t)fs.f_bfree * block_size;

                entry->available_bytes =
                    (uint64_t)fs.f_bavail * block_size;

                entry->used_bytes =
                    entry->total_bytes - entry->free_bytes;

                if(entry->total_bytes > 0) {
                    entry->usage_percent =
                        100.0 * (double)entry->used_bytes /
                        (double)entry->total_bytes;
                }

                system->filesystem_count++;
            }
        }

        line = strtok_r(NULL, "\n", &saveptr);
    }

    return EXIT_SUCCESS;
}

static bool is_pseudo_filesystem(const char *type) {
    static const char *excluded[] = {
        "proc", "sysfs", "devtmpfs", "devpts",
        "tmpfs", "cgroup", "cgroup2", "mqueue",
        "securityfs", "debugfs", "tracefs",
        "pstore", "configfs", "hugetlbfs",
        "fusectl", "rpc_pipefs", "autofs",
        "binfmt_misc"
    };

    for(size_t idx = 0;
        idx < sizeof(excluded) / sizeof(excluded[0]);
        idx++) {

        if(strcmp(type, excluded[idx]) == 0) {
            return true;
        }
    }

    return false;
}

static void decode_mount_field(char *field) {
    char *src = field;
    char *dst = field;

    while(*src != '\0') {
        if(*src == '\\' &&
           src[1] >= '0' && src[1] <= '7' &&
           src[2] >= '0' && src[2] <= '7' &&
           src[3] >= '0' && src[3] <= '7') {

            *dst++ = (char)((src[1] - '0') * 64 +
                            (src[2] - '0') * 8 +
                            (src[3] - '0'));

            src += 4;
        }
        else {
            *dst++ = *src++;
        }
    }

    *dst = '\0';
}

int collect_memory_metrics(int fd_meminfo, memory_metrics_t *memory, char **buffer, size_t *capacity) {
    char *saveptr;
    char *line;
    char key[64];
    uint64_t value;

    if(read_proc_file(fd_meminfo, buffer, capacity) == EXIT_FAILURE) {
        return EXIT_FAILURE;
    }

    memset(memory, 0, sizeof(*memory));

    line = strtok_r(*buffer, "\n", &saveptr);

    while(line != NULL) {
        if(sscanf(line, "%63[^:]: %" SCNu64, key, &value) == 2) {

            if(strcmp(key, "MemTotal") == 0)
                memory->total_kb = value;

            else if(strcmp(key, "MemFree") == 0)
                memory->free_kb = value;

            else if(strcmp(key, "MemAvailable") == 0)
                memory->available_kb = value;

            else if(strcmp(key, "Buffers") == 0)
                memory->buffers_kb = value;

            else if(strcmp(key, "Cached") == 0)
                memory->cached_kb = value;

            else if(strcmp(key, "SwapCached") == 0)
                memory->swap_cached_kb = value;

            else if(strcmp(key, "Active") == 0)
                memory->active_kb = value;

            else if(strcmp(key, "Inactive") == 0)
                memory->inactive_kb = value;

            else if(strcmp(key, "Dirty") == 0)
                memory->dirty_kb = value;

            else if(strcmp(key, "Writeback") == 0)
                memory->writeback_kb = value;

            else if(strcmp(key, "Slab") == 0)
                memory->slab_kb = value;

            else if(strcmp(key, "SReclaimable") == 0)
                memory->sreclaimable_kb = value;

            else if(strcmp(key, "SUnreclaim") == 0)
                memory->sunreclaim_kb = value;

            else if(strcmp(key, "PageTables") == 0)
                memory->page_tables_kb = value;

            else if(strcmp(key, "Committed_AS") == 0)
                memory->committed_as_kb = value;

            else if(strcmp(key, "SwapTotal") == 0)
                memory->swap_total_kb = value;

            else if(strcmp(key, "SwapFree") == 0)
                memory->swap_free_kb = value;
        }

        line = strtok_r(NULL, "\n", &saveptr);
    }

    if(memory->total_kb == 0) {
        errno = EPROTO;
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

int collect_cpu_metrics(int fd_stat, int fd_loadavg, cpu_metrics_t *cpu, cpu_metrics_t *previous, bool *previous_valid, char **buffer, size_t *capacity) {
    char *saveptr;
    char *token;
    char *line;
    uint64_t *cpu_fields[] = {
        &cpu->user, &cpu->nice, &cpu->system, &cpu->idle,
        &cpu->iowait, &cpu->irq, &cpu->softirq, &cpu->steal,
        &cpu->guest, &cpu->guest_nice
    };

    if(read_proc_file(fd_stat, buffer, capacity) == EXIT_FAILURE) {
        return EXIT_FAILURE;
    }

    line = strtok_r(*buffer, "\n", &saveptr);

    if(line == NULL || strncmp(line, "cpu ", 4) != 0) {
        return EXIT_FAILURE;
    }

    token = strtok_r(line + 4, " ", &saveptr);

    for(size_t idx = 0; idx < 10 && token != NULL; idx++) {
        char *endptr;
        errno = 0;

        unsigned long long value = strtoull(token, &endptr, 10);

        if(errno != 0 || *endptr != '\0') {
            return EXIT_FAILURE;
        }

        *cpu_fields[idx] = (uint64_t)value;
        token = strtok_r(NULL, " ", &saveptr);
    }

    if(read_proc_file(fd_loadavg, buffer, capacity) == EXIT_FAILURE) {
        return EXIT_FAILURE;
    }

    if(sscanf(*buffer, "%lf %lf %lf %u/%u %d",
              &cpu->load_avg_1min,
              &cpu->load_avg_5min,
              &cpu->load_avg_15min,
              &cpu->runnable_tasks,
              &cpu->total_tasks,
              &cpu->last_pid) != 6) {
        return EXIT_FAILURE;
    }

    /*
     * Calculate CPU utilization using consecutive samples.
     * Guest and guest_nice are already included in user and nice.
     * Therefore, do not add them again.
     */
    uint64_t total = cpu->user + cpu->nice + cpu->system +
                     cpu->idle + cpu->iowait + cpu->irq +
                     cpu->softirq + cpu->steal;

    uint64_t idle = cpu->idle + cpu->iowait;

    if(*previous_valid) {
        uint64_t previous_total = previous->user + previous->nice +
                                  previous->system + previous->idle +
                                  previous->iowait + previous->irq +
                                  previous->softirq + previous->steal;

        uint64_t previous_idle = previous->idle + previous->iowait;

        uint64_t total_delta = total - previous_total;
        uint64_t idle_delta = idle - previous_idle;

        if(total_delta > 0 && idle_delta <= total_delta) {
            cpu->usage_percent =
                100.0 * (double)(total_delta - idle_delta) /
                (double)total_delta;
        }
        else {
            cpu->usage_percent = 0.0;
        }
    }
    else {
        cpu->usage_percent = 0.0;
        *previous_valid = true;
    }

    *previous = *cpu;

    return EXIT_SUCCESS;
}

int read_proc_file(int fd, char **buffer, size_t *capacity) {
    size_t length = 0;

    if(fd < 0 || buffer == NULL || capacity == NULL) {
        errno = EINVAL;
        return EXIT_FAILURE;
    }

    if(lseek(fd, 0, SEEK_SET) == -1) {
        return EXIT_FAILURE;
    }

    if(*buffer == NULL || *capacity < 2) {
        *capacity = 4096;
        *buffer = malloc(*capacity);

        if(*buffer == NULL) {
            return EXIT_FAILURE;
        }
    }

    while(1) {
        if(length == *capacity - 1) {
            if(*capacity > SIZE_MAX / 2) {
                errno = EOVERFLOW;
                return EXIT_FAILURE;
            }

            size_t new_capacity = *capacity * 2;
            char *temp = realloc(*buffer, new_capacity);

            if(temp == NULL) {
                return EXIT_FAILURE;
            }

            *buffer = temp;
            *capacity = new_capacity;
        }

        ssize_t bytes = read(fd, *buffer + length,
                             *capacity - length - 1);

        if(bytes == -1) {
            if(errno == EINTR) {
                continue;
            }

            return EXIT_FAILURE;
        }

        if(bytes == 0) {
            break;
        }

        length += (size_t)bytes;
    }

    (*buffer)[length] = '\0';

    return EXIT_SUCCESS;
}
