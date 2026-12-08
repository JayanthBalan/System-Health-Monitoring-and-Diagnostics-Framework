# System Health Monitoring and Diagnostics Framework (SHMDF)

A Linux-based system monitoring and process recovery framework developed in C and integrated into a custom Yocto Linux image. The framework collects system and process-level metrics, evaluates process health against configurable thresholds, and attempts automatic recovery when a monitored process enters a critical state.

The project combines Linux system programming, POSIX threads, `/proc` filesystem interfaces, kernel character device drivers, and Yocto-based image integration.

## Overview

SHMDF is designed to monitor the health of a Linux system and a set of explicitly registered user-space processes.

System-level diagnostics are collected from the Linux `/proc` filesystem, while individual processes are registered through a custom kernel character device. A background monitoring daemon periodically evaluates the collected metrics and identifies abnormal process behaviour.

When a monitored process exceeds its configured resource thresholds, SHMDF attempts to recover it by capturing its execution information, terminating the existing instance, and spawning a replacement process.

The framework also maintains a diagnostic log containing system metrics, monitored process information, health states, and recovery attempts.

## Features

- **System Monitoring:** Collects CPU utilization, load averages, memory statistics, and filesystem usage.
- **Process Registration:** Uses a custom Linux character device driver to register user-space process PIDs.
- **Process Monitoring:** Tracks CPU utilization, memory consumption, process state, RSS, thread count, and other process attributes.
- **Health Evaluation:** Classifies monitored processes into Normal, Warning, and Critical states using configurable resource thresholds.
- **Automatic Process Recovery:** Captures process execution information and attempts to restart critical processes using `posix_spawn()`.
- **Recovery Limit:** Restricts recovery attempts and terminates a process when the configured retry limit is exhausted.
- **Multithreaded Execution:** Separates PID registration polling, system monitoring, and diagnostic logging.
- **Persistent Diagnostics:** Maintains monitoring output in `/var/log/shmdf.log` and operational messages through syslog.
- **Yocto Integration:** Integrates the daemon, kernel module, and test application into a custom Linux image.

## System Architecture

```text
                 User-Space Applications
                          |
                          |
                 Process Registration
                          |
                          v
              +-----------------------+
              |   /dev/process-register|
              +-----------------------+
                          |
                          v
              +-----------------------+
              |   proc-reg Kernel     |
              |   Character Driver    |
              |                       |
              |   PID Circular Buffer |
              +-----------------------+
                          |
                          | PID polling
                          v
              +-----------------------+
              |       SHMDF           |
              |                       |
              |   Monitoring Daemon   |
              +-----------------------+
                    |           |
          +---------+           +----------------+
          |                                      |
          v                                      v
 +-------------------+                 +-------------------+
 | System Diagnostics|                 | Process Monitoring|
 |                   |                 |                   |
 | /proc/stat        |                 | /proc/<PID>/stat  |
 | /proc/loadavg     |                 | /proc/<PID>/status|
 | /proc/meminfo     |                 |                   |
 | /proc/mounts      |                 |                   |
 +-------------------+                 +-------------------+
          |                                      |
          +------------------+-------------------+
                             |
                             v
                  +----------------------+
                  |   Health Evaluation  |
                  |                      |
                  | Normal / Warning /   |
                  | Critical              |
                  +----------------------+
                             |
                             v
                  +----------------------+
                  |   Process Recovery   |
                  |                      |
                  | Capture Execution    |
                  | Information          |
                  | Terminate Process    |
                  | Spawn Replacement    |
                  +----------------------+
                             |
                             v
                  +----------------------+
                  | Diagnostic Logging   |
                  |                      |
                  | /var/log/shmdf.log   |
                  | Syslog               |
                  +----------------------+
```

## Implementation Details

### 1. Kernel Character Device Driver

A custom Linux character device driver (`proc-reg`) provides the process registration interface between user-space applications and SHMDF.

The driver exposes the device node:

```text
/dev/process-register
```

User-space applications register themselves by writing their PID to the device. The driver stores registered PIDs in a circular buffer, which SHMDF reads through the character device interface.

The driver uses kernel synchronization primitives to protect access to the shared PID buffer.

### 2. System Diagnostics

System-level metrics are collected directly from the Linux `/proc` filesystem.

| Source | Information Collected |
|---|---|
| `/proc/stat` | CPU time counters and system-wide CPU utilization |
| `/proc/loadavg` | 1, 5, and 15-minute load averages, runnable tasks, total tasks, and last PID |
| `/proc/meminfo` | Memory and swap statistics |
| `/proc/mounts` | Mounted filesystems and their mount points |

Filesystem capacity and utilization are obtained using `statvfs()`.

The diagnostic helper implements the parsing and metric collection routines. It also handles dynamically sized buffers when reading procfs entries.

### 3. Process Monitoring

Registered processes are monitored using their respective procfs entries:

- `/proc/<PID>/stat`
- `/proc/<PID>/status`

The framework collects process attributes including:

- PID and parent PID
- Process name and execution state
- User and system CPU time
- CPU utilization
- Virtual memory size and resident set size
- Memory utilization
- Thread count
- Process priority and nice value
- Context-switch statistics

CPU utilization is calculated using the difference between consecutive process CPU-time samples and system CPU-time samples. Memory utilization is calculated using the process RSS relative to total system memory.

### 4. Process Health Evaluation

Each registered process is evaluated against configurable CPU and memory thresholds.

| Resource | Warning | Critical |
|---|---:|---:|
| CPU utilization | 80% | 95% |
| Memory utilization | 20% | 30% |

Processes are classified into three health states:

- **Normal:** Resource utilization is below warning thresholds.
- **Warning:** At least one resource exceeds its warning threshold.
- **Critical:** At least one resource reaches its critical threshold.

Processes that enter zombie or exited states are also identified and unregistered.

### 5. Automatic Process Recovery

When a monitored process enters the Critical state, SHMDF attempts to restart it.

The recovery procedure consists of:

1. Capturing the process executable path.
2. Reading its command-line arguments from `/proc/<PID>/cmdline`.
3. Capturing its environment from `/proc/<PID>/environ`.
4. Retrieving its working directory from `/proc/<PID>/cwd`.
5. Terminating the existing process using `SIGTERM`, with `SIGKILL` as a fallback if required.
6. Spawning a replacement process using `posix_spawn()`.

The replacement process PID is updated in the monitoring structure, and monitoring continues against the new instance.

A maximum of three recovery attempts is permitted. Once the retry limit is exhausted, SHMDF terminates the process and stops monitoring that registration.

### 6. Multithreaded Architecture

SHMDF uses POSIX threads to separate its primary activities:

- **PID Polling Thread:** Reads process registrations from the kernel character device.
- **Monitoring Loop:** Collects system and process metrics, calculates resource utilization, and evaluates process health.
- **Diagnostic Logging Thread:** Periodically writes system and monitored-process information to the diagnostic log.

Mutexes protect shared process-monitoring data and system diagnostic structures.

## Technology Stack

| Component | Technology |
|---|---|
| Programming Language | C |
| Operating System | Embedded Linux |
| Build System | Yocto Project / BitBake |
| Yocto Release | Kirkstone |
| Target Architecture | ARM64 |
| Execution Environment | QEMU |
| Kernel Component | Linux Character Device Driver |
| System Interfaces | `/proc`, POSIX APIs |
| Concurrency | POSIX Threads |
| Process Management | `posix_spawn()`, signals |
| Synchronization | POSIX and kernel mutexes |
| System Logging | syslog, file-based diagnostics |

## Project Structure

```text
System-Health-Monitoring-and-Diagnostics-Framework/
|
|-- source-code/
|   |-- shmdf.c
|   |-- shmdf.h
|   |-- diag-helper.c
|   `-- Makefile
|
|-- source-code2/
|   |-- proc-reg_main.c
|   |-- proc-reg.h
|   |-- helper.c
|   |-- Makefile
|   |-- proc-reg-load
|   `-- proc-reg-unload
|
|-- tester/
|   |-- dummy-proc.c
|   `-- Makefile
|
|-- meta-proj/
|   |-- conf/
|   |-- recipes-core/
|   |-- recipes-proj-service/
|   `-- recipes-dummy-tester/
|
|-- meta-devdrive/
|   |-- conf/
|   |-- recipes-core/
|   `-- recipes-devdrive/
|
|-- build.sh
`-- runqemu.sh
```

## Build and Deployment

The project is integrated into a Yocto-based Linux image using two custom layers:

- `meta-proj`: Contains the SHMDF daemon, dummy test application, and image recipe.
- `meta-devdrive`: Contains the process registration kernel module and its startup integration.

The image is configured for the `qemuarm64` machine.

### 1. Clone the Repository

```bash
git clone --recurse-submodules git@github.com:JayanthBalan/System-Health-Monitoring-and-Diagnostics-Framework.git

cd System-Health-Monitoring-and-Diagnostics-Framework
```

### 2. Initialize the Yocto Build Environment

```bash
source poky/oe-init-build-env build
```

Configure the target machine in `conf/local.conf`:

```bitbake
MACHINE = "qemuarm64"
```

### 3. Add the Custom Layers

```bash
bitbake-layers add-layer ../meta-proj
bitbake-layers add-layer ../meta-devdrive
```

### 4. Build the Image

```bash
bitbake core-image-proj
```

### 5. Run the Image

After a successful build, launch the generated image using QEMU through the Yocto `runqemu` utility:

```bash
runqemu qemuarm64 slirp nographic
```

The custom init scripts load the kernel module, create the character device node, and start the SHMDF daemon during system startup.

## Testing and Validation

A dummy user-space process (`dummy-proc`) is included to validate the process registration, monitoring, and recovery mechanisms.

The application registers its PID through `/dev/process-register` and alternates between normal operation and a CPU-intensive workload.

This provides a controlled way to exercise the framework's health evaluation and recovery paths.

The following behaviours can be observed during testing:

- Successful registration of a user-space process through the character device.
- Collection and logging of system-level metrics.
- Collection of individual process metrics.
- Transitions between Normal, Warning, and Critical health states.
- Detection of excessive CPU utilization.
- Termination and replacement of a critical process.
- Tracking of the replacement PID.
- Enforcement of the configured recovery-attempt limit.

### Diagnostic Output

SHMDF writes periodic diagnostic snapshots to:

```text
/var/log/shmdf.log
```

Operational events, including health-state transitions and process recovery messages, are recorded through syslog.

The dummy application maintains its own execution log at:

```text
/tmp/dummy-process.log
```

## Configuration

The primary monitoring parameters are defined in `source-code/shmdf.h`.

| Parameter | Default Value |
|---|---:|
| Maximum monitored processes | 128 |
| Maximum recovery attempts | 3 |
| Monitoring interval | 50 ms |
| PID polling interval | 100 ms |
| Diagnostic logging interval | 2 seconds |
| CPU warning threshold | 80% |
| CPU critical threshold | 95% |
| Memory warning threshold | 20% |
| Memory critical threshold | 30% |

## Scope and Limitations

SHMDF is a prototype framework developed to demonstrate Linux system programming, kernel-to-user-space communication, process diagnostics, and basic process recovery.

The current implementation has the following boundaries:

- Process registration is explicit; SHMDF does not automatically discover and monitor every process running on the system.
- Recovery is limited to processes that can be successfully identified and recreated using their captured execution information.
- Monitoring and recovery decisions are based on configured CPU and memory thresholds.
- The framework does not provide persistent process supervision across system reboots or a distributed monitoring interface.
- The implementation is intended for a controlled QEMU-based embedded Linux environment rather than unrestricted production deployment.

## Author

**Jayanth Balan**

GitHub: [JayanthBalan](https://github.com/JayanthBalan)