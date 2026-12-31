# 0099 — Groups of voices, and volumes that take a time

- **Status:** Accepted
- **Date:** 2026-12-31

## Context
Seedling is the first game with music. Who turns the music down still wants to hear the hoe, so the
settings have two sliders; and a song that begins, ends or makes way for a pause must do so softly.

Today ([ADR 0036](0036-audio.md)) a voice has a volume when it starts, never another; a stop takes
5 ms; the only volume that changes is the master's, over everything.

## Options
**A. Who knows what is music and what is an effect**
1. The game alone: it adds the slider's decibels to each play, and corrects the voices that last.
   Nothing new but a voice's volume. The slider and a fade then write the same number, and one undoes
   the other; what plays already does not follow the slider, unless the game keeps a list of it.
2. The engine: two groups, music and effects. It would decide for every game what kinds there are.
3. The engine has groups without a meaning, the game says what each one holds.

**B. What a group is** (with A3)
1. A number, from 0 to 7, all on one level: a field of the play, 0 for who has no groups.
2. A tree, as in Godot or FMOD, steps and swords inside the effects: for hundreds of sounds; an order
   and links to keep, and none of the games to come asks for it.
3. An object the game creates, with a handle: no limit; handles to keep and pass around, for two or
   three groups.

**C. Who makes a fade**
1. The game, a new volume each step: 60 small jumps a second can be heard, and a game that waits
   (minimized, a slow frame) leaves it half way.
2. The mixer, at each sample: the game says where to and in how long.

**D. The way from a volume to another**
1. A straight line in amplitude: it begins and ends at true silence, in exactly the time asked.
2. A straight line in decibels, as the ear hears: even in the middle, but from -80 dB most of the time
   goes where nothing is heard.

**E. A long stop, when all 32 voices are taken**
1. The first voice found stopping gives its place, as before: it may be a song that has just begun to
   fade, cut while still loud.
2. The one nearest to its end.

## Decision
**A3, B1, C2, D1, E2.**
```c
enum { MY_GROUP_EFFECTS, MY_GROUP_MUSIC };

rb_voice song = rb_sound_play(audio, track, &(rb_sound_play_desc){.group = MY_GROUP_MUSIC});
rb_audio_set_group_volume(audio, MY_GROUP_MUSIC, -12.0f, 0.0f);   // the slider
rb_voice_set_volume(audio, song, -10.0f, 0.5f);                   // lowered in half a second
rb_voice_stop(audio, song, 2.0f);                                 // fades out and ends
```
- **Three volumes multiplied:** the voice's, its group's, the master's. The slider is the group's, the
  fade the voice's.
- **The time** is the last parameter everywhere, in seconds, an hour at most; 0 is 5 ms, the shortest
  that does not click. A new volume starts from where the last one has got to.
- **A group with no voice playing** changes at once when the time is 0: a game that reads its settings
  and starts the music begins at the right volume.
- **A voice stopped** takes no other volume, and of two stops the earlier end counts. Destroying its
  sound ends it in 5 ms, as before.
- **A voice brought to silence** plays on: it can come back. A stop ends it.
- **A full queue** loses a voice's volume, as a stop. A group's is sent again, as a release: a slider
  does not move twice by itself.
- **A group out of range** is refused, in the log: nothing plays.
- **To see it without hearing:** `audio.voices` lists what plays, its group and its volume now;
  `audio.state` has the groups' volumes. So do `rb_voice_info` and `rb_audio_stats`.
- **How strong half a slider is** stays the game's.

## Consequences
- `rb_voice_stop` has a parameter more: who called it passes 0.
- Blink and Orbit change nothing: all they play is in group 0.
- A tree can come later, a group told to be inside another, and a group paused as a whole: the calls
  written today stay as they are.
- The test tone is in no group: it checks the device.
