# Threads

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.0 (2026-11-29) |
| **Code** | `engine/include/reborn/core/thread.h`, `engine/src/core/thread.c`, `engine/src/core/os/os_thread.h`, `engine/src/core/os/*/…_thread.c`, `engine/src/core/containers/spsc_ring.c`, `engine/src/core/log.c` (queues) |
| **ADRs** | [0033](../adr/0033-threads-and-atomics.md), [0040](../adr/0040-threads-readable-by-agents.md), [0064](../adr/0064-replies-written-in-json.md), [0077](../adr/0077-files-written-in-the-background.md), [0098](../adr/0098-captures-written-by-a-thread.md) |

## Summary
Named OS threads for work that cannot wait for the frame, or that the frame should not wait for, C11
atomics for the data they share, and a log queue per thread, so every thread logs with the usual
macros.

The engine's own:

| Thread | What it does | Alive |
|---|---|---|
| `audio` | Mixes and feeds the device ([audio.md](audio.md)) | The whole run |
| `files` | Writes files in the background ([files.md](files.md)) | From the first such write |
| `capture` | Encodes a screenshot asked for from a connection ([screen-capture.md](screen-capture.md)) | Until the file is there |

## API
```c
static atomic_bool quit;

static void tick(void *user) {
    while (!atomic_load(&quit)) {
        rb_time_sleep(RB_NS_PER_MS);
        RB_LOG_TRACE("tick");            /* queued, delivered by the main thread */
    }
}

rb_thread *ticker = rb_thread_start(&(rb_thread_desc){.name = RB_STRING("ticker"), .fn = tick});
rb_thread_stats stats = rb_thread_get_stats(ticker);   /* running, log queue, log call times */
atomic_store(&quit, true);
rb_thread_join(ticker);

for (u32 i = 0; i < rb_thread_get_count(); ++i) { /* every thread alive, main thread only */
    const rb_thread *thread = rb_thread_at(i);
    RB_LOG_INFO("%u %s", rb_thread_get_id(thread), rb_thread_get_name(thread));
}
```
```json
{"t":1.279702,"ts":1795950909548,"frame":75,"step":76,"level":"TRACE","thread":"ticker","file":"src/game.c","line":64,"func":"tick","msg":"tick"}
```

## Spec
- `rb_thread_start` runs a function on a new thread, named in debuggers and profilers (Linux keeps
  15 bytes of the name, Windows needs 10 1607+); `rb_thread_join` waits for it to return. Join
  does not stop a thread: the caller tells it to, usually with an atomic flag.
- Shared data goes through `<stdatomic.h>`; the engine has no wrappers of its own.
- **Confinement:** the engine belongs to the main thread unless a function's documentation says
  otherwise. From any thread today: the clock, the stateless math (`math.h`, `color.h`,
  `camera2d.h`), `rb_thread_get_stats` and, on threads of `rb_thread_start`, the `RB_LOG_*`
  macros. A game allocates on the main thread only. `strerror` is safe from any thread: both C
  runtimes (the UCRT, glibc from 2.32) give each its own buffer.
- **Logging:** on a thread of `rb_thread_start`, a log call formats the record (with
  `vsnprintf`) into the thread's queue (64 records by default) with its own time and returns; the
  main thread delivers queued records to the sinks in `rb_log_drain` (every frame in
  `rb_app_run`, and in `rb_thread_join`). A full queue drops the record and counts it; the next
  drain warns once with the count. FATAL records also go straight to stderr. A thread started some
  other way must not log.
- Records reach the outputs up to a frame late, each thread's in order; `t` is the time they were
  logged. JSON lines carry `"thread"`, console lines `[name]`; main-thread lines are unchanged.
- A frozen main thread (the Win32 modal loop while dragging) drains nothing.
- **Registry:** the threads alive, started and not yet joined, in start order, at most
  `RB_THREAD_MAX_COUNT` (16, the log's queues as many): `rb_thread_get_count`, `rb_thread_at` (main
  thread only, const: only the starter joins). `rb_thread_get_id`: 1 for the first thread, never
  reused. The main thread is not listed.
- **Stats** (`rb_thread_get_stats`, any thread): `running` (until the function returns, joined or
  not), the log queue (`log_queued`, `log_capacity`, `log_dropped`) and the cost of the log calls
  that queued a record, formatting included: `log_calls`, `log_ns_total`, `log_ns_avg`,
  `log_ns_last`, `log_ns_max` (since the start), cumulative atomics written by the thread itself.
  Two clock reads per queued call. Measured on Windows, a call takes in release about 8 µs once a
  second (cold caches), 1.2 µs in a burst; debug 20 and 4 µs. Under 1% of a 10 ms audio buffer.
- **Command:** `thread.stats` ([commands.md](commands.md)): `count`, then each thread with its
  `id`, `name`, `running`, `log` and `log_call_us` (`calls`, `last`, `avg`, `max`).
- **Not yet:** mutexes and condition variables, semaphores for the games, a pool of threads for jobs,
  a thread's priority and stack size, a game's allocations on other threads.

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

- `core/os/os_thread.h`: start (`_beginthreadex`, so the C runtime sets up its per-thread data;
  `pthread_create`) and join; the name through `SetThreadDescription` (looked up at run time) or
  `pthread_setname_np`.
- `core/thread.c`: the thread, its log queue (`RB_MEMORY_TAG_THREAD`), and the entry function that
  points the thread's `_Thread_local` queue pointer at it.
- `core/os/os_semaphore.h` (internal): a count a thread sleeps on while it is zero. What was written
  before a post is seen by the one whose wait took it, so what is handed over needs no atomics. Never
  waited on by the audio thread.
- `core/containers/spsc_ring.h`: index-only like `rb_ring`. The producer reserves, writes, commits;
  the consumer peeks, reads, pops. Positions run modulo twice the capacity, so any capacity works
  and no slot is wasted.

## History
| Version | What it brought |
|---|---|
| v0.3.0 | Threads, atomics, the ring between two threads, logging from any thread, `thread.stats` |
| v0.4.0 | `rb_thread_get_` functions, `RB_THREAD_MAX_COUNT`: new names |
