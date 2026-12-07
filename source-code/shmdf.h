
#ifndef SHMDF_H
#define SHMDF_H

#include <stdint.h>
#include <inttypes.h>
#include <syslog.h>
#include <sys/types.h>
#include <pthread.h>
#include <errno.h>
#include <stdlib.h>
#include <unistd.h>
#include <signal.h>
#include <string.h>
#include <time.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/statvfs.h>
#include <stdbool.h>
#include <spawn.h>

#define PROC_FILEPATH_DIR "/proc"

#define FILEPATH_CPU_1 PROC_FILEPATH_DIR "/stat"
#define FILEPATH_CPU_2 PROC_FILEPATH_DIR "/loadavg"
#define FILEPATH_MEMORY PROC_FILEPATH_DIR "/meminfo"
#define FILEPATH_STORAGE PROC_FILEPATH_DIR "/mounts"

#define FILEPATH_PROCESSES_STAT "/stat"
#define FILEPATH_PROCESSES_STATUS "/status"

#define FILEPATH_CUSTOM_PROC_PID_CDEV "/dev/process_register"

#define FILEPATH_LOG "/var/log/shmdf.log"

#define PROCESS_NAME_LEN 16U
#define PATH_LEN 256U

#define CUSTOM_PROC_LEN 128

#define DEFAULT_RETRIES 3U

#define MONITOR_INTERVAL_US 50000UL
#define LOG_INTERVAL_US 2000000UL
#define POLL_PID_INTERVAL_US 100000UL

#define DEFAULT_PROCESS_CPU_WARNING_PERCENT 80.0
#define DEFAULT_PROCESS_CPU_CRITICAL_PERCENT 95.0

#define DEFAULT_PROCESS_MEMORY_WARNING_PERCENT 20.0
#define DEFAULT_PROCESS_MEMORY_CRITICAL_PERCENT 30.0

// CPU metrics
typedef struct _cpu_metrics {
    uint64_t user;
    uint64_t nice;
    uint64_t system;
    uint64_t idle;
    uint64_t iowait;
    uint64_t irq;
    uint64_t softirq;
    uint64_t steal;
    uint64_t guest;
    uint64_t guest_nice;

    double load_avg_1min;
    double load_avg_5min;
    double load_avg_15min;

    uint32_t runnable_tasks;
    uint32_t total_tasks;
    pid_t last_pid;

    double usage_percent;
} cpu_metrics_t;

// Memory metrics
typedef struct _memory_metrics {
    uint64_t total_kb;
    uint64_t free_kb;
    uint64_t available_kb;
    uint64_t buffers_kb;
    uint64_t cached_kb;
    uint64_t swap_cached_kb;

    uint64_t active_kb;
    uint64_t inactive_kb;
    uint64_t dirty_kb;
    uint64_t writeback_kb;

    uint64_t slab_kb;
    uint64_t sreclaimable_kb;
    uint64_t sunreclaim_kb;
    uint64_t page_tables_kb;
    uint64_t committed_as_kb;

    uint64_t swap_total_kb;
    uint64_t swap_free_kb;
} memory_metrics_t;

// Storage metrics
typedef struct _filesystem_metrics {
    char device[PATH_LEN];
    char mount_point[PATH_LEN];
    char filesystem_type[32];

    uint64_t total_bytes;
    uint64_t available_bytes;
    uint64_t free_bytes;
    uint64_t used_bytes;

    double usage_percent;
} filesystem_metrics_t;

// Process metrics
typedef struct _process_metrics {
    pid_t pid;
    pid_t ppid;

    char name[PROCESS_NAME_LEN];
    char state;

    uint64_t user_time;
    uint64_t system_time;
    uint64_t start_time;

    int64_t priority;
    int64_t nice;

    uint32_t num_threads;
    int32_t processor;

    uint64_t vsize_bytes;
    int64_t rss_pages;

    uint64_t vm_peak_kb;
    uint64_t vm_size_kb;
    uint64_t vm_hwm_kb;
    uint64_t vm_rss_kb;
    uint64_t vm_data_kb;
    uint64_t vm_stk_kb;
    uint64_t vm_swap_kb;

    uint64_t voluntary_ctxt_switches;
    uint64_t nonvoluntary_ctxt_switches;

    double cpu_usage_percent;
    double memory_usage_percent;
} process_metrics_t;

// System-wide metrics container
typedef struct _system_metrics {
    cpu_metrics_t cpu;
    memory_metrics_t memory;

    filesystem_metrics_t *filesystems;
    size_t filesystem_count;
} system_metrics_t;

// Registered process
typedef enum _process_health {
    PROCESS_HEALTH_NORMAL = 0,
    PROCESS_HEALTH_WARNING,
    PROCESS_HEALTH_CRITICAL
} process_health_t;
typedef struct _monitored_process {
    process_metrics_t metrics;
    bool registered;
    uint64_t previous_cpu_ticks;
    uint64_t previous_system_ticks;
    bool cpu_sample_valid;
    uint8_t recovery_attempts;
    process_health_t fault_state;
} monitored_process_t;

int read_proc_file(int fd, char **buffer, size_t *capacity);
int collect_cpu_metrics(int fd_stat, int fd_loadavg, cpu_metrics_t *cpu, cpu_metrics_t *previous, bool *previous_valid, char **buffer, size_t *capacity);
int collect_memory_metrics(int fd_meminfo, memory_metrics_t *memory, char **buffer, size_t *capacity);
int collect_filesystem_metrics(int fd_mounts, system_metrics_t *system, char **buffer, size_t *capacity);
int collect_process_metrics(pid_t pid, process_metrics_t *process, char **buffer, size_t *capacity);

#endif
