# 0100 — Music in QOA, decoded while it plays

- **Status:** Accepted
- **Date:** 2026-12-31

## Context
Seedling's music is minutes long, and today ([ADR 0036](0036-audio.md)) a sound is a WAV file, in
memory as 32-bit floats: two minutes of stereo are 23 MB on disk and 46 in memory, and a game has more
than one track. The repository and the packages carry them too.

A compressed format keeps less than there was: what the ear would not miss. The smaller the file, the
more work to read it.

## Options
**A. The format**
1. WAV, as today: nothing to write; the sizes above.
2. OGG Vorbis or Opus: a tenth of the WAV or less. Thousands of lines: in practice a library, the
   first of the engine's sounds.
3. QOA (qoaformat.org): a fifth of the WAV, 3.2 bits a sample. The next sample is guessed from the last
   four, and the error of the guess kept in 3 bits: a page of code, ours. Few editors write it.
4. ADPCM: a quarter, as simple, and heard more.

**B. When it is decoded** (with A3)
1. All at load: the mixer does not change, the 46 MB stay.
2. While it plays, by the voice, 20 frames at a time: the file as it is in memory.
3. While it plays, from the disk: a few KB in memory; a thread that reads ahead, and what to do when
   the disk is late.

**C. Files at another rate than the engine's 48 kHz** (with B2)
1. Converted while playing: a resampler in the mixer.
2. Refused: the tool that writes the file has already converted it.

**D. Who writes the files**
1. The format's own converter: another program to find and build, and the rate still to convert.
2. A tool of ours, with the engine's WAV reader and resampler.

**E. How a game asks for one**
1. `rb_sound_load`, which looks at what is in the file: a track is a sound like the others.
2. A type of its own, `rb_music`: a second way to play, stop and fade the same thing.

## Decision
**A3, B2, C2, D2, E1.**
```sh
./build/release/bin/reborn-qoa song.wav games/seedling/assets/music/song.qoa
```
```c
rb_sound song = rb_assets_load_sound(assets, RB_STRING("music/song.qoa"), NULL);
rb_voice voice = rb_sound_play(audio, song, &(rb_sound_play_desc){.loop = true});
```
- **Checked whole at load:** each block's header, on the main thread. The rest of the file has no wrong
  values, so the audio thread decodes without a check, memory or a lock.
- **Each voice has its decoder:** the same track can play twice. A loop starts it again, with no gap.
- **The cost:** 0.14 s for a minute of stereo, 0.2% of a core for each voice (release, on the PC it was
  written on).
- **Effects stay WAV:** short, they weigh little, and a sharp sound is where QOA loses most: the
  sandbox's coins are 24 dB above what is lost, its bottle 34. The tool prints it for each file.
- **Refused, in the log:** more than 2 channels, a rate other than 48 kHz, a file cut short, a stream
  that does not say its length.
- **To see it:** `rb_sound_info` has `source_qoa` and `bytes`, the memory it takes; so does
  `audio.sounds`.

## Consequences
- Two minutes of stereo are 4.6 MB, on disk and in memory.
- The files are the format's own: the tool's are the same, byte for byte, as those of its reference
  encoder, on the sounds tried.
- A peak can come back a little higher than it was: a track already at the limit can be clamped.
- The disk (B3) waits for a game whose music does not fit in memory: the decoder already reads forward
  only.
- The fuzzer has a second target, the QOA decoder.
