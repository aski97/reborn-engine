# Threads

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.0 (2026-11-29) |
| **Updated** | v0.3.0 (2026-11-29) |
| **Code** | `engine/include/reborn/thread.h`, `engine/src/core/thread.c`, `engine/src/platform/platform_thread.h`, `engine/src/platform/*/…_thread.c`, `engine/src/containers/spsc_ring.c`, `engine/src/core/log.c` (queues), `sandbox/src/game.c` (threads overlay) |
| **ADRs** | [0033](../adr/0033-threads-and-atomics.md) |

## Summary
Named OS threads for work that cannot wait for the frame (the audio thread first), C11 atomics for
the data they share, and a log queue per thread, so every thread logs with the usual macros.

## Spec
- `rb_thread_start` runs a function on a new thread, named in debuggers and profilers (Linux keeps
  15 bytes of the name, Windows needs 10 1607+); `rb_thread_join` waits for it to return. Join
  does not stop a thread: the caller tells it to, usually with an atomic flag.
- Shared data goes through `<stdatomic.h>`; the engine has no wrappers of its own.
- **Confinement:** the engine belongs to the main thread unless a function's documentation says
  otherwise. From any thread today: the clock, the stateless math (`math.h`, `color.h`,
  `camera2d.h`), `rb_thread_get_stats` and, on threads of `rb_thread_start`, the `RB_LOG_*`
  macros. Allocators (and their tracking) are main-thread only.
- **Logging:** on a thread of `rb_thread_start`, a log call formats the record (with
  `vsnprintf`) into the thread's queue (64 records by default) with its own time and returns; the
  main thread delivers queued records to the sinks in `rb_log_drain` (every frame in
  `rb_app_run`, and in `rb_thread_join`). A full queue drops the record and counts it; the next
  drain warns once with the count. FATAL records also go straight to stderr. A thread started some
  other way must not log.
- Records reach the outputs up to a frame late, each thread's in order; `t` is the time they were
  logged. JSON lines carry `"thread"`, console lines `[name]`; main-thread lines are unchanged.
- A frozen main thread (the Win32 modal loop while dragging) drains nothing.

## Design
```mermaid
flowchart LR
    subgraph T["thread 'ticker'"]
        L["RB_LOG_INFO(...)"] --> F["vsnprintf<br/>into a free slot"]
        F --> C["commit<br/>(release store)"]
    end
    subgraph Q["SPSC ring, 64 slots"]
        S["slots"]
    end
    C --> S
    S --> D["rb_log_drain<br/>(acquire load)"]
    subgraph M["main thread, every frame"]
        D --> K["sinks: console, file, ..."]
    end
```

- `platform_thread.h`: start (`_beginthreadex`, so the C runtime sets up its per-thread data;
  `pthread_create`) and join; the name through `SetThreadDescription` (looked up at run time) or
  `pthread_setname_np`.
- `core/thread.c`: the thread, its log queue (`RB_MEMORY_TAG_THREAD`), and the entry function that
  points the thread's `_Thread_local` queue pointer at it.
- `containers/spsc_ring.h`: index-only like `rb_ring`. The producer reserves, writes, commits; the
  consumer peeks, reads, pops. Positions run modulo twice the capacity, so any capacity works
  and no slot is wasted.

## API
```c
static atomic_bool quit;

static void tick(void *user) {
    while (!atomic_load(&quit)) {
        rb_time_sleep(RB_NS_PER_MS);
        RB_LOG_TRACE("tick");            /* queued, delivered by the main thread */
    }
}

rb_thread *ticker = rb_thread_start(&(rb_thread_desc){.name = "ticker", .fn = tick});
rb_thread_stats stats = rb_thread_get_stats(ticker);   /* log_queued, log_capacity, log_dropped */
atomic_store(&quit, true);
rb_thread_join(ticker);
```
```json
{"t":1.279702,"ts":1795950909548,"level":"INFO","thread":"ticker","file":"sandbox/src/game.c","line":236,"func":"sandbox_ticker_run","msg":"Tick 1000"}
```

## Sandbox
L turns the overlay above the frame-time graph from the stats to the threads, then off:
- **THREADS:** the `ticker` thread wakes every millisecond (as an audio thread will), logs
  `Tick N` once a second, and times each of its log calls: last, average and worst in
  microseconds. Its queue (queued / capacity) and the records it dropped. Q makes it log 200
  records at once: 64 arrive, 136 are dropped and counted, the log warns. LAST RECORD is the last
  record of another thread, as a sink of the sandbox received it on the main thread.
- **RACE (C):** two threads add 1 to two counters a million times each: `atomic_fetch_add` reaches
  2 000 000 (green), an atomic load then an atomic store loses the additions that fell in between
  (red, with the count lost). C runs it again.

## Decisions
- Our own wrapper over the OS threads, not C11 `<threads.h>` (a new DLL on Windows, no names);
  `<stdatomic.h>` directly (ADR 0033, A2, B1).
- A queue per thread for logging, formatted on the thread with `vsnprintf`, measured in the
  sandbox (ADR 0033, C3, D1).
- Confinement by default, messages to the main thread (ADR 0033, E2).

## Future work
- A `threads` command for agents, from a registry of the live threads; the cost of log calls
  measured by the engine on every thread.
- Mutexes and condition variables, when threads must wait for each other (asynchronous loading).
- A job system (thread pool) when a game has parallel work.
- Thread priority and stack size in the descriptor, when the audio thread needs them.
- Our own formatter for log calls on other threads, if a measurement shows `vsnprintf` costing
  the audio thread.
- Thread-safe allocators, when a thread must allocate.

## History
| Version | Date | Change |
|---|---|---|
| v0.3.0 | 2026-11-29 | First version: threads, atomics, the SPSC ring, logging from other threads, the sandbox's threads overlay |
