# 0033 — Threads, atomics and logging from other threads

- **Status:** Accepted
- **Changed by:** [0098](0098-captures-written-by-a-thread.md) (thread safety: the engine's own threads
  allocate from the heap, its counters atomic)
- **Date:** 2026-11-29

## Context
Orbit's sounds need an audio thread: the device reads 48 000 samples a second, typically in
buffers of 480 (10 ms), and someone must refill each one before it runs out. The game loop cannot:
a frame waits for vsync, a resize rebuilds the swapchain, a load reads a file, and any pause longer
than the buffer is heard as a click (an underrun). So the engine needs a second thread, and with
it three things it has never had:
- **Threads.** C11 added `<threads.h>`, but on Windows Microsoft's runtime has it only since
  VS 2022 17.8 (2023), in a DLL of its own: with our dynamic runtime (`/MD`) every executable
  would depend on `VCRUNTIME140_THREADS.dll` (checked with `llvm-objdump`). It cannot name a
  thread, set its priority or its stack size.
- **Shared data.** Two threads touching the same variable without synchronization is a data race:
  undefined behavior in C, lost updates and reordered writes in practice. The audio thread must
  never wait on a lock the game holds (if the game is descheduled while holding it, the buffer
  runs dry).
- **Logging.** The logger formats into static buffers and writes files: not thread-safe, and
  disk writes can block for milliseconds. Every later thread (asset loading, a job system) will
  want to log too.

## Options
**A. Threads**
1. C11 `<threads.h>` — standard, no code of ours; a new DLL on Windows, a young implementation,
   no names or priority.
2. Our own wrapper in the platform layer over `_beginthreadex` and pthreads (ADR 0006) — about 60
   lines per backend; names shown by debuggers and profilers, errors logged and returned, room for
   priority and stack size, no new DLL.

**B. Atomics**
1. C11 `<stdatomic.h>` used directly — a language feature: Clang generates the instructions on
   both platforms (checked: two threads, 200 000 atomic increments, exact).
2. Our own wrappers over compiler builtins — only useful with a compiler without C11 atomics
   (MSVC still marks them experimental), which ADR 0001 rules out.

**C. Logging from another thread**
1. A mutex around the logger — simple; the audio thread could wait while the main thread writes
   the file.
2. The thread never logs: it updates atomic counters, the main thread logs their changes — never
   loses a count, costs one instruction; only what was decided in advance can be reported, no
   details, no exact time.
3. A queue per thread: the thread formats its message into a slot of a lock-free
   single-producer single-consumer (SPSC) ring, the main thread drains the rings each frame into
   the usual outputs — the same `RB_LOG_*` macros from every thread, exact times, any message;
   fixed slots, messages dropped (and counted) when a ring is full, formatting costs the logging
   thread a little time.

**D. Formatting on the logging thread**
1. `vsnprintf` into the slot — no code; about a microsecond, but the C runtime does not promise
   it takes no lock and allocates nothing (locale data on Windows, wide precisions in glibc).
2. Our own `printf` subset — no lock, no allocation, no locale, guaranteed; 300–400 lines, and
   exact `float` output is hard; the time spent formatting stays.
3. Deferred formatting (binary logging): the thread copies the format pointer and the raw
   arguments, the main thread formats — about 100 ns on the thread; needs D2 on the main thread
   too (a `va_list` cannot be rebuilt portably) and a scan of the format to copy the arguments.

**E. When something is not thread-safe**
1. Make every engine function thread-safe — pays a lock on every call, even with one thread (as
   Java's `Vector`, later replaced by `ArrayList`).
2. Confinement by default: everything belongs to the main thread unless its documentation says
   otherwise; other threads reach a main-thread system by messages (as Swing's `invokeLater`), or
   keep data of their own — costs nothing where no thread is involved.

## Decision
**A2, B1, C3, D1 (measured), E2.**
- **Threads (`reborn/thread.h`):** public, because the sandbox demonstrates them through the
  public API. `rb_thread_start` takes a descriptor whose later fields default to zero (name,
  function, user pointer, log capacity, allocator) and returns an opaque thread;
  `rb_thread_join` waits for its function to return, delivers its last log messages and frees it.
  The thread function returns nothing: a thread that must stop is told so by the caller (an
  atomic flag), then joined. Names are copied (up to 31 bytes) and given to the OS: Linux keeps 15
  bytes, Windows takes them through `SetThreadDescription` (Windows 10 1607+, looked up at run
  time; older versions just show no name).
- **Platform layer (`platform/platform_thread.h`):** start with a name, join. Windows uses
  `_beginthreadex`, not `CreateThread`: the C runtime sets up its per-thread data for threads it
  starts itself.
- **Atomics:** `<stdatomic.h>` wherever needed, engine and games alike.
- **SPSC ring (`containers/spsc_ring.h`):** index-only like `rb_ring` (ADR 0007): the producer
  reserves a slot, writes it and commits; the consumer peeks, reads and pops. Commit and pop
  are the atomic stores (release order) that publish the slot to the other side, which
  loads them with acquire order. Positions run modulo twice the capacity, so any capacity works
  and a full ring is told apart from an empty one without a wasted slot.
- **Logging:** every thread started by `rb_thread_start` owns a ring of `log_capacity` messages
  (64 by default, about 2 KiB each), found through a `_Thread_local` pointer. `rb_log_write` on
  such a thread formats into the next free slot with its own time and returns; on a full ring the
  message is dropped and a counter grows. `rb_log_drain` (main thread; the app calls it every
  frame, `rb_thread_join` once more) hands the queued records to the sinks with the thread's name
  (`rb_log_record.thread`, NULL on the main thread: `"thread"` in the JSON line, `[name]` on the
  console) and logs a warning with the count of messages dropped since the last drain. Records of
  different threads arrive in drain order; their times tell the real order. A FATAL record (an
  assert) also goes straight to stderr: the process is about to stop and may never drain.
  A thread not started by `rb_thread_start` must not log.
- **Formatting:** `vsnprintf`, as on the main thread. The sandbox measures every log call of its
  worker thread (average and worst in nanoseconds); our own formatter waits in the backlog until a
  measurement shows a log call costing the audio thread. Either way the audio thread logs events
  (an underrun, a lost device), never once per buffer.
- **Thread safety:** confinement. Callable from any thread today: the clock (`rb_time_*`),
  the stateless math (`math.h`, `color.h`, `camera2d.h`), `rb_log_write` (from threads of
  `rb_thread_start`) and `rb_thread_get_stats`. Everything else, allocators included, is
  main-thread only.

## Consequences
- The audio thread, and every later one, is a named thread that logs with the usual macros; the
  JSON log says which thread wrote each line.
- The engine links pthreads on Linux; no new DLL on Windows.
- The ring that carries log records will carry the game's commands to the audio thread.
- A frozen main thread (the Win32 modal loop while dragging) drains nothing: a busy thread's
  messages beyond its capacity are dropped, and the drop is reported once the loop resumes.
- Records arrive at the sinks up to a frame late; a crash loses the queued ones (FATAL excepted).
- Not yet: mutexes and condition variables (threads that wait for each other), a thread pool or
  job system, thread-safe allocators, priorities: in the backlog with the features that will need
  them.
