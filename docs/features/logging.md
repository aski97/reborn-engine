# Logging & asserts

| | |
|---|---|
| **Status** | Stable |
| **Since** | v0.1.0 (2026-11-15) |
| **Code** | `engine/include/reborn/core/log.h`, `engine/include/reborn/core/assert.h`, `engine/src/core/log.c`, `engine/src/core/assert.c`, `engine/src/core/os/*/…_console.c` |
| **ADRs** | [0008](../adr/0008-logging-and-asserts.md), [0009](../adr/0009-monotonic-clock-and-sleep.md), [0033](../adr/0033-threads-and-atomics.md), [0076](../adr/0076-the-log-read-afterwards.md) |

## Summary
One global logger with six levels, a colored console for people and a JSON lines file for LLMs
and scripts. `RB_ASSERT` stops on broken invariants in debug builds.

## API
```c
rb_log_startup(&(rb_log_config){
    .console_level = RB_LOG_LEVEL_INFO,
    .file_path = RB_STRING("reborn.log.jsonl"),
    .file_level = RB_LOG_LEVEL_TRACE,
    .previous_files = 5,             /* reborn.log.1.jsonl is the run before; 0: overwritten */
});
RB_LOG_INFO("Window %ux%u", width, height);
RB_ASSERT_MSG(index < count, "index %u of %u", index, count);
rb_log_shutdown();

/* Custom output */
static void my_sink(const rb_log_record *r, void *user) { /* r->message, r->level... */ }
rb_log_add_sink(my_sink, my_data, RB_LOG_LEVEL_WARN);
rb_log_remove_sink(my_sink, my_data);
```
Console and JSON lines (the first line is the clock anchor written by startup):
```
    0.009 INFO  Log clock: t = 0 at 2026-11-15T20:07:18.059+01:00
    0.100 INFO  Window 0x00100000 created: 1280x720 logical, 1600x900 pixels at 120 DPI (125%)
```
```json
{"t":0.008981,"ts":1794769638068,"frame":0,"step":0,"level":"INFO","file":"engine/src/core/log.c","line":383,"func":"log_announce_clock","msg":"Log clock: t = 0 at 2026-11-15T20:07:18.059+01:00"}
{"t":0.099951,"ts":1794769638159,"frame":0,"step":0,"level":"INFO","file":"engine/src/platform/win32/win32_platform.c","line":261,"func":"rb_window_create","msg":"Window 0x00100000 created: 1280x720 logical, 1600x900 pixels at 120 DPI (125%)"}
```

## Spec
- Levels TRACE, DEBUG, INFO, WARN, ERROR, FATAL. FATAL does not stop the program.
- Works at any time: with no sink registered (before `rb_log_startup`, after `rb_log_shutdown`)
  records go to the console.
- Compile-time minimum: TRACE in debug, INFO in release (`RB_LOG_MIN_LEVEL`). Removed calls do not
  evaluate their arguments.
- Up to 8 sinks, each with its own minimum level, called in registration order.
- Messages up to 2047 bytes; longer ones are cut at a UTF-8 boundary and end with `...`.
- The file's path is as given; run by `rb_app_run` it is under `config.log_root`, the player's
  folder by default ([app.md](app.md)).
- Console: stderr, `time LEVEL message`, plus `(file:line)` from WARN up. ANSI colors only on a
  terminal, never with `NO_COLOR` or `TERM=dumb`. UTF-8 shows correctly on the Windows console.
  A Windows release game, which has no console, writes to the terminal it was started from, if any.
- File: JSON lines, flushed after every line. Always valid JSON. At startup the file of the run before
  becomes `<name>.1.jsonl`, that one `.2`, and so on for as many as `previous_files`: 5 for a game run
  by the app, 0 (overwritten) by default. One that another program holds is added to, with a warning.
- `frame` and `step` in each line of the file: those the record was written in, the same numbers as in
  the commands' replies and in a capture's. 0 before the loop starts.
- Time: `t` = seconds since the logger's first use (console and JSON), on the monotonic clock
  (`rb_time_now`): it never jumps. Startup logs the local date and time of `t = 0` (ISO 8601 with
  UTC offset); JSON lines also carry `ts`, milliseconds since 1970 UTC on the wall clock, which
  follows changes of the system time.
- `file` is relative to the repository root (when built by its CMake) and uses `/`.
- `RB_ASSERT` / `RB_ASSERT_MSG`: on in debug (`RB_ASSERT_ENABLED`). Failure: FATAL log, breakpoint
  if a debugger is attached, else `abort()`. Disabled conditions are not evaluated. Only for bugs in
  the calling code (required pointers at public entry points, invariants), never for input or
  environment failures.
- Main thread only, except the `RB_LOG_*` macros on threads of `rb_thread_start`: there the record
  is formatted into the thread's queue, and `rb_log_drain` (every frame in `rb_app_run`) delivers it
  with the thread's name, `[name]` on the console and `"thread"` in the JSON line; a full queue
  drops records and the drain warns with the count. See [threads.md](threads.md). A sink that logs
  is ignored. Sinks must not be added or removed from inside a sink.
- Not yet: categories with their own level, a history in memory, a limit to the file's size, a test
  hook for asserts that fail.

## Design
```mermaid
flowchart LR
    M["RB_LOG_INFO(...)<br/>file, line, func"] --> W["rb_log_write<br/>vsnprintf → message buffer"]
    W --> R["rb_log_record"]
    R -->|"no sinks"| C
    R --> C["console sink<br/>rb_log_format_console"]
    R --> F["file sink<br/>rb_log_format_json"]
    R --> T["other sinks<br/>(tests, future in-game console)"]
    C --> OS["core/os/os_console.h: WriteConsoleW / fwrite"]
    A["RB_ASSERT(cond)"] -->|"false"| AF["rb_assert_fail<br/>FATAL log → debugger break / abort"]
    AF --> W
```

The Windows console is written with `WriteConsoleW`, which shows UTF-8 without changing the
terminal's code page. `file` is relative because the build maps the repository's path away
(`-fmacro-prefix-map`).

## History
| Version | What it brought |
|---|---|
| v0.1.0 | Levels, sinks, console, JSON lines file, `RB_ASSERT` |
| v0.3.0 | Records from other threads; UTF-8 paths on Windows |
| v0.3.2 | The log in the player's folder when the app runs it |
| v0.5.0 | The files of the runs before are kept; each line has its frame and step |
