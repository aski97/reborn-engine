# Audio

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.0 (2026-11-29) |
| **Updated** | v0.3.0 (2026-11-29) |
| **Code** | `engine/include/reborn/audio.h`, `engine/src/audio/`, `engine/src/platform/win32/wasapi_audio.c`, `engine/src/platform/linux/pulse_audio.c`, `engine/src/platform/*/…_audio.c` (backend lists), `engine/src/app/app_audio.c` (commands), `sandbox/src/hall_audio.c` (audio hall) |
| **ADRs** | [0036](../adr/0036-audio.md) |

## Summary
Sound output. The sound card reads 48 000 frames a second and never waits, so a thread of the
engine's own keeps its buffer full, whatever the game loop is doing. Without a device the engine
runs silent, and the game never has to check.

## Spec
- **Format:** 32-bit float, stereo, 48 kHz inside the engine; the OS converts to the device
  (WASAPI's `AUTOCONVERTPCM`, the PulseAudio server).
- **Latency:** the device's buffer, 30 ms by default (`rb_app_config.audio.latency_ms`,
  10..500). Every sound waits behind what the buffer holds.
- **Backends,** tried in order: WASAPI (Windows), PulseAudio's simple API (Linux: PulseAudio,
  PipeWire and WSLg servers), then the null backend. `backend = "null"` forces silence, a name
  forces that backend (then null).
- **Underruns:** every write fills the device's buffer, so a write starting more than the
  buffer's length after the previous one ended found it empty. Counted and logged as warnings.
  With PulseAudio the length is the one asked for: a server that grants more can make a long
  stall look like an underrun.
- **Lost device** (unplugged, server gone): the null backend plays at once, and the real ones
  are retried every 2 s, quietly. Without a device at startup the null backend plays for the whole
  run, without retries.
- **Not yet:** the mixer, sounds and WAV files, `audio.capture`; choosing a device, following a
  new default device (headphones plugged in), recording; ALSA or PipeWire backends.

## Design
```mermaid
flowchart LR
    Game -- "tone, stall (atomics)" --> Audio[rb_audio]
    Audio -- "starts" --> Thread[audio thread]
    Thread -- "wait, write" --> Backend{{backend table}}
    Backend --> WASAPI
    Backend --> Pulse[PulseAudio]
    Backend --> Null[null]
    Thread -- "counters (atomics), device events (SPSC ring)" --> Audio
```
- **The loop** (`audio.c`), the same for every backend: `wait` until the device has room, compute
  that many frames in chunks of 1024, `write` them, note the time. A failed `wait` or `write`
  means the device is lost.
- **Backends** (`audio_backend.h`): a name, the size of their state and four functions (`open`,
  `wait`, `write`, `close`), all called on the audio thread. Their state lives in a block the main
  thread allocates at startup, as large as the largest backend's: allocators belong to the main
  thread. A new backend is a file and a line in its platform's list (`win32_audio.c`,
  `linux_audio.c`).
- **Between threads:** the game's requests are atomics read once per chunk; the audio thread's
  counters are atomics; which device opened, or was lost, crosses on an SPSC ring that
  `rb_audio_update` drains once a frame (the app does it).
- **Null backend** (`audio_null.c`): a device simulated on the clock, playing 48 000 frames a
  second from a buffer of the latency asked for, skipping what it missed after a stall.

## API
```c
rb_audio *audio = rb_app_audio(app);
rb_audio_set_test_tone(audio, 440.0f);     /* 0 turns it off */
rb_audio_stats stats = rb_audio_get_stats(audio);
/* stats.backend "wasapi", stats.buffer_frames 1440, stats.underruns 0 */
```
In `configure`: `config->audio.backend = "null";` for a game without sound.

Commands: `audio.state`, `audio.tone <hz|off>`, `audio.stall <ms>` (README).

## Decisions
- WASAPI, PulseAudio's simple API opened at run time, float stereo 48 kHz, 30 ms: [ADR 0036](../adr/0036-audio.md).
- Backends as tables of functions, chosen and swapped at run time; the null backend always last.
- Underruns measured by the engine on the clock, the same way for every backend.

## Future work
- The mixer (several sounds, volumes) and its commands over the SPSC ring; WAV files; sounds.
- `audio.capture <file.wav>`: the mixer's output, for agents and tests.
- Following the default device on Windows (device notifications); ALSA for systems without a
  server; a higher priority for the audio thread if measurements call for it.

## History
| Version | Date | Change |
|---|---|---|
| v0.3.0 | 2026-11-29 | First version: the device, backends, the null backend, the test tone |
