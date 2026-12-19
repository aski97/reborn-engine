# 0040 — Threads readable by agents

- **Status:** Accepted
- **Changed by:** [0064](0064-replies-written-in-json.md) (D1: `threads` is an array)
- **Date:** 2026-12-06

## Context
Threads exist since ADR 0033: the audio thread, and in the sandbox a ticker and a race. What they
do is seen only on screen: the sandbox's threads hall shows the ticker's log queue and times its
log calls by hand, around its own calls. An agent cannot tell whether the audio thread still runs,
whether its log queue fills or drops records, or what a log call costs it; nobody measures the
audio thread's log calls at all. That cost decides one of ADR 0033's open questions: whether
`vsnprintf` on another thread must give way to a formatter of our own.

Only `rb_thread_start`'s caller knows a thread exists: the engine keeps no list. The log keeps
its queues (at most 16), but the log is not the threads' registry.

## Options
**A. The registry of live threads** (internal)
1. A fixed table in `core/thread.c`, as many places as the log has queues — no allocation, the
   start order kept; start adds, join removes, both on the main thread, so no atomics.
2. A list linked through the `rb_thread` structs — no limit of its own, but the log's stays: more
   code for nothing today.

**B. Reading it from outside** (public: the sandbox and the games build on it)
1. `rb_thread_count()` and `rb_thread_at(index)`, main thread only, in start order.
2. `rb_threads_list(out, capacity)`, copied into the caller's buffer — the caller sizes it.
3. A callback per thread — awkward in C (state through a `void *`).

**C. The cost of log calls** (in the log, on the thread that logs)
1. Cumulative atomic counters, every build: calls, total, last and longest time — two clock reads
   (about 50 ns) on a call of about a microsecond; readers derive averages and differences. The
   longest counts from the start, the first call's cold caches included.
2. Debug builds only — free in release, and no numbers where they matter.
3. A one-second window, as the frame statistics — someone must reset it while the thread writes:
   a second writer, and a protocol for it.

**D. The command's reply** (agents parse it: a contract)
1. Objects keyed by the thread's number (start order, never reused), as `audio.sounds` keys
   sounds by handle; names may repeat, so they cannot be keys.
2. JSON arrays in the reply writer — a general addition, wanted one day for lists without a
   natural key; no command needs one yet.

## Decision
**A1, B1, C1, D1.**
- **Registry** (`core/thread.c`): `RB_THREAD_MAX` (16) places, filled by `rb_thread_start` and
  emptied by `rb_thread_join`; the log's queues are as many (`RB_LOG_MAX_QUEUES` is
  `RB_THREAD_MAX`). The main thread is not in it: its records are not queued, its time is in the
  frame statistics.
- **API** (`reborn/thread.h`): `rb_thread_count()`, `rb_thread_at(index)` (a `const rb_thread *`:
  a reader lists threads, only their starter joins them), `rb_thread_id(thread)` (1 for the first
  thread started, never reused; not the OS's id).
- **`rb_thread_stats`** gains `running` (true from the start until the function returns: a thread
  that ended on an error shows before anyone joins it) and the cost of the log calls that queued a
  record: `log_calls`, `log_ns_total`, `log_ns_avg`, `log_ns_last`, `log_ns_max`. A dropped call
  is only counted (`log_dropped`): it formats nothing.
- **Command:** `thread.stats`, in the threads' group as the commands' naming asks (`memory.stats`):
  `count` and `threads`, keyed by id, each with `name`, `running`, `log` (`queued`, `capacity`,
  `dropped`) and `log_call_us` (`calls`, `last`, `avg`, `max`).
- **Sandbox:** the threads hall reads the engine's numbers instead of timing the ticker's calls,
  and lists every live thread, the audio thread included. `sandbox.state` gives the hall shown
  and the camera, for agents moving through the gallery.

## Consequences
- An agent checks the audio thread with one command: alive, its queue, what logging costs it.
- The `vsnprintf` question of ADR 0033 is answered by numbers from the engine, on the thread that
  matters.
- Every queued log call on another thread pays two clock reads.
- A job system with more workers than 16 raises one constant, for the registry and the log
  together.
