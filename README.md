# System Health Monitoring and Diagnostics Framework (SHMDF)

SHMDF is a Linux-based system monitoring and process recovery framework developed using C and integrated into a custom Yocto Linux image.

The framework collects system and process-level metrics, evaluates process health using configurable CPU and memory thresholds, and attempts to recover processes that enter a critical state. It uses a custom Linux character device driver for process registration and POSIX threads to handle monitoring, registration, and diagnostic logging.

## Features

- System monitoring using the Linux `/proc` filesystem.
- CPU utilization, load average, memory, and filesystem statistics collection.
- Process registration through a custom kernel character device.
- Process-level monitoring using `/proc/<PID>/stat` and `/proc/<PID>/status`.
- Configurable Normal, Warning, and Critical health states.
- Automatic process recovery using `posix_spawn()`.
- Configurable recovery attempt limit.
- Multithreaded monitoring and diagnostic logging.
- Integration into a custom Yocto Linux image.

## Architecture

```text
       User-Space Processes
                |
                | PID registration
                v
     /dev/process-register
                |
                v
     proc-reg Character Driver
                |
          PID Circular Buffer
                |
                v
          SHMDF Daemon
                |
       +--------+--------+
       |                 |
       v                 v
 System Diagnostics   Process Monitoring
       |                 |
       +--------+--------+
                |
                v
         Health Evaluation
                |
       +--------+--------+
       |        |        |
       v        v        v
     Normal  Warning  Critical
                         |
                         v
                  Process Recovery
                         |
                         v
                  Diagnostic Logs
```

## Implementation

### System Monitoring

System metrics are collected from the following procfs interfaces:

- `/proc/stat` – CPU statistics.
- `/proc/loadavg` – System load averages and task information.
- `/proc/meminfo` – Memory and swap statistics.
- `/proc/mounts` – Mounted filesystem information.

Filesystem utilization is calculated using `statvfs()`.

### Process Monitoring

Processes register themselves by writing their PID to `/dev/process-register`. A custom kernel character device driver stores these PIDs in a circular buffer, which is periodically read by the SHMDF daemon.

For each registered process, SHMDF collects information such as CPU utilization, memory usage, process state, RSS, thread count, and context switches using `/proc/<PID>/stat` and `/proc/<PID>/status`.

### Health Evaluation and Recovery

Each monitored process is evaluated against configurable CPU and memory thresholds.

| Health State | CPU Threshold | Memory Threshold |
|---|---:|---:|
| Warning | 80% | 20% |
| Critical | 95% | 30% |

When a process enters the Critical state, SHMDF attempts to restart it. The recovery mechanism captures its executable path, arguments, environment, and working directory before terminating the existing process and spawning a replacement using `posix_spawn()`.

A maximum of three recovery attempts is allowed.

### Diagnostic Logging

System metrics, monitored process information, health-state changes, and recovery events are recorded for analysis.

- `/var/log/shmdf.log` – Periodic diagnostic information.
- Syslog – Operational events and process recovery messages.

## Technology Stack

- **Language:** C
- **Operating System:** Embedded Linux
- **Build System:** Yocto Project (Kirkstone)
- **Target:** ARM64 (`qemuarm64`)
- **Kernel Component:** Linux Character Device Driver
- **Concurrency:** POSIX Threads
- **Process Management:** POSIX APIs, `posix_spawn()`, signals
- **System Interfaces:** procfs, syslog, `statvfs()`
- **Execution Environment:** QEMU

## Build and Run

The project uses two custom Yocto layers:

- `meta-proj` – SHMDF daemon, test application, and image recipe.
- `meta-devdrive` – Process registration kernel module and startup scripts.

Initialize the Yocto build environment:

```bash
source poky/oe-init-build-env build
```

Add the custom layers:

```bash
bitbake-layers add-layer ../meta-proj
bitbake-layers add-layer ../meta-devdrive
```

Set the target machine in `conf/local.conf`:

```bitbake
MACHINE = "qemuarm64"
```

Build the image:

```bash
bitbake core-image-proj
```

Run the generated image using QEMU:

```bash
runqemu qemuarm64 slirp nographic
```

## Testing

A dummy user-space application is included to test process registration, monitoring, and recovery.

The application registers its PID with the kernel driver and periodically performs CPU-intensive operations. This allows SHMDF to observe changes in resource utilization, evaluate process health, and exercise its recovery mechanism.

## Project Structure

```text
├── source-code/          # SHMDF daemon and diagnostic helpers
├── source-code2/         # Kernel character device driver
├── tester/               # Dummy test application
├── meta-proj/             # SHMDF and test application recipes
├── meta-devdrive/         # Kernel module and startup integration
├── build.sh
└── runqemu.sh
```

## Scope

This project was developed as a prototype to explore Linux system programming, kernel-to-user-space communication, process monitoring, and automatic process recovery in an embedded Linux environment. The implementation is tested using a custom Yocto image running on QEMU ARM64.