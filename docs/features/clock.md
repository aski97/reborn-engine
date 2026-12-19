# Clock & sleep

| | |
|---|---|
| **Status** | Stable |
| **Since** | v0.1.0 (2026-11-16) |
| **Code** | `engine/include/reborn/core/clock.h`, `engine/src/core/os/clock.c`, `engine/src/core/os/*/…_clock.c` |
| **ADRs** | [0009](../adr/0009-monotonic-clock-and-sleep.md) |

## Summary
A monotonic, high-resolution clock in nanoseconds and a sleep precise to about a millisecond on
both platforms. Base of frame timing (game loop) and of the logger's `t`.

## API
```c
u64 start = rb_time_now();
rb_time_sleep(2 * RB_NS_PER_MS);
f64 dt = rb_time_to_seconds(rb_time_now() - start); /* >= 0.002 */
```

## Spec
- `rb_time_now()`: nanoseconds since an OS-defined origin (usually boot). Never goes back.
  Resolution below a microsecond. Only differences between readings mean something.
- `rb_time_sleep(ns)`: blocks for at least `ns`; 0 returns at once. Typical overshoot: ~0.5 ms on
  Windows, ~0.1 ms on Linux, more on a loaded machine.
- `rb_time_to_seconds(ns)`: `f64` seconds, nanoseconds kept for long durations.
- Stateless: usable before any startup. Thread-safe (no shared state).
- Not a wall clock: for dates, the log's anchor line and `ts` ([logging.md](logging.md)).
- Does not specify whether time spent in system suspend is counted.

## Design
```mermaid
flowchart LR
    API["reborn/core/clock.h"] --> W["win32_clock.c<br/>QueryPerformanceCounter<br/>high-res waitable timer"]
    API --> L["linux_clock.c<br/>clock_gettime / clock_nanosleep<br/>(CLOCK_MONOTONIC)"]
    W --> C["clock.c<br/>rb_time_ticks_to_ns (overflow-safe)"]
    API --> C
    LOG["logger: t"] --> API
```

Windows counts in ticks: their conversion is split into seconds and remainder, as the plain product
overflows after 30 minutes of uptime.

## History
| Version | Date | Change |
|---|---|---|
| v0.1.0 | 2026-11-16 | First version: `rb_time_now`, `rb_time_sleep`, `rb_time_to_seconds` |
