# zephyr-sensor-node ![CI](https://github.com/sanj1t/zephyr-sensor-node/actions/workflows/ci.yaml/badge.svg)
A Zephyr RTOS application for `native_sim` that demonstrates a modular embedded software architecture: periodic sensor sampling, inter-thread communication, mutex-protected shared state, runtime fault injection, task watchdog supervision, and a Zephyr shell command interface. It includes ztest unit-test suites run with Twister, and a GitHub Actions workflow that builds and tests every push.

## Overview

The application implements a small sensor pipeline:

- A periodic timer triggers sensor sampling.
- A delayable work item produces a sensor sample.
- The sample is placed into a message queue and a semaphore is given.
- The main thread waits on the semaphore, consumes the sample, and updates shared state.
- Both the producer and the consumer are supervised by the Zephyr task watchdog.
- A Zephyr shell provides runtime commands for status, statistics, and fault injection.

The project is built to show common Zephyr RTOS patterns in a small, readable codebase.

## Architecture

```text
+-------------------+        +-------------------+
|   Timer + Work    |        |   Main Thread     |
|  (Sensor Module)  |        |  (Consumer)       |
+---------+---------+        +---------+---------+
          |                            ^
          |  sensor_sample_t           |
          +------------> k_msgq -------+
          |                            |
          +------------> semaphore ----+
          |                            |
          | feed                  feed |
          v                            v
+--------------------------------------------------+
|       Task Watchdog (watchdog_module.c)          |
+------------------------+-------------------------+
                         | expiry -> work item
                         v
              +----------+----------+
              |     Shared State    |
              |   (app_state.c)     |
              +----------+----------+
                         ^
                         |
              +----------+----------+
              |     Zephyr Shell    |
              |   (command_module)  |
              +---------------------+
```

Sample generation lives in a separate pure module, `sensor_logic.c`, which has no kernel dependencies and is unit tested in isolation. `sensor_module.c` owns the timer, work item, queue, and semaphore, and calls into `sensor_logic.c` for each value.

The watchdog expiry callback only submits a work item. The work handler records the expiry in shared state, so the callback never takes a mutex.

## Features

- Timer-driven periodic sampling every 1000 ms.
- Producer/consumer pipeline using `k_msgq` and a semaphore.
- Shared application state protected by a mutex.
- Task watchdog supervision of the producer and consumer, with expiry recording and automatic recovery detection.
- Five injectable fault types: `range`, `stuck`, `noisy`, `stall`, and `drift`.
- Fault duration tracking and warning-level logging while a fault is active.
- Queue drop counting.
- Zephyr shell command interface under a single `app` root command.
- Unit tests for the sensor logic and the shared state module using ztest and Twister.
- GitHub Actions CI that builds the app and runs the Twister suites on every push.
- Runs on `native_sim` with no hardware required.

## Fault types

| Fault | Shell command | Behavior |
|---|---|---|
| None | `app fault_off` | Values cycle through 20–30 |
| Range | `app fault_range` | Out-of-range value (`999`) |
| Stuck | `app fault_stuck` | Value stops changing |
| Noisy | `app fault_noisy` | Value varies with the sample sequence number |
| Stall | `app fault_stall` | Producer stops sampling and stops feeding its watchdog channel, so the task watchdog expires |
| Drift | `app fault_drift` | Value ramps steadily away from its held base value, eventually leaving the normal range |

## Task watchdog

The producer and the consumer each have a task watchdog channel with a 3000 ms timeout. The producer feeds its channel after each sampling cycle. The consumer feeds its channel every loop iteration, at most 1000 ms apart.

When a channel expires, the application records the expiry, logs an error, and keeps running. This keeps the detect-and-recover flow visible in the simulator. On a real device the expiry callback would normally trigger a reset or a safe state. When the producer resumes sampling, the tripped flag clears and the expiry count is kept.

To see it:

```text
app fault_stall      # producer stops; expiry is logged after about 3 s
app status           # watchdog: TRIPPED
app fault_off        # producer resumes; the tripped flag clears
app status           # watchdog: ok
app stats            # watchdog_expiries: 1
```

`native_sim` uses simulated time, so this demonstrates the logic and the API usage, not the timing of a real watchdog peripheral.

## Example session

Drift fault, then a stall that trips the task watchdog, then recovery.

```text
sensor-node:~$ app fault_drift
Fault mode enabled: drift
[00:00:25.250,000] <wrn> sensor_module: Fault sample seq=24 type=5 value=22 duration=570 ms
[00:00:26.260,000] <wrn> sensor_module: Fault sample seq=25 type=5 value=23 duration=1580 ms
[00:00:27.270,000] <wrn> sensor_module: Fault sample seq=26 type=5 value=24 duration=2590 ms
[00:00:28.280,000] <wrn> sensor_module: Fault sample seq=27 type=5 value=25 duration=3600 ms
[00:00:29.290,000] <wrn> sensor_module: Fault sample seq=28 type=5 value=26 duration=4610 ms
[00:00:30.300,000] <wrn> sensor_module: Fault sample seq=29 type=5 value=27 duration=5620 ms
[00:00:31.310,000] <wrn> sensor_module: Fault sample seq=30 type=5 value=28 duration=6630 ms
[00:00:32.320,000] <wrn> sensor_module: Fault sample seq=31 type=5 value=29 duration=7640 ms
[00:00:33.330,000] <wrn> sensor_module: Fault sample seq=32 type=5 value=30 duration=8650 ms
[00:00:34.340,000] <wrn> sensor_module: Fault sample seq=33 type=5 value=31 duration=9660 ms

sensor-node:~$ app status
STATUS
  latest_value: 31
  fault_mode: enabled
  fault_type: drift
  fault_active: yes
  watchdog: ok

sensor-node:~$ app fault_stall
Fault mode enabled: stall
[00:00:46.460,000] <wrn> sensor_module: Producer stalled by fault injection, not sampling
[00:00:48.450,000] <err> watchdog_module: Task watchdog expired: producer (channel 0)

sensor-node:~$ app status
STATUS
  latest_value: 28
  fault_type: stall
  watchdog: TRIPPED

sensor-node:~$ app fault_off
Fault mode disabled
[00:01:01.610,000] <inf> sensor_module: Producer recovered, watchdog flag cleared
[00:01:01.610,000] <inf> sensor_module: Produced sample seq=45 value=29 fault=0

sensor-node:~$ app stats
STATS
  samples_produced: 52
  samples_processed: 52
  queue_drops: 0
  watchdog_expiries: 14
```

## Shell commands

| Command | Description |
|---|---|
| `app status` | Current health and state: latest value, fault mode and type, watchdog state, last activity timestamps, queue health |
| `app stats` | Cumulative counters: samples produced and processed, queue drops, heartbeat count, watchdog expiries, fault duration |
| `app fault_range` | Enable the range fault |
| `app fault_stuck` | Enable the stuck fault |
| `app fault_noisy` | Enable the noisy fault |
| `app fault_stall` | Stall the producer to trip the task watchdog |
| `app fault_drift` | Enable the drift fault |
| `app fault_off` | Clear all faults and resume normal operation |

Example:

```text
sensor-node:~$ app status
STATUS
  latest_value: 25
  fault_mode: disabled
  fault_type: none
  fault_active: no
  watchdog: ok
  last_sensor_seen_ms: 12345
  last_processing_seen_ms: 12345
  queue_health: healthy

sensor-node:~$ app stats
STATS
  samples_produced: 42
  samples_processed: 42
  queue_drops: 0
  heartbeat_count: 43
  watchdog_expiries: 0
  fault_duration_ms: 0
```

`heartbeat_count` counts consumer loop iterations, so it can run slightly ahead of `samples_processed`.

## Build and run

Prerequisites: a working Zephyr workspace (this project was developed against a Zephyr development build, `v4.4.0-7914-g7608f5eb4565`) and a host toolchain capable of building `native_sim`.

```bash
source ~/zephyrproject/.venv/bin/activate
export ZEPHYR_BASE=~/zephyrproject/zephyr
cd ~/zephyr-sensor-node/app
west build -b native_sim . --pristine
west build -t run
```

The run prints a pseudo-terminal path for the shell UART, for example `/dev/pts/1`. In a second terminal, attach to it:

```bash
screen /dev/pts/1
```

Press Enter to get the shell prompt, then run `help` or any `app` command. To exit `screen`, press `Ctrl+A`, then `k`, then `y`.

## Testing

Unit tests live in `tests/` and run with Twister:

| Suite | Covers |
|---|---|
| `app.sensor_logic` | Normal 20–30 cycle and wrap-around, range, stuck, noisy, stall, and drift behavior, and the produce/skip decision |
| `app.app_state` | Initialization, counters, fault mode set and clear, watchdog expiry recording and recovery, timestamps, and snapshot copy semantics |

```bash
source ~/zephyrproject/.venv/bin/activate
export ZEPHYR_BASE=~/zephyrproject/zephyr
cd ~/zephyr-sensor-node
west twister -T tests -p native_sim -v
```

Twister writes its results to `twister-out/`, which is git-ignored. The shared state tests check logic and snapshot behavior from a single thread. They do not stress the mutex under contention.

## Continuous integration

The workflow in `.github/workflows/ci.yaml` runs on every push and pull request. It sets up a Zephyr workspace from `west.yml`, builds the application for `native_sim`, and runs the Twister suites.

CI builds against the Zephyr revision pinned in `west.yml`. To update it, change the `revision` field and confirm CI passes.

## Project structure

```text
zephyr-sensor-node/
├── .github/
│   └── workflows/
│       └── ci.yaml
├── app/
│   ├── CMakeLists.txt
│   ├── prj.conf
│   ├── include/
│   │   ├── app_state.h
│   │   ├── app_types.h
│   │   ├── command_module.h
│   │   ├── sensor_logic.h
│   │   ├── sensor_module.h
│   │   └── watchdog_module.h
│   └── src/
│       ├── app_state.c
│       ├── command_module.c
│       ├── main.c
│       ├── sensor_logic.c
│       ├── sensor_module.c
│       └── watchdog_module.c
├── tests/
│   ├── app_state/
│   │   ├── CMakeLists.txt
│   │   ├── prj.conf
│   │   ├── testcase.yaml
│   │   └── src/
│   │       └── main.c
│   └── sensor_logic/
│       ├── CMakeLists.txt
│       ├── prj.conf
│       ├── testcase.yaml
│       └── src/
│           └── main.c
├── .gitignore
├── LICENSE
├── README.md
└── west.yml
```

## What this demonstrates

- Zephyr application structure with separated modules and shared type definitions.
- Kernel objects in a working pipeline: timers, delayable work, message queues, semaphores, and mutexes.
- Task watchdog supervision of multiple threads, with expiry handled outside the callback context.
- Thread-safe shared state accessed through copy-out snapshots.
- Producer/consumer design with explicit overflow handling and drop counting.
- Runtime diagnostics through the Zephyr shell, with a clear split between current status and cumulative statistics.
- Fault injection for exercising error-handling and recovery paths without hardware.
- Separation of pure logic from kernel code so it can be unit tested with ztest and Twister.
- Automated build and test through GitHub Actions against a pinned Zephyr revision.
- Simulation-first embedded development with `native_sim`.

## Future work

- Add a multi-threaded stress test for the shared state mutex.
- Add a real hardware target and a hardware watchdog fallback.

## License

MIT License. See `LICENSE` for details.
