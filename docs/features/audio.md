# Audio

| | |
|---|---|
| **Status** | In progress |
| **Since** | v0.3.0 (2026-11-29) |
| **Code** | `engine/include/reborn/audio/audio.h`, `engine/src/audio/`, `engine/src/app/app_audio.c` (commands) |
| **ADRs** | [0036](../adr/0036-audio.md), [0064](../adr/0064-replies-written-in-json.md), [0067](../adr/0067-pulseaudio-without-blocking.md), [0099](../adr/0099-groups-of-voices-and-fades.md), [0100](../adr/0100-music-in-qoa.md) |

## Summary
Sound effects and music. The sound card reads 48 000 frames a second and never waits, so a thread of
the engine's own keeps its buffer full, whatever the game loop is doing. What it plays is a mix: every
sound playing (a voice) times its volume and its group's, summed, times the master volume. Effects
come from WAV files, music from QOA ones, a tenth of the size in memory; or the game makes the
samples. Without a device the engine runs silent, and the game never has to check.

## API
```c
enum { MY_GROUP_EFFECTS, MY_GROUP_MUSIC };

/* A game's files come from the asset manager (assets.md). */
rb_audio *audio = rb_app_get_audio(app);
rb_sound  click = rb_assets_load_sound(assets, RB_STRING("sounds/click.wav"), NULL);
rb_sound  track = rb_assets_load_sound(assets, RB_STRING("music/song.qoa"), NULL);
rb_sound_play(audio, click, NULL);                                /* once, as recorded */

/* Music that fades in, is lowered for a while, then fades out and ends. */
rb_voice song = rb_sound_play(audio, track, &(rb_sound_play_desc){
    .volume_db = RB_AUDIO_VOLUME_DB_MIN, .loop = true, .group = MY_GROUP_MUSIC});
rb_voice_set_volume(audio, song, 0.0f, 2.0f);
rb_voice_set_volume(audio, song, -10.0f, 0.5f);
rb_voice_stop(audio, song, 2.0f);                                 /* 0: at once, with no click */

/* The player's sliders. */
rb_audio_set_group_volume(audio, MY_GROUP_MUSIC, -12.0f, 0.0f);
rb_audio_set_volume(audio, -6.0f);                                /* the master */

/* A sound made in code. */
rb_sound bounce = rb_sound_create(audio, &(rb_sound_desc){
    .samples = samples, .frames = 4800, .channels = 1, .name = RB_STRING("bounce")}); /* copied */
rb_sound_destroy(audio, bounce);

rb_sound_info info;
rb_sound_get_info(audio, click, &info);  /* info.source_rate 44100, info.frames at 48 kHz */

rb_audio_set_test_tone(audio, 440.0f);     /* 0 turns it off */
rb_audio_stats stats = rb_audio_get_stats(audio);
/* stats.backend "wasapi", stats.buffer_frames 1440, stats.underruns 0, stats.voices 1 */
```
Music, from a WAV file (any rate) to the one the game loads:
```sh
./build/release/bin/reborn-qoa song.wav games/my_game/assets/music/song.qoa
```
In `configure`: `config->audio.backend = RB_STRING("null");` for a game without sound.

A game plays its sounds from a layer of its own, `<game>_sound`: the step's events choose the
sounds, a pure function its tests check, then the layer plays them:
`games/<name>/src/<name>_sound.c`. Tracks that take turns: `games/seedling/src/seedling_music.c`.

Commands: the `audio.*` group ([commands.md](commands.md#engine-commands)).

Downloaded sounds are CC0 only, credited in their assets folder's `CREDITS.md`.

## Spec
- **Format:** 32-bit float, stereo, 48 kHz inside the engine; the OS converts to the device
  (WASAPI's `AUTOCONVERTPCM`, the PulseAudio server).
- **Latency:** the device's buffer, 30 ms by default (`rb_app_config.audio.latency_ms`,
  10..500). Every sound waits behind what the buffer holds.
- **Backends,** tried in order: WASAPI (Windows), PulseAudio (Linux: PulseAudio, PipeWire
  and WSLg servers), then the null backend. `backend = "null"` forces silence, a name
  forces that backend (then null).
- **Underruns:** every write fills the device's buffer, so a write starting more than the
  buffer's length after the previous one ended found it empty. Counted and logged as warnings.
  The length is the one granted at the opening, which a PulseAudio server may choose other than
  asked; so is the device's name in `audio.state`, even if the sound is then moved elsewhere.
- **Lost device** (unplugged, server gone, or a PulseAudio server that takes nothing for 2 s:
  stopped, its sink suspended): the null backend plays at once, and the real ones
  are retried every 2 s, quietly. Without a device at startup the null backend plays for the whole
  run, without retries.
- **Sounds:** samples in the engine's format (mono or stereo), copied when created, or a QOA file; at
  most 256 in memory. A destroyed sound's memory is freed, and its place with it, once the audio
  thread no longer reads it.
- **WAV files** (`rb_sound_load`): PCM at 8, 16, 24 or 32 bits or 32-bit float, mono or
  stereo, 8 to 384 kHz, in the classic or the extensible header. Compressed formats, 64-bit float
  and more than 2 channels are refused, logged. Chunks are walked whatever their order; a wrong
  RIFF size is ignored, a data chunk longer than the file cut to whole frames (a warning). In memory
  they are 23 MB a minute of stereo.
- **QOA files** ([qoaformat.org](https://qoaformat.org)): 48 kHz, mono or stereo, kept in memory as
  they are, 2.3 MB a minute of stereo, and decoded by each voice as it plays; a loop has no gap. A
  little is lost, least in long and soft sounds: for music and backgrounds, while effects stay WAV.
  `reborn-qoa` makes them and tells how far each is from the original.
- **Rates** other than 48 kHz are converted at load by a windowed sinc (32 zero crossings a side,
  Blackman window, cutoff at 0.95 of the lower Nyquist limit): 3 to 6 ms a second of mono sound
  from 44.1 kHz in a release build, about 12 ms from 96 kHz stereo, three times more in debug.
- **Voices:** 32. A voice starts at once at its volume, a loop starts over until stopped. With all 32
  playing, a new voice takes the place of the stopped one nearest its end, else of the oldest that
  does not loop (cut: a click); if every voice loops, it is dropped. Both counted.
- **Groups:** 8, numbers whose meaning is the game's (music, effects). A voice is in one, 0 when
  nothing is said, and follows its volume.
- **Volumes** in dB: 0 as recorded, -6 about half, -80 and below silent, at most +12; NaN is
  silent. Three are multiplied: the voice's, its group's, the master's. The player's slider is the
  group's, a fade the voice's, so neither undoes the other. The sum is clamped to -1..1, and the
  clamped samples counted (`clipped`): a loud mix distorts.
- **Fades:** a voice's volume, a group's and a stop take a time in seconds, up to an hour; 0 is 5 ms,
  the shortest that does not click. A new volume starts from where the last one has got to. A voice
  brought to silence still plays: a stop ends it.
- **Requests never wait:** plays, stops, volumes and releases are queued (256) and take effect from
  the audio thread's next block. A full queue (more than 256 within a block, or the audio thread
  stalled) drops plays, stops and voices' volumes, counted and logged; groups' volumes and releases
  are sent again the next frame.
- **Capture** (`audio.capture [path] [seconds]`, for agents): the last 5 s played (at most 10)
  saved as a WAV of 32-bit float, 48 kHz, stereo: the mixer's numbers exactly. The command waits a
  block or two for the audio thread's copy; fewer frames come back when audio has not run that
  long. The steps of `step N` run at once while sound plays in real time, so their sounds start
  together: to check sound, let the game run.
- **Not yet:** pan, pitch, a limiter; groups inside a group, or paused as a whole; music read from the
  disk while it plays; choosing a device, following a new default device (headphones plugged in),
  recording; ALSA or PipeWire backends.

## Design
```mermaid
flowchart LR
    Game -- "tone, stall, master (atomics)" --> Audio[rb_audio]
    Game -- "create, destroy sounds" --> Sounds[audio_sounds.c]
    Sounds -- "play, stop, volumes, release (SPSC ring)" --> Thread
    Thread -- "releases answered (SPSC ring)" --> Sounds
    Thread -- "chunk" --> Mixer[mixer: tone + voices, master, clamp]
    Audio -- "starts" --> Thread[audio thread]
    Thread -- "wait, write" --> Backend{{backend table}}
    Backend --> WASAPI
    Backend --> Pulse[PulseAudio]
    Backend --> Null[null]
    Thread -- "counters (atomics), device events (SPSC ring)" --> Audio
    Thread -- "every block written" --> Ring[capture ring, 10 s]
```
- **The loop** (`audio.c`), the same for every backend: `wait` until the device has room, take the
  game's requests, compute that many frames in chunks of 1024, `write` them, note the time. A
  failed `wait` or `write` means the device is lost.
- **Two halves, one per thread:** `audio.c` runs the audio thread; `audio_sounds.c` is the main
  thread's side (sounds, voice numbers, the master). `audio_state.h` holds what they share, each
  field marked with the thread that writes it.
- **The mixer** (`audio_mixer.c`): pure, frames in and frames out. The tone writes the chunk, the
  voices are added, then the master and the clamp. Voices belong to the audio thread only; a play
  carries what to read (samples, or a QOA file), so the mixer never reads the sounds' table. A fade is
  the distance left from its target, not a value a step is added to: over minutes no rounding adds up.
- **QOA** (`qoa_read.c`, `qoa_write.c`): a file is checked whole at load, on the main thread, so the
  audio thread decodes without checks, memory or locks, a slice of 20 samples at a time: 0.2% of a
  core for each voice. The reader is fuzzed ([unit-testing.md](unit-testing.md)).
- **Sounds' lifetime:** a destroy marks the sound and queues a release; the audio thread fades its
  voices, answers when none reads the samples, and the main thread frees them at the next
  `rb_audio_update`. Voice numbers come from a counter on the main thread, so a play returns at
  once and a stop for a voice that has ended finds nothing.
- **Backends** (`audio_backend.h`): a name, the size of their state and four functions (`open`,
  `wait`, `write`, `close`), all called on the audio thread. Their state lives in a block the main
  thread allocates at startup, as large as the largest backend's: allocators belong to the main
  thread. A new backend is a file and a line in its platform's list
  (`audio_backends_win32.c`, `audio_backends_linux.c`).
- **Between threads:** the tone, a stall and the master are atomics; plays, stops, volumes and
  releases an SPSC ring taken once per block; the audio thread's counters and each voice's position are
  atomics; which device opened, or was lost, and the releases answered cross on SPSC rings that
  `rb_audio_update` drains once a frame (the app does it).
- **Null backend** (`null/null_audio.c`): a device simulated on the clock, playing 48 000 frames a
  second from a buffer of the latency asked for, skipping what it missed after a stall.
- **PulseAudio** (`pulse/pulse_audio.c`): the asynchronous API of `libpulse`, its main loop run by
  the audio thread while it waits, so every wait has a limit and the shutdown does not hang on a
  server that no longer answers (ADR 0067). The one exception: where the system lets clients start
  the server, the library blocks until it has. `open` ends when the server has played some of the
  first silence; on a retry, a device that does not is a failure.
- **Loading** (`audio_load.c`): the file read whole (`rb_file_read`); a WAV is parsed and decoded to
  floats (`wav.c`), then converted to 48 kHz (`resample.c`) into the block the new sound adopts,
  without a copy after the conversion. The decoder and the resampler are pure, tested on bytes built in
  memory (`tests/support/wav_bytes.c`).
- **Capture** (`audio_capture.c`): after each write the audio thread copies the block into a ring of
  the last 10 s (3.8 MB, allocated at startup). A capture is a request on the command ring,
  numbered: the audio thread copies the last frames into a buffer `rb_audio` owns (allocated at the
  first capture, freed at shutdown) and publishes the number with release ordering; the main thread
  waits for it, at most 2 s. A request given up on is still answered, in order, into the same
  buffer, so it is never freed under the audio thread. The file is written by `wav.c` (`fmt ` of 18
  bytes and `fact`, as non-PCM formats ask) and `rb_file_write`. Internal (`audio_internal.h`): the
  command is its only user.
- **Polyphase resampling:** an output frame's weights depend only on where it falls between two
  input frames, its phase: one of `out_rate / gcd(in_rate, out_rate)` (160 from 44.1 kHz, one from
  96), whose weights are computed once. Rates with more than 4 096 phases compute them frame by
  frame, much slower.

## History
| Version | What it brought |
|---|---|
| v0.3.0 | The device and its backends, the mixer, WAV files, the capture, the `audio.*` commands |
| v0.4.0 | `rb_sound_`, `rb_voice_` names; a PulseAudio server that stops playing is a lost device |
| v0.5.0 | Music in QOA files and `reborn-qoa`; groups of voices; volumes that fade, a playing voice's too; `rb_voice_stop` takes a time |
