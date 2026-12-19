# 0067 — PulseAudio through its asynchronous API

- **Status:** Accepted
- **Date:** 2026-12-19

## Context
[ADR 0036](0036-audio.md) chose PulseAudio's simple API: connect, write, free. Each call returns
only when the server has answered, or has made room. A server that is alive but no longer plays
never does: the audio thread stays in the call, and the shutdown, which waits for the thread, never
ends. Reproduced on PulseAudio 17 with the server's process stopped and with its sink suspended. The
engine does not know either: no device is lost, the null backend never takes over.

The rest of ADR 0036 stands, its contract for backends included: `wait` blocks at most about
100 ms, so that the thread notices a quit. WASAPI keeps it; the simple API cannot.

## Options
1. **The asynchronous API, `libpulse`, its main loop run by our audio thread** — every wait is ours,
   with a limit; it also tells the buffer granted and the sink's name, which the simple API hides.
   About twenty functions instead of four. No new library: the simple API is a layer over this one.
2. **The asynchronous API with its threaded main loop** — the library's own thread handles the
   connection; a second thread and a lock, for nothing our thread cannot do.
3. **The simple API, the thread abandoned when it does not answer** — little code; what the thread
   uses can never be freed, and while the game runs the audio stays stuck, unnoticed.
4. **PipeWire or ALSA directly** — a new backend each, and PulseAudio servers would still need this.

## Decision
**1.**
- **`wait`** runs the main loop until the server asks for frames, at most 100 ms.
- **Lost after 2 s without room:** logged, the null backend plays and the retries begin, as for a
  device unplugged. Only time spent waiting counts: a stall of our own is not the server's.
- **`open`** gives up on a server that does not answer within the same 2 s, for each of its steps
  (the connection, the stream, the first sound), and at once when the engine is shutting down:
  `rb_audio_open_desc` carries the thread's quit flag.
- **A server that is not running** is still started by the library, where the system allows it
  (*autospawn*), as with the simple API: elsewhere it changes nothing, there it is what gives
  sound.
- **`open` ends when the device plays:** it waits, within the same limit, until the server has
  taken some of the first buffer. Before that nothing can run dry: PulseAudio's null sink, what a
  machine without a sound card has, sleeps up to 2 s first, which would count as an underrun.
- **On a retry a device that does not play is a failure:** a suspended sink accepts a stream and
  its first buffer, then asks for nothing. It would be back and lost again every few seconds, with
  a warning each time. At startup the open goes on with it: a device slow to wake, a Bluetooth one,
  would leave the game silent for the whole run, as startup has no retries.
  `rb_audio_open_desc.quiet` becomes `retry`, as it now says more than what to log.

## Consequences
- The shutdown takes at most about 100 ms, also with a server that no longer answers. One
  exception, as before: while the library starts a server it blocks until that program ends (7 s
  with one made to take 8), and nothing of ours can cut it short.
- Underruns on PulseAudio are now seen. The simple API's write returned once there was room again,
  so the time without frames passed inside it, unmeasured: on a loaded machine the server reported
  9 to 12 of them in 9 s, the engine none. Now the two counts agree within one, and the threshold
  is the buffer granted, no longer the one asked for.
- While a server does not answer, each retry holds the audio thread for 2 s or more: the game's
  requests wait in their ring.
- The device's name and buffer are those of the opening: when the user moves the sound to another
  output it goes on there, and both are out of date. Updating them waits in the backlog.
- A server that never answers is tested with a socket that stays silent, no sound server needed;
  one that stops while playing needs a real one: checked by hand, on PulseAudio 17 and PipeWire
  1.6.
