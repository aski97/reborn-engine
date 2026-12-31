# Changelog

Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versioning: [SemVer](https://semver.org/).

## [Unreleased]

## [0.5.0] - 2026-12-31

Seedling, the third game: a garden to grow and a stall to sell at, with art, music and two languages of
its own. For it the engine reads PNG images, draws sprites from sheets, fonts and frames painted by the
game, has an interface used by mouse and keyboard, plays music and writes files without stopping the
game. The first modules, tile maps and localization, are for the games that ask for them. Code written
for v0.4.0 must be adapted: see *Changed* and *Removed*.

### Added
- Build: the `fuzz` preset and `scripts/linux-build -Fuzz <seconds>` (`--fuzz`): the PNG and QOA
  decoders run in the Linux container on files changed at random, with libFuzzer (ADR 0069, 0100).
- Build: modules, optional libraries on the engine in `modules/<name>/`, which a game asks for in
  CMake; the engine includes none, as the sources' rules check. The first is `Reborn::Tilemap`
  (ADR 0075).
- Tests: the engine's names in documents and comments, and the files, links and commands in
  documents, are checked against the code: `tests/source/check_doc_names.sh`, on Linux and at the
  end of an agent's turn.
- Tests: a replay session can have files of its own in `tests/replay/assets/`, played in place of
  the game's: Seedling's has its numbers, so tuning the game asks for no new reference. Those in
  `tests/replay/saves/` are in the player's folder from the start.
- Core: `rb_system_get_language` (`<reborn/core/system.h>`), the languages the user of the computer
  reads, from the one preferred: `it-IT`, then the others (ADR 0093).
- Log: every line of the file has the `frame` and the `step` it was written in, the numbers of the
  commands' replies; `rb_log_record` has them too (ADR 0076).
- Log: `previous_files` of `rb_log_config`, how many earlier files are kept: `blink.log.jsonl` is the
  last run's, `blink.log.1.jsonl` the one before (ADR 0076).
- Platform: a window has its program's icon with no code: on Windows the executable's, on Linux
  `icon.png` in the assets (ADR 0070).
- Platform: `rb_window_set_fullscreen`, a window that covers its monitor without borders and goes back
  to what it was; `rb_window_is_fullscreen` tells which it is now. The monitor keeps its resolution
  (ADR 0086).
- Memory: `RB_MEMORY_TAG_MODULE`, what the modules allocate.
- Files: `background` of `rb_file_write_desc`, for `rb_json_write_file` too: a thread of the engine's
  writes the file, and the game does not wait for the disk, at times over 100 ms. True then means
  accepted: what the disk refuses later is in the log. The run ends once every file is written
  (ADR 0077).
- Files: `rb_file_get_write_state`, how the last write of a file went: done, waiting or failed. A game
  can tell the player of a save the disk refused in the background (ADR 0094).
- App: `rb_app_get_assets`, the game's assets (`<reborn/asset/assets.h>`): `rb_assets_load_texture`
  and `rb_assets_load_sound` load a file once, whoever asks for it, and keep it until the end of the
  run; `rb_assets_get_infos` tells what is loaded (ADR 0074).
- App: `rb_app_frame_stats` has `draws` and `batches`, the shapes of the last frame and the draw calls
  they took; in the `stats` command and the sandbox's overlay too (ADR 0072).
- Math: `rb_rect_overlaps`, whether two rectangles share a part.
- Math: `rb_damp` and `rb_vec2_damp`, a value that runs after another, the same at any frame rate
  (ADR 0078).
- Renderer: validation also checks the barriers, the order between what the GPU writes and what it
  reads: one that is missing is an error in debug builds and in the tests. It costs some time there
  (the sandbox's first view from 2.7 to 4.4 ms a frame), nothing in release.
- Renderer: a sprite is placed by its center with `centered`, and mirrored with `flip_x` and `flip_y`
  (ADR 0071).
- Renderer: `slice` of a sprite, an image cut in nine: a painted frame on a panel of any size, its
  corners in shape, its sides and middle stretched; `slice_scale` is how large its pixels are
  (ADR 0084).
- Renderer: `rb_renderer_set_clip`, draws cut to a rectangle: what is larger than the room it has, as
  the rows of a list that scrolls (ADR 0089).
- Renderer: `rb_sprite_sheet_cell_region` (`<reborn/renderer/sprite_sheet.h>`), where a cell of a sheet
  is in its texture; `rb_animation_cell_at` (`<reborn/renderer/animation.h>`), which cell an animation
  shows at a time, kept by the game (ADR 0071).
- Renderer: `rb_texture_get_size`, a texture's size in pixels.
- Renderer: `rb_renderer_info` has the textures alive and the buffers, how many and their bytes on the
  GPU; in `renderer.info` and the sandbox's overlay too (ADR 0073).
- Image: `rb_image_load`, an image from a PNG file: palettes, grays and RGB, with alpha or without, at
  up to 8 bits per channel, not interlaced. What is damaged or not read is refused, with the reason
  in the log (ADR 0069).
- Camera: `rb_camera2d_shown_rect`, the world a camera shows, without the bars: what lies outside it
  need not be drawn (ADR 0075).
- Camera: `rb_camera2d_keep_inside`, a camera that stops at the edges of the world (ADR 0078).
- Text: fonts drawn by the game, `rb_assets_load_font`: a PNG file with the characters in a grid of 16
  columns: ASCII, or those listed in `characters`, letters with accents too (`RB_FONT_ASCII "àèéìòù"`,
  ADR 0092). Each is as wide as what is drawn of it, its color is the text's (ADR 0087).
- Text: `rb_text_fit`, the part of a text that fits in a width, never cut inside a character
  (ADR 0079).
- Text: `rb_text_wrap`, a text whose lines end where its box does, between two words. A word wider
  than the box goes on in the next line, sticks out or is cut with "...", as asked (ADR 0088).
- UI: `rb_ui_anchor` has every corner and side of the window. `rb_ui_layout_cut` takes a strip off a
  rectangle and leaves the rest: rows, columns and grids, in units (ADR 0079).
- UI: check boxes and sliders, added with `rb_ui_list_add_check_box` and `rb_ui_list_add_slider`
  (ADR 0081); `rb_ui_widget` has a `kind`. A check box is pressed as a button is; a slider has
  limits, a step and a thumb, and `rb_ui_response` gives its new `value` when it changes.
  `rb_ui_slider_thumb` is where to draw the thumb (ADR 0080).
- UI: the keyboard, for the screens that ask with `keys` of `rb_ui_list`: the arrows (WASD too, if
  wanted) move the focus to the nearest widget that way and a slider by its step, Enter and Space
  press. The focus is of the mouse or of the keys, whichever was used last (ADR 0082).
- UI: `rb_ui_set_focus`, a screen that opens on a widget of the game's choice, as a menu on what was
  chosen last (ADR 0083).
- UI: panels that scroll, the way their contents are larger, by the wheel, by their bars and by the
  arrows, which bring in view the widget they go to. The widgets added between
  `rb_ui_list_scroll_begin` and `rb_ui_list_scroll_end` are inside; the game keeps how far each panel
  is (`scroll` of `rb_ui_response`), draws the bars where `rb_ui_scroll_bar` says and cuts the rest to
  the panel's `view` (ADR 0090).
- Audio: `group` of `rb_sound_play_desc` and `rb_audio_set_group_volume`, the volume of what a game
  says goes together, its music or its effects, over what plays already too: eight groups, by number
  (ADR 0099).
- Audio: `rb_voice_set_volume`, a voice brought to another volume in the time asked: a fade that the
  frame rate does not touch. `rb_voice_info` has a voice's `group` and its `volume_db` now (ADR 0099).
- Audio: `rb_sound_load` reads QOA files too, for music: a fifth of 16-bit samples, on disk and in
  memory, decoded while they play. `rb_sound_info` has `source_qoa` and `bytes`, the memory a sound
  takes; so does `audio.sounds` (ADR 0100).
- Commands: `audio.voices`, the sounds playing: which, how far, their group, their volume now.
  `audio.state` has the groups' volumes, `group_volumes_db`.
- Commands: `window.fullscreen [on|off]`, whether the main window is fullscreen, and its size.
- Commands: `window.size [<width> <height>]`, the main window's size in pixels, to see a game in a
  small window or in a narrow one (ADR 0096).
- Commands: `wait <steps>` from a connection too, 1800 at most: it replies when it is over, so a key can
  be held for a time while the game goes on (ADR 0097).
- Commands: `assets.list`, the game's files loaded, fonts too: path, kind, filter of an image, bytes,
  times asked for.
- Tools: `reborn-qoa <in.wav> <out.qoa>` makes a game's music files, at the engine's rate from a WAV of
  any other (ADR 0100).
- Docs: an API reference made from the public headers with Doxygen (`scripts/api-docs.sh`), published
  by the CI at each push to `main` (ADR 0095).
- Docs: making a game from nothing (`games/making-a-game.md`): in what order, how each step is tried,
  which public header has what.
- Localization: a game's texts in several languages (`<reborn/localization/localization.h>`, a module,
  `Reborn::Localization`), a JSON file for each, English and Italian so far. `rb_localization_get`
  gives a text by its key, `rb_localization_format` puts its values in by name, chooses the plural by
  the number called `count` and writes decimals as the language does. The language changes at once; a
  text it lacks comes from the first one listed, and is logged once. `rb_localization_check` compares
  the languages, for a game's tests (ADR 0091).
- Tilemap: maps made with Tiled, read from its JSON (`<reborn/tilemap/tilemap.h>`, a module):
  `rb_tilemap_load` takes the images of its tilesets from the asset manager; layers found by name,
  cells with their flips, objects that are rectangles or points with their names and classes;
  `rb_tilemap_draw_layer` draws only the cells whose tile reaches into an area, the animated tiles
  at the time the game gives. What is not read yet (groups, other encodings, infinite maps,
  properties...) refuses the map, with the reason in the log, and so does an image too small for its
  tiles (ADR 0075).
- Blink, Orbit: a settings page, from the title and from the pause: the volume, how much the camera
  shakes, vsync, fullscreen (F11 anywhere). They change at once, by the mouse or the arrows, with a
  sound to hear the volume by, and stay in `settings.json` beside the save (ADR 0085). `blink.state`
  and `orbit.state` have them under `settings`.
- Seedling: the third game (ADR seedling-0001): a farmer walks a garden, a map in Tiled's
  format, with the arrows or WASD, stopped by what is solid and followed by the camera,
  and works the cell in front, outlined, or the well, the stall or the shop that a side of it
  touches. A short press only turns, to choose another cell from there; a corner in the way is
  walked round. Space does what the cell asks for (hoe, water, gather, fill the can at the well); a
  corner of the window says it first. Hoed soil takes any seed: a menu beside the cell asks which
  one, and Space plants it from then on; Enter does as Space, but asks again when there are several.
  Every job takes its time, done at the end and left at no cost by pressing a direction: the farmer
  swings the tool, pours the can or bends over the cell, what is hit shakes, and the long jobs have
  a bar on the cell. Space held does the same work at the next cells; pressed where there is
  nothing to do, the first work it comes to. Plants grow while watered, then thirst, when a drop asks
  for water, and die: those that are well sway in the wind, the others stand still. Wild seeds appear
  in the meadow. Beside the farmer's land three lots, one with a pond, its water moving, closed by a
  fence, their price on a sign: bought from a menu there, the fence goes, and the next costs more.
- Seedling: obstacles on the land and in the lots, cleared one at a time: weeds by hand, trees and
  stones with an axe and a pickaxe, large trunks and boulders with better ones, brambles with a
  scythe. When a tool, water, seeds or money are missing the cell's outline is orange, the corner of
  the window says what is needed, and Space shows it in a bubble beside the cell. Where nothing can
  be done (land that is not the farmer's, the well with a full can, a plant still wet) Space says
  why, in the bubble and in the corner.
- Seedling: the stall sells the harvest, two or three pieces from each plant. Its page, where time
  stands still, puts on the shelves what the farmer carries, a piece at a time or all that fits, and
  opens it; it closes with the last piece sold or taken back, or when the player says so, never with
  the key that has just filled it. While it is open customers of four looks come along the path out
  of the wood, each for some pieces of one kind of plant, asked for from its first harvest and more
  often as more is gathered, more pieces at a larger stall, shown in a bubble while they look for
  them. They pay, what they pay in the bubble and for a moment under the farmer's money too, and
  carry it away; or go without when there is none. What is on the shelves is seen while the stall is
  open; closed, its awning is rolled up and boards cover it, and the few who pass say that they will
  come another time. A bubble is under the customer where the window's top has no room for it. They
  are in `seedling.state` too, with the money, the shelves and whether the stall is open;
  `seedling.harvest` gives pieces to sell. A new garden has carrot seeds only.
- Seedling: a shop beside the stall, its wares in three tabs (seeds, tools, garden), changed with the
  mouse, the arrows or Q and E. It sells seeds, by one and by five, the tulip's and the pumpkin's once
  they are unlocked; two larger stalls, with more shelves and more customers; sprinklers and wells;
  two better cans, which hold more and water three and five plants side by side; the axe, the pickaxe
  and the scythe, and better ones, faster too. Its page says what each does, and how many coins are
  missing for it.
- Seedling: sprinklers and wells, built in hoed soil from the menu and taken back for nothing. A
  sprinkler waters the eight cells around it by itself, with a well or the pond within six cells; the
  menu frames what it would water, and one without water shows a drop. A well built fills the can too.
- Seedling: signs over the stall and the shop, one that says whether the stall is open, a board with
  what is sold and two posts along the path that point to the shop.
- Seedling: always on screen, the money and the water at the top left, the seeds, what is to be built
  and the harvest at the bottom: only what the farmer has, and the seeds Space plants, highlighted.
  The menu lists only the seeds and the buildings there are.
- Seedling: art of its own, warm and outlined in each thing's own color. The farmer, the trees and the
  buildings are taller than a cell: who is behind is covered, who is in front covers. What can be
  worked, the farmer's land and the lots, is dry grass, unlike the flowered meadow. The interface has
  letters of its own, thick and rounded, each as wide as it is drawn, and is painted too: the menu, the
  corner of the window and the bubble are paper, what is chosen is orange. The sources of it all are
  text and code in `games/seedling/art/`, the map too: `build.py` there writes the images, the icon,
  the map and the pictures' names for the code.
- Seedling: its numbers are in `assets/tuning.json`, changed without compiling (a build only copies
  the file); a mistake there stops the start, with the reason in the log. They are tuned with a whole
  game played in a test: a person takes about an hour and a half to buy everything.
  `tuning.schema.json` describes them to a text editor.
- Seedling: in English and in Italian: it starts in the system's language, and another is chosen on
  the settings page, or for one run by the command `seedling.language [en|it]`. Its texts are in
  `assets/texts/`, a file for each language, and the tests check that none is missing and that each
  fits its place. The commands, the names in their replies, the log and the signs painted in the
  garden stay in English.
- Seedling: the garden is saved in `save_1.json`, by itself: each minute of play, when the pause
  opens and on leaving; a sign in a corner says when it was, and the pause in words. A plant is as
  far as it was even when a new version changes the numbers. If the file cannot be read the game
  goes on with the one of the run before, `save_1.backup.json`, and says so; the one not read is
  kept as `save_1.unread.json`.
- Seedling: three gardens, each in a slot with its own files: a page from the title shows their coins
  and lots, plays one, begins another where there is none, or in the place of one, asked twice. The title
  goes on with the one played last.
- Seedling: a title screen over the player's own garden: the name grows from the soil letter after
  letter, the camera goes slowly around, people pass on the road, butterflies fly, clouds cast their
  shadow. It continues the garden, or begins the first.
- Seedling: a new garden begins with a short scene: a stall shut for years, that people still slow down
  for, and the farmer who gives it back its colors. It waits while the window is left, Space or Esc
  skips it, and the pause has its words.
  `seedling.scene <seed>` plays it.
- Seedling: hints, the farmer talking to itself at the top of the window: the keys at the beginning,
  what to do with the first plant, the first harvest, the first coins, a second kind of seeds, and
  where to find what is missing, the first two times for each thing. Each leaves when it is done or
  after some seconds; the save remembers those told. `seedling.state` has the one on screen.
- Seedling: a pause, with Esc or when the window is minimized or loses the focus; for the focus it can
  be turned off in the settings.
- Seedling: a garden the disk refuses to save is told to the player, until a save succeeds: it is tried
  again every ten seconds, and "save and leave" asks before leaving without one.
- Seedling: sounds for what is done in the garden, at the stall, in the shop and in the menus; two tracks
  of music that take turns, with a minute of quiet between them, over birds in the background. The
  music is lower in the pause, and all fades to silence when the window is left, unless the garden
  goes on. The volume of the music and that of the other sounds are on the settings page, `music` and
  `effects` in `settings.json`.
- Seedling: settings, from the title and the pause: the language, the full screen, F11
  anywhere too, and whether the window left pauses the game.
- Seedling: commands `seedling.state`, `seedling.garden` (the cells worked, with wild seeds or an
  obstacle, in an area if asked), `seedling.restart <seed>`, `seedling.give <plant> <count>`,
  `seedling.tool <can|axe|pickaxe|scythe> <level>` (0: none), `seedling.building <sprinkler|well>
  <count>`, `seedling.money <coins>`, `seedling.save` and `seedling.load [1|2|3]`, `seedling.retune` (the
  numbers read again, the garden left as it is).
- Sandbox: the text hall (2.1) shows a font from an image too: a line with accents, and its atlas.
- Sandbox: the quads hall draws two pieces of a sheet from a PNG file; T changes its filter too.
- Sandbox: a hall for sprite sheets (1.5): a sheet with the cells showing framed, a farmer who walks
  there and back, the flips, a sprite placed by its corner and one by its center.
- Sandbox: a hall for tile maps (1.6): Seedling's first garden whole, with its objects and the frame
  of what a camera beside it shows; that camera draws only the cells it sees, and says how many. C
  draws every cell, the picture the same. A row of the map shows Tiled's eight flips, a pond its
  animated tiles, which stop when the game is paused. The camera runs after a farmer who walks the
  paths, and stops at the map's edges: F puts it on the farmer at once, B lets it past the edges.
- Sandbox: a hall for an image cut in nine (1.7): a painted frame and its cuts, then a panel that
  changes size, stretched whole and cut in nine; C shows the cuts there too. Below, three scales, the
  image flipped, a panel that turns, one smaller than its corners.
- Sandbox: a hall for sliders and check boxes (2.3): a ring of dots whose size, number and hue change
  while a slider is dragged; one takes any value, one whole numbers, one is a bar without a thumb.
  PAINTED turns Reborn's own look off, for plain shapes. Enter gives the arrows to the widgets, Esc
  back to the gallery.
- Sandbox: a hall for text in a box (2.4): a paragraph, aligned to the left and centered, in two
  boxes that get narrower and wider; B changes what becomes of a word too long.
- Sandbox: a hall for panels that scroll (2.5): eight rows in room for five, and large shapes seen a
  part at a time, both ways; C takes the clip off, and what the panels hide comes out.
- Sandbox: a hall for texts in several languages (2.6): the same five in English and in Italian, as
  their files have them and with their values. N changes the number, and with it the plural; one is not
  translated, on purpose. At the bottom, the languages the system says its user reads.
- Sandbox: Reborn's own look for an interface, panels and widgets from a painted sheet, made for the
  engine's tools to come: in the halls 2.2 and 2.3 and in the overlay.
- Sandbox: F11 makes the window fullscreen, in any hall; the frame timing hall (5.1) shows which it is
  and its size.
- Sandbox: a hall for the assets (5.3): the files loaded, their memory, how many times each was
  asked for; R asks for the images and the sounds again.

### Changed
- Project: a game's ADRs are in its folder, `games/<name>/adr/`, numbered on their own with
  its name in front (ADR blink-0002) and listed in the same index.
- Build: `reborn_add_game` wants a game's PNG icon in `assets/icon.png`, no longer in
  `icon/<name>.png`; the Linux packages have it there too.
- Build: `scripts/setup.ps1` stops before installing anything when Windows 11's Smart App Control is
  on, which would block the linker and the programs built; when the final check fails, it points to
  Clang's error instead of always blaming the Windows SDK.
- Commands: `screen.capture` from a connection no longer stops the game while the file is written: it
  replies once it is there. At 1600x900 one frame is lost, no longer five (ADR 0098).
- JSON: numbers with decimals are written faster, the text the same but for the tiniest, below
  1.2e-38: a file full of them takes about 60% of the time.
- App: a game's log is no longer overwritten at each start: those of the 5 runs before are kept, a
  crash's among them. Two copies of a game at once have a file each (ADR 0076).
- Renderer: shapes that follow one another, of the same kind, with the same texture and in the same
  space, are one draw call. The games change nothing; the sandbox's overview, 6000 shapes, went from
  3.6 to 2.0 ms of rendering a frame (ADR 0072).
- Renderer: textures have premultiplied alpha on the GPU: with the linear filter the edges of a sprite
  no longer darken with the color of its transparent pixels. Images and `rb_color` keep straight
  alpha. A translucent color brighter than white (`rb_color_linear` above 1) is brighter than before
  (ADR 0069).
- UI: `rb_ui_list_add_button` in place of `rb_ui_list_add`: a button's rectangle, name and action are
  parameters, its `label` and `disabled` are set on the widget returned (ADR 0081).
- UI: `RB_UI_STATE_HOVERED` is `RB_UI_STATE_FOCUSED`, from the mouse or from the keys.
  `rb_ui_list_reply` takes the `rb_ui` too and says which widget is `focused` (ADR 0082).
- Audio: `rb_voice_stop` takes the seconds the voice fades out in; 0 is as before, 5 ms. With every
  voice taken, a new one has the place of the stopped one nearest to its end (ADR 0099).
- Blink, Orbit: the title, its pages and the pause are used with the arrows, Enter and Space too, the
  first button ready until the mouse moves.
- Blink: on the title Space presses the button with the focus, the one under the mouse too; with none
  it starts a game from the menu, no longer from the pages.
- Blink, Orbit: the sounds come from the asset manager; nothing else changes.
- Blink: the title's logo is higher and its buttons closer, to fit one more.
- Orbit: the buttons are less tall, wider and closer, to fit one more in the ring.
- Orbit: with no button in focus, Space and Enter start a game from the menu, no longer from the
  title's pages.
- Blink, Orbit: a save no longer stops the last effects: it is written in the background (ADR 0077).
- Sandbox: the overview shows the contents of every hall, no longer only their names.
- Sandbox: the interface hall (2.2) shows the nine anchors and a panel cut into rows, columns and a
  grid; all of it finds its place again when SIZE changes the small window. LOOK goes through three
  looks, Reborn's own first. Enter gives the arrows to the widgets, from the one pressed last, Esc
  back to the gallery.
- Sandbox: in the sounds hall (4.1) the hum fades in and out, seen on its voice, as high as its
  volume; the hum and the other sounds are two groups, each with its volume and its keys. A WAV file
  is there as QOA too, and each file has its size in memory beside it.

### Removed
- Platform: `icons` and `icon_count` of `rb_window_desc`, `RB_WINDOW_ICON_SIDE_MAX` and
  `RB_WINDOW_MAX_ICONS` (ADR 0070). A program that set them gives its icon as files.

### Fixed
- Renderer: a sprite never shows the pixels beside its region (`source`): a line of them could appear
  on one mirrored or turned by quarters, and the linear filter blended them in along the edges. The
  images of a sheet need no margin (ADR 0071).
- UI: `rb_ui_layout_rect` places what is in the middle on a whole pixel. With an odd size, as at
  1600x900, it was between two, and the edges of images and letters lost their shape.
- Sandbox: the names of the GPU and of the audio device are cut to the room they have, never inside a
  character.

## [0.4.0] - 2026-12-20

The engine on solid ground before the next game: one set of names and one layout, texts that carry
their length, every push built and tested on Windows and Linux, and the games' recorded sessions
played again to catch what breaks. Code written for v0.3.3 must be adapted: see *Changed* and
*Removed*.

### Added
- Project: every C file and shader opens with its copyright and license, in the two SPDX lines tools
  read (ADR 0056).
- Project: for Claude Code (`.claude/`), hooks that format a C file it writes and check the sources'
  rules when its turn ends, and the rules of C code loaded only with C files.
- Build: continuous integration on GitHub Actions (ADR 0054): each push to `main` and each pull
  request builds and tests `debug`, `release` and `debug-asan` on Windows and Linux, and builds the
  games' packages; a tag `v*` drafts a GitHub release with them and the changelog's section
  (`scripts/release-notes.sh`).
- Build: `scripts/linux-package.sh`, the Linux packages from a Linux or macOS host.
- Tests: the tests that open a window run on Linux too, in the build container, under Xvfb with
  lavapipe (ADR 0054); the app's runs and the fonts' need no Vulkan (ADR 0065).
- Tests: Blink, Orbit and the sandbox play a recorded session again in the Linux container, and
  every state, the save and the images must be those of the reference (ADR 0055).
- Tests: the versions of Clang and of the Vulkan SDK, written in the CI, in `setup.sh` and in the
  packages' image, are checked to agree.
- Tests: rules of the sources that Clang does not see are checked: the SPDX lines, no `#include` of a
  layer above in the engine, a comment on every public function, no ADR cited and no TODO
  (`tests/source/check_source_rules.sh`).
- Tests: `RB_EXPECT_NEAR` takes `f32` values without casts; `RB_EXPECT_VEC2_NEAR` and
  `RB_EXPECT_RECT_NEAR` compare a vector and a rectangle.
- App: `rb_app_get_window_pixels`, the main window's size in pixels, which the games and the sandbox
  worked out each by themselves.
- Core: `rb_string` (`<reborn/core/string.h>`), a text as its address and its length: a part of one
  is a string too, at no cost. `rb_string_format` composes as `printf` does in an arena, such as the
  frame's, as long as the text needs to be; `rb_string_parse_u64` reads a whole number (ADR 0068).
- Files: `rb_file_data_get_text`, what was read as a text.
- Math: `rb_rect_center`, the point in the middle of a rectangle.
- Math: `rb_angle_lerp`, from one direction to another the shorter way round.
- Renderer: rounded corners and a border on a sprite (`corner_radius`, `border_width`,
  `border_color`), on a texture too, at any angle, with smooth edges and right also when translucent
  (ADR 0063).
- Renderer: a null backend (`rb_renderer_config.backend`, `"null"`), which draws nothing and keeps
  the pace of a 60 Hz monitor, for tests and tools on machines without Vulkan; `renderer.info` says
  which backend runs (ADR 0065).
- UI: `RB_UI_STATE_HELD`, a widget with the mouse's button down on it, which Blink, Orbit and the
  sandbox draw their own way (ADR 0062).
- Commands: `rb_command_reply_get_json`, the JSON writer of a command's reply: arrays and nulls too
  (ADR 0064).
- Docs: the architecture in three figures (`docs/architecture.md`): the engine between the game and
  the system, its layers, a frame on the threads that work on it, animated.
- Sandbox: the corners and borders hall.
- Sandbox: `sandbox.seed <n>`, the random hall's numbers from a seed.
- Sandbox: `sandbox.state` counts the sounds clicks played in the sounds hall (`sound_plays`).

### Changed
- Project: the public headers are in their subsystems' folders, the same as the sources' and the
  tests': `<reborn/core/log.h>`, `<reborn/platform/input.h>`, `<reborn/renderer/camera2d.h>`... What
  the rest is written with (math, memory, containers, files, JSON, the system's services) is under
  `core/`, which uses nothing above it (ADR 0058, 0059).
- Project: the names follow one set of rules (ADR 0057), so they can be guessed; games must follow:
  - A function begins with the type it acts on: `rb_sound_play`, `rb_voice_stop`,
    `rb_texture_create`, `rb_ui_list_add`, no longer `rb_audio_play_sound`,
    `rb_renderer_create_texture`...
  - `get_` reads an object's state: `rb_app_get_window`, `rb_thread_get_name`, `rb_json_get_u32`,
    `rb_ui_get_state`. `rb_json_get`, a member by its key, is `rb_json_find`.
  - `init` and `deinit` for a struct of the caller's: `rb_arena_init`, `rb_hash_map_deinit`.
    `rb_rng_create` is `rb_rng_make`.
  - `rb_platform_state` is `rb_platform`; `rb_audio_voice_info` is `rb_voice_info`.
  - An enum's values begin with its type's name: `RB_TEXT_ALIGN_LEFT`, `RB_UI_ANCHOR_CENTER`,
    `RB_UI_STATE_HOVERED`.
  - Limits: `MAX_` before what is counted, `_MAX` after a measure: `RB_PLATFORM_MAX_WINDOWS`,
    `RB_JSON_DEPTH_MAX`.
  - Not to be guessed from the rules: `rb_ui_event` is `rb_ui_handle_event`, `rb_ui_rect`
    `rb_ui_layout_rect`, `rb_json_write_str` `rb_json_write_string`, `rb_app_real_input`
    `rb_app_is_real_input_enabled`.
- Core: every text the engine takes, returns or keeps in a public struct is an `rb_string`, no longer
  a `const char *`: what is drawn, labels, names, paths, JSON keys and values (ADR 0068). Games must
  follow:
  - A literal is written `RB_STRING("PLAY")`, no text `RB_STRING_NONE`, and a string goes in a
    `printf` format with `RB_STRING_FMT` and `RB_STRING_ARG`. A C string in their place does not
    compile.
  - `rb_hash_cstr` is `rb_hash_string`. `rb_json_parse` takes the text alone,
    `rb_json_writer_get_text` and `rb_file_root_path` return it with its length.
  - A widget's label has no limit of length, composed in the frame arena; `device` of
    `rb_audio_stats` and `name` of `rb_sound_info` are no longer arrays.
  - A file's contents are no longer followed by a zero, and a path that holds one is refused.
- JSON: a text is read and written in about 60% of the time, and `\u0000` is accepted in a string.
- Build: `scripts/linux-build` takes compiler warnings as errors.
- Build: Clang warns about a C file that does not end with a newline (`-Wnewline-eof`), and about a
  documentation comment that does not match its function (`-Wdocumentation`).
- Build: a game is declared by one call, `reborn_add_game`, and its name is written once: the window's
  title (`RB_GAME_NAME`), Windows' version block and Linux's menu take it from there (ADR 0060).
- Platform: startup, shutdown and the window slots are written once, over the Win32 and Xlib backends
  (ADR 0059).
- Platform: a mouse button released because the window lost the focus, not by the player, says so
  (`canceled`, ADR 0062).
- Renderer: the Vulkan backend creates its surface from the window's native handles; the platform
  layer no longer knows Vulkan (ADR 0059).
- Renderer: the public functions are written once, over a table of functions each backend fills
  (ADR 0065).
- Renderer: in debug, a draw in `update` always stops the program on an assertion: with the input read
  late, the default, it passed unnoticed.
- UI: a widget is pressed when the mouse's button comes up over it, no longer when it goes down:
  moving away first takes the press back. In Blink, Orbit and the sandbox's WAV files too
  (ADR 0062).
- Commands: lists in the replies are arrays, no longer objects with numbers for keys, each item with
  its `id`: `targets` of `blink.state`, `balls`, `pickups` and `bumpers` (no `id`, their place) of
  `orbit.state`, `audio.sounds`, `thread.stats` (ADR 0064).
- Docs: every public header states each function's contract in one form, `@param` and `@return`
  for what the signature does not say: NULL, limits, ownership, what a failure leaves (ADR 0056).
- Docs: each document has one reader and one job (`docs/README.md`): the main README says what the
  engine does today, the engine's commands are listed in `docs/features/commands.md`, names, layout
  and comments in `docs/conventions.md`; the games' READMEs have the same sections, with images from
  their replay tests.
- Docs: the feature pages have one form: the example first, then what who uses the feature sees, then
  how it is made. Decisions are left to the ADRs, what is missing to the roadmap. The Vulkan backend
  has a page of its own, `docs/features/vulkan.md`, apart from the renderer's.
- Docs: the feature pages are listed by subject, and their *History* has one row per version.
- Docs: an ADR changed in part by a later one says so in its header, and the index of the ADRs is
  by subject.
- Blink: the outlines of targets and effects end with a soft edge, no longer cut at a whole pixel.
- Sandbox: from 20 halls to 12, in five areas, only what is worth seeing or hearing. Vsync and input
  latency are one hall, so are commands and screen capture, and the mixer and the WAV files, where a
  click on a row plays any sound. The noise is plotted in the random hall.
- Sandbox: a hall's keys work in that hall only, also while paused; its hum and the test tone stop
  when it is left.

### Removed
- Build: `REBORN_SHARED`, the engine as a DLL: nobody used it, and it no longer linked the tests and
  `reborn-cmd`. `RB_API` stays on the public functions (ADR 0066).
- Renderer: `rb_renderer_startup` and `rb_renderer_shutdown` from the public header: only the
  application layer can begin a frame, so a game had no use for them.
- Renderer: `rb_renderer_draw_texture` and `rb_renderer_draw_texture_region`: `rb_renderer_draw_sprite`
  does both (ADR 0062).
- Camera: `rb_camera2d_shake`: how the screen shakes is each game's choice, made with `rb_noise_1d`
  (ADR 0062). Blink and Orbit shake as before.
- Commands: `rb_command_reply_bool`, `_i64`, `_u64`, `_f32`, `_f64`, `_str`, `_begin_object` and
  `_end_object`: the functions of `<reborn/core/json.h>` do it (ADR 0064).
- Sandbox: the files, threads, hash map, saves and JSON halls, which had only text to show; the shake
  in the camera hall, each game's own; the HUD scale on the overlay, which the interface hall shows.

### Fixed
- Build: `scripts/linux-build` with several presets reported success when one did not build and a
  later one passed.
- Build: on Windows `debug-asan` could fail at random: every executable copied the ASan DLL after its
  link, two at once on the same file. It is copied once, when CMake configures.
- Build: on Windows a game's name with an accented letter stopped the build: the resource compiler
  did not read its script as UTF-8.
- Tests: the test presets run eight tests at a time: `jobs: 0` had no limit, about 950 processes at
  once, and slow tests could pass their timeout.
- Tests: the audio capture's test failed now and then: it could look before the whole sound had
  played.
- Platform: a real press of a mouse button that an agent held down did not take it over, as a key's
  does: losing the focus then left it down.
- Files: on Windows a write failed when another program, such as an antivirus, held the file for a
  moment, and a save could be lost. The replace is now tried again for up to 250 ms.
- Core: a command's error, a sound's name and the reason in the error box, when too long, could be
  cut in the middle of a character: the first two made a command's reply invalid JSON.
- App: on Windows a game started with a double click ended without a word when an option was wrong
  or its `configure` failed: the error box says why there too.
- App: `render` could receive an `alpha` of 1 or more: paused before the first step, or in the last
  frame of a run.
- Renderer: when waiting for a texture's upload or a capture failed, out of memory, what the GPU was
  still using was destroyed, which could crash the driver.
- Renderer: a lost surface and the other errors of the window's images are logged by their names, no
  longer as `VK_UNKNOWN_RESULT`.
- Renderer: in debug, destroying a texture in `update` stopped the program on an assertion, as the
  sandbox's P in the capture hall and T in the quads hall did.
- Camera: where the window's size made the bars round to whole pixels, the world was stretched by a
  hair on one axis: `rb_camera2d_fit` with `whole_pixels` was exact on the other only.
- Audio: on Linux a game never ended when the PulseAudio server was alive but no longer played
  (stopped, or its sink suspended). After 2 s it is now a lost device, and the null backend plays
  until it is back (ADR 0067).
- Audio: on PulseAudio underruns were not counted. `audio.state` now also names the sink and tells
  the buffer the server granted.
- Audio: at the shortest latency, 10 ms, the null backend counted an underrun, and logged a warning,
  at every write.
- Commands: the server refused a line of 1023 bytes, the most allowed, when it ended in `\r\n`, and
  lost the line after one too long if the client left at once.
- Commands: a number too small for an `f32` (`1e-50`) was refused as "not a finite number": it is 0,
  the nearest one.
- Tools: on Windows `reborn-cmd` sent accented letters in the system's encoding: `città` reached the
  game as another word.
- Blink: paused, the effects and the shake hold and go on at the resume, as in Orbit: they ran out
  behind the pause.
- Blink: the corners of the buttons' frames were brighter than their sides.
- Orbit: minimizing the window pauses the game, as in Blink, even when the window had no focus.
- Orbit: with the window resized under a still mouse, the arc aimed at where the mouse had been.
- Sandbox: after a resize the capture hall drew the captured picture in the window's new shape.
- Sandbox: WASD moved the camera faster along a diagonal.
- Sandbox: the last `sandbox.clear` ran out of its space.
- Sandbox: in the overview any key flew to the last hall, L for the overlay too.
- Sandbox: the needle of the vectors hall lagged behind the mouse: now it points at it, and a bead on
  the ring runs after it the shorter way.

## [0.3.3] - 2026-12-13

### Added
- Math: `rb_rect_contains`, a point against a rectangle.
- UI (ADR 0052): `reborn/ui.h`, buttons for menus and HUDs. The engine owns the behavior (layout in
  units of whole pixels, the widget under the mouse, the press and the action it stands for,
  disabled ones, the list in a command's reply); each game draws them its own way.
- Orbit, livelier (ADR orbit-0002): stars inside the ring to hit with the ball, worth more the
  sooner; levels of five stars, each with a faster ball, a ring that shrinks faster and a narrower
  arc, bumpers from the third; a combo (x2, x3 on the stars) fed by stars and by bounces on the
  arc's middle; power-ups: a wider arc, slower balls, a shield, three balls.
- Orbit: the title's menu with a legend and the credits; a pause button, RESUME, MENU at game over;
  L and C show the legend and the credits, Esc goes back to the menu.
- Orbit: the best score kept between runs, in `save.json` in the player's saves folder; NEW BEST
  at game over.
- Orbit: a trail behind the ball, the points and the multiplier rising, the screen shaking when a
  ball is lost; eight sounds.
- Orbit: `orbit.restart <seed> [level]`: games that begin at a later level, for practice.
- Sandbox: the user interface hall, the same widgets drawn in two looks.

### Changed
- Blink: its buttons are the engine's, looking the same; `blink.state` lists them as `widgets`, with
  `disabled` in place of `dim`.
- Orbit: a gentler start: on the first level the ball gains 4% a bounce up to 6.5 units per second
  (5% up to 9 before); the later levels bring the rest.
- Orbit: resuming shows READY for a moment, everything still; after a miss the ball starts again
  from the level's first speed; a click starts a game from the title only on PLAY.
- Orbit: `orbit.state` lists `balls`, `pickups`, `bumpers` and `widgets`, every point with its
  window pixels (`pixel_x`, `pixel_y`), in place of `ball` and `pixels`.

## [0.3.2] - 2026-12-13

### Added
- Build: packages for players (ADR 0050), one archive per game, `cpack --preset release`:
  `<game>-<version>-windows-x64.zip` (`.tar.gz` on Linux) with the executable, its assets, a
  `README.txt` for the player, the credits and the license, extracted and run from any folder.
  `reborn_add_game_package` in a game's `CMakeLists.txt`; Blink and Orbit have theirs. Linux
  packages are built on Ubuntu 22.04 (`scripts/linux-package.ps1`,
  `docker/linux-package.Dockerfile`), so they run on glibc 2.35 and later.
- Build: setup scripts for who builds from source (ADR 0051): `scripts/setup.ps1` on Windows
  (winget), `scripts/setup.sh` on Ubuntu and Debian, which the Linux container runs too.
- Build: the application icon (ADR 0050). On Windows, icon, name and version inside the games' and
  the sandbox's executables (`reborn_add_windows_resources`): Explorer, the taskbar, Properties,
  Task Manager. On Linux, the games' packages carry their icon and `add-to-menu.sh`, which puts the
  game in the user's applications menu (`--remove` takes it away).
- Tests: `rb_test_icon_files_check` and `reborn_add_icon_test` compare a game's icon files with the
  icon it draws for its window.
- Platform: X11 windows have a class (`WM_CLASS`), the executable's name: desktops show the matching
  menu entry's name and icon for them.
- Files: the player's saves (ADR 0046), `RB_FILE_ROOT_SAVES`: `<user data>/reborn/<game>/`, user
  data being the Roaming AppData folder on Windows, `$XDG_DATA_HOME` or `~/.local/share` on Linux.
  A write there creates the folders it needs. `rb_file_read_desc.optional`: a missing file reads as
  nothing, a save before the first one.
- JSON (ADR 0047): `reborn/json.h`, documents read into a tree (one allocation, values walked by
  key or in order, getters with a default for a missing key, whole numbers exact to 64 bits) and
  written by one writer, compact or pretty. Strict RFC 8259: a refused text is logged with its
  line and column. `rb_json_read_file` and `rb_json_write_file` read and write a file in one call
  (ADR blink-0005). `RB_MEMORY_TAG_JSON`.
- App: a game that cannot start says so to a player without a console (ADR 0050): on Windows an
  error box with the reason and the log's path.
- App: `--save-dir <folder>` keeps a run's saves and log out of the player's folder, for tests and
  agents that play (ADR 0046); the startup line `Folders:` names the saves folder too.
- Blink: the best score kept between runs (ADR blink-0005), in `save.json` in the player's saves
  folder, written at game over when beaten; NEW BEST at game over, BEST under the title's buttons.
  Games begun at a later level are practice and never set it. `blink.state` replies `new_best`. A
  save layer, `blink_save.c`, built like the sound layer.
- Blink: coins and a shop (ADR blink-0006). A game over earns a coin every 10 points (practice games
  none), shown in gold; the title's SHOP page sells room for a 4th and a 5th life (20 and 60
  coins) and the hourglass (40), a bonus that halves the targets' time for 4 s, the field tinted;
  an item owned is switched ON or OFF there. The coins and the items in `save.json`, written also
  at each purchase or switch. The game over's MENU button and Esc lead back to the title; S opens
  the shop. The hourglass in the legend, its sound in the credits. `blink.state` replies `coins`,
  `earned`, `max_lives`, `slow_left`, `items`, and each button's `label` and `dim`.
- Sandbox: the saves hall (5.6): the saves folder, a count the sandbox keeps there across runs, a
  click on the hall saves one more, the time of the last write and of the slowest, where the log
  is. The count is a JSON file, shown on the hall.
- Sandbox: the JSON hall (5.7): a level from the sandbox's assets walked value by value, and a
  broken document with its error marked on its text; a click reads both again.

### Changed
- Build: the games' Windows release builds open no console window (ADR 0050,
  `reborn_hide_console`); started from a terminal they still write to it.
- App: the log goes to the player's folder, `logs/<name>.log.jsonl` beside the saves, no longer to
  the current directory (ADR 0050). `rb_app_config.log_root` is the folder its path is relative
  to: `RB_FILE_ROOT_CURRENT` brings the old place back.
- Build: Windows release builds carry Microsoft's C runtime inside each executable (ADR 0050):
  no Visual C++ Redistributable to install. Blink's grew from 225 to 499 KB. Debug builds and
  `REBORN_SHARED` still link the runtime's DLL.
- Files: every `rb_file_write` forces the new file to the disk before moving it over the old one,
  and the move too (ADR 0046): a power cut leaves the old file or the new one, never an empty one.
  A write of a few bytes takes about 10 ms on Windows, in some runs over 100.
- Commands: the replies are written by the JSON writer (ADR 0047); a whole float has no exponent
  (`"x":160`, was `"x":1.6e+02`).
- Blink: a game holds 3 lives at most, was 5: the shop sells the room for the other two
  (ADR blink-0006).

### Fixed
- Docs: the README's Linux packages lacked PulseAudio's headers, and CMake stopped.

## [0.3.1] - 2026-12-07

### Added
- Camera: shaking (ADR 0043), `rb_camera2d_shake(camera, &desc)`: the center moved by up to
  `max_offset` times a trauma squared, each axis by its own noise read at a time; the game keeps
  the trauma, adding blows and draining it.
- Random: a draw by weight (ADR 0042), `rb_rng_pick_weighted(rng, weights, count)`: an index,
  each with a chance of its integer weight over their sum; a weight of 0 is never drawn. One
  number from the generator per draw, the same index on every platform.
- Random: smooth noise (ADR 0043), `rb_noise_1d(seed, x)`: values in [-1, 1] hashed at each whole
  x and blended between them; continuous and stateless, the same at any frame rate.
- Blink: livelier, and fair as it gets harder (ADR blink-0002). Several targets at once: the square
  that costs a life, plus bonuses drawn by weight after a hit (gold: 3 points; heart: a life back,
  up to 5; bomb, landing where it catches the most: what lies within its radius is hit too, bombs in
  a chain; trap: a click costs a life; clear, rare: every target is hit, then a second of
  empty field), each kind common from its level and rare before it; a wave in place of the next
  square from level 4, four small solid squares timed along the hand's path, one life for the
  whole wave (ADR blink-0004); a combo multiplier, x2 from 5 hits in a row, x3 from 10; levels of 10
  squares with LEVEL N between them, from level 3 each starting with a swarm of 5 frames, one time
  in three around a bomb, a frame left to vanish costing the combo (ADR blink-0004). Each kind has
  its own shape, the bonuses a glow and a motion of their own (a bomb's fuse, a beating heart, a
  spinning star); each hit's points rise from it, and the new multiplier from the hit that raised
  it; a bomb, a clear and a life lost shake the screen, clicks landing where the targets show; each
  bonus, a trap, a level and a raised multiplier have a sound of their own; the HUD shows the
  multiplier, the level and room for 5 lives. `blink.state` adds `level`, `combo`, `multiplier` and
  every target under `targets`; `blink.restart <seed> [level]` begins
  every game of the session at that level, as quick as if the ones before had been played.
- Blink: buttons on screen and a pause (ADR blink-0003). The title's PLAY, LEGEND (every kind drawn
  as in play, with what it does) and CREDITS (the sounds' authors, the font, the engine), BACK on
  each page; Space, L and C as shortcuts. In a game, a pause button in the top right corner (no
  target spawns under it), Esc, or the window losing its focus pauses: time stops and the field
  hides; RESUME, or Esc, shows READY, then the game goes on. `blink.state` adds `page`, `paused`,
  `resume_wait` and the `buttons` with their pixels.
- Sandbox: the random hall draws 15000 times by weights 1, 2, 4 and 8 under its flat histogram,
  each bar beside the share it should get.
- Sandbox: the camera hall shakes its field at each click, the trauma's bar draining below it and
  the noise the shake reads plotted over the last two seconds.

### Changed
- Blink: a square's time comes from what a hand needs to reach it from the last click (Fitts's
  law, constants fitted on a session's hit times) plus half a second for every target around it
  worth a click, times a margin shrinking from 2 to 1.15, instead of 1.5 s shrinking to 0.6 s: far
  squares stay reachable, and players no longer lose to luck before 20 points (ADR blink-0002). Each
  square's time to reach it is logged at debug level, to check the curve's constants.
- Blink: fairer clicks on a shrinking target (ADR blink-0002): a click up to 0.1 units outside it
  still takes it, a target fades out over its last quarter second instead of vanishing at 40% of its
  side, and takes a click at its last size for 0.1 s after it is gone.
- Blink: a click on the title no longer starts a game, PLAY or Space does (ADR blink-0003): a click
  beside a button must not start one.

## [0.3.0] - 2026-12-06

### Added
- Build: audio libraries (ADR 0036). Windows links `ole32` (COM, through which WASAPI is reached).
  Linux needs PulseAudio's headers (`libpulse-dev`, in the build container too) and opens
  `libpulse-simple.so.0` at run time: without it, or without a sound server, games run silent.
- Core: name hashes (ADR 0038), `reborn/hash.h`: `rb_hash_bytes(data, size)` and
  `rb_hash_cstr(text)`, FNV-1a 64 over the bytes, no seed: the same value on every platform, build
  and run, so names can be stored and compared as 64-bit IDs. Frozen by the published test
  vectors: hashes will be written in files.
- Containers: a single-producer single-consumer ring (ADR 0033), `containers/spsc_ring.h`,
  lock-free and index-only like `rb_ring`.
- Containers: a hash map (ADR 0038), `reborn/hash_map.h`: `u64` keys to `u64` values (the data
  stays in the user's array, the map holds its index). `rb_hash_map_init` takes
  `rb_hash_map_desc` (allocator, tag, capacity; zero for the defaults: the heap, nothing allocated
  until the first key); `_set` inserts or replaces, `_get`, `_remove`, `_count`, `_destroy`;
  `_get_slot` reads a slot (key, value, distance from its home) for tests and debug views.
  Open addressing with linear probing, slots a power of two, doubled before passing three
  quarters; every key mixed (MurmurHash3's `fmix64`) before its slot is chosen; removal by
  backward shift, no tombstones; no key value reserved. Deterministic; a lookup never writes; a
  failed growth leaves the map unchanged.
- Log: logging from other threads (ADR 0033): on a thread of `rb_thread_start` the `RB_LOG_*`
  macros queue the record, with the time it was logged, in a lock-free queue of the thread's own
  (64 records by default); `rb_log_drain`, every frame in `rb_app_run` and in `rb_thread_join`,
  hands them to the outputs with the thread's name (`rb_log_record.thread`: `[name]` on the
  console, `"thread"` in the JSON line), and warns once about the records a full queue dropped.
  FATAL records also go straight to stderr.
- Threads (ADR 0033), `reborn/thread.h`: `rb_thread_start` runs a function on a named thread
  (`_beginthreadex` on Windows, POSIX threads on Linux, no `VCRUNTIME140_THREADS.dll`),
  `rb_thread_join` waits for it, `rb_thread_name`, `rb_thread_get_stats`. Shared data through C11
  `<stdatomic.h>`. The engine is main-thread only unless documented otherwise; allocations by
  threads count under the new `RB_MEMORY_TAG_THREAD`.
- Threads: readable by agents (ADR 0040). A registry of the threads alive, at most
  `RB_THREAD_MAX` (16): `rb_thread_count`, `rb_thread_at`, `rb_thread_id` (never reused).
  `rb_thread_stats` adds `running` and the cost of the log calls that queued a record, measured by
  the log on the thread itself in every build: `log_calls`, `log_ns_total`, `log_ns_avg`,
  `log_ns_last`, `log_ns_max`.
- Files (ADR 0032), in `reborn/file.h`: `rb_file_read` reads a whole file into memory from an
  allocator, followed by a `'\0'`, aligned to 16, counted under the new `RB_MEMORY_TAG_FILE`;
  `rb_file_write` writes one to `<path>.tmp` and moves it over the file, so the file is the old
  one or the new one, never half written. Paths are UTF-8 on both systems and relative to a root:
  the current directory by default, or `RB_FILE_ROOT_ASSETS`, the executable's
  `assets/<its name>/` folder, found wherever the game is started from; `rb_file_root_path`
  gives either. The engine logs both folders at startup.
- Files: assets (ADR 0032): `reborn_add_assets(<target> <folder>)` (`cmake/RebornAssets.cmake`)
  copies a folder next to the executable, `build/<preset>/bin/assets/<target>/`, when a file
  changes. A game's assets go in `games/<name>/assets/`.
- App: audio (ADR 0036): `rb_app_config.audio` (`backend`, `latency_ms`), logged with the rest of
  the config and validated; the app starts audio after the renderer, hands what the audio thread
  reported to it once a frame and stops it after the game's shutdown. `rb_app_audio` reaches it.
- App: input latency (ADR 0037): the frame statistics' `input_age_avg_ms` and `input_age_max_ms`,
  over the rendered frames the time from the last pump to the end of render, the age of the
  newest input a frame shows when it is handed to the screen. `rb_app_set_input_sampling` and
  `rb_app_get_input_sampling`: late, the default, or early, the old order, only to compare.
- Math: vectors for angles and bounces (ADR 0026), blending between two states (ADR orbit-0001),
  clamping (ADR 0031) and easing (ADR 0035), in `reborn/math.h`: `rb_vec2_dot`, `rb_vec2_length`,
  `rb_vec2_normalize` (the zero vector stays zero), `rb_vec2_reflect` (asserts a unit normal),
  `rb_vec2_from_angle`, `rb_vec2_rotate`, `rb_vec2_angle` (atan2; the zero vector gives 0),
  `rb_angle_wrap` (into (-pi, pi]; the shorter turn from a to b is `rb_angle_wrap(b - a)`),
  `rb_lerp`, `rb_vec2_lerp`, `rb_clamp` (NaN passes; asserts `lo <= hi`),
  `rb_smoothstep(edge0, edge1, x)` (GLSL's), `RB_PI`. Angles in radians, clockwise on screen with
  y down.
- Renderer: sprites (ADR 0027), in `reborn/renderer.h`: `rb_sprite` (rectangle, rotation,
  texture, source region, color) and `rb_renderer_draw_sprite`. A sprite turns about its center,
  in radians, clockwise on screen; its texture turns with it. Fields left out are their default
  (upright, no texture, the whole texture), except `color`. `rb_renderer_draw_quad`,
  `_draw_texture` and `_draw_texture_region` are upright sprites in short.
- Renderer: circles (ADR 0029), in `reborn/renderer.h`: `rb_circle` (center, radius, thickness,
  rotation, sweep, color) and `rb_renderer_draw_circle`. Discs; rings, their thickness inward from
  the radius; arcs, their sweep centered on the rotation, with flat ends; sectors. Fields left out
  are their default (a disc), except `color`. The GPU computes how much of each pixel the shape
  covers: round, with edges fading over one pixel, at any size and zoom. A second pipeline,
  sharing the quad's layout.
- Renderer: vsync at run time (ADR 0039): `rb_renderer_set_vsync(renderer, vsync)` asks for
  another vsync while the game runs; the swapchain is rebuilt when the next frame begins, through
  the resize's path. A rebuilt swapchain with another present mode is logged at INFO.
  `rb_vsync_name` gives `on` or `off`.
- Camera: a camera in part of the window (ADR 0034): `rb_camera2d.viewport`, a rectangle in
  window pixels, zero by default (the whole window). The design area fits inside it, bars around;
  the mouse conversions follow it; it may reach past the window. The Vulkan viewport stays the
  whole image: the projection places the field, the scissor is the field clipped to the image.
- Camera: moving a 2D camera (ADR 0035), pure functions in `reborn/camera2d.h`:
  `rb_camera2d_fit` shows a rectangle whole (a margin, whole pixels a unit for sharp bitmap text),
  `rb_camera2d_zoom_at` zooms keeping a window pixel's world point in place, `rb_camera2d_blend`
  goes from one camera to another with the zoom by a steady factor. The sandbox's gallery uses
  them.
- Text: the HUD scale (ADR 0031), in `reborn/text.h`: `rb_text_pixel_scale(pixel_height,
  design_height)`, the whole number of window pixels a font pixel covers so bitmap text stays
  sharp, `floor(height / design_height)`, at least 1. Blink's and Orbit's own copies replaced.
- Audio (ADR 0036), `reborn/audio.h`: a thread of its own, `audio`, keeps the default output device
  fed: it waits until the device has room, computes the block and writes it, 32-bit float stereo
  at 48 kHz with the OS converting to the device. Backends are tables of functions tried in order:
  WASAPI (shared mode, event-driven) on Windows, PulseAudio's simple API on Linux (PipeWire and
  WSLg included), then a null backend that takes blocks at a device's pace and drops them. A
  device lost while playing hands over to the null backend; the real ones are retried every 2 s.
  A 30 ms buffer by default (10..500). `rb_audio_get_stats`: backend, device, buffer, frames and
  writes, underruns (a write later than the buffer lasts), the longest time unfed, devices lost,
  the last block's peak. `rb_audio_set_test_tone` (a sine faded in and out over 5 ms), a
  diagnostic under the master volume; `rb_audio_stall` provokes an underrun. Allocations, sounds'
  samples included, count under the new `RB_MEMORY_TAG_AUDIO`.
- Audio: the mixer (ADR 0036). `rb_audio_create_sound` copies samples (float, 48 kHz, mono or
  stereo; NaN refused) into a sound, `rb_audio_destroy_sound` frees it once the audio thread has
  let go of it. `rb_audio_play_sound` starts a voice (`volume_db`, `loop`) and returns its handle
  at once, `rb_audio_stop_voice` fades it out over 5 ms; `rb_audio_set_volume` sets the master,
  gliding to it. 32 voices: a new one takes the place of one fading out or of the oldest that does
  not loop. The sum is clamped to -1..1 and the clamped samples counted. Volumes in dB (-80..+12,
  NaN silent), `rb_audio_db_to_gain` and `rb_audio_gain_to_db`. Requests cross to the audio thread
  on an SPSC ring and never wait; `rb_audio_get_voices` lists what plays. 256 sounds alive at most.
- Audio: WAV files (ADR 0036). `rb_audio_load_sound` reads one (PCM at 8, 16, 24 or 32 bits or
  32-bit float, mono or stereo, 8 to 384 kHz, classic or extensible header; compressed formats
  refused, logged), decodes it with our own decoder and converts its rate to 48 kHz once, at load,
  by a windowed sinc (32 zero crossings a side, Blackman window), polyphase: about 10 ms a second
  of sound from 44.1 kHz in a release build. `rb_audio_get_sound_info` tells a sound's name,
  length, channels and the file's format; `rb_audio_get_sounds` lists the sounds alive.
- Audio: capture (ADR 0036). The audio thread keeps the last 10 s it played in a ring (3.8 MB);
  on request it copies the last seconds for the main thread, which saves them as a WAV of 32-bit
  float.
- Commands: `audio.state`, `audio.tone <hz|off>`, `audio.stall <ms>`, `audio.volume <db>`,
  `audio.sounds` (the sounds alive, the files' formats) and `audio.capture [path] [seconds]` (the
  last seconds played, as a WAV) (ADR 0036); `audio.state` counts sounds, voices (playing,
  taken, dropped), commands dropped and samples clamped.
- Commands: `input.sampling [late|early]` reads the input after the frame's waits or before them
  (ADR 0037); `stats` reports `input_age_ms` (`avg`, `max`).
- Commands: `thread.stats` (ADR 0040): every thread alive, keyed by id, with its name, whether
  it runs, its log queue and what its log calls cost.
- Commands: `renderer.vsync [on|off]` (ADR 0039): the vsync asked for and the present mode in use;
  with an argument, it asks for that vsync. To read `stats` without the refresh's pace.
- Commands: `rb_command_arg_choice(args, index, names, count, &out, reply)`: an argument that is
  one of a list of words, as its index (an array indexed by an enum maps it back); the error lists
  the words.
- Blink: sounds (ADR 0036) for a new game, a hit, a click beside the square, a lost square and the
  game over: five CC0 WAV files from Freesound (`games/blink/assets/sounds/`, credited in
  `games/blink/assets/CREDITS.md`), chosen by a sound layer (`blink_sound.c`) as Orbit's are; the
  last square lost is silent, the game over speaks for it.
- Orbit: the second game (ADR orbit-0001), `games/orbit/`: a ball bounces inside a shrinking ring;
  the arc, turned by the arrows, A/D or the mouse, keeps it in. Bounces as off a paddle, contacts
  computed exactly at any speed, speed-up, 3 lives, READY, pause (P, Escape, the focus lost),
  title, HUD and game over, a window icon drawn in code, motion drawn between steps.
  `orbit.state` (with where the ball will reach the ring, in window pixels) and
  `orbit.restart <seed>`; `orbit_tests` for the rules, the input, the view and the sounds.
- Orbit: sounds (ADR 0036) for a new game, the launch, a bounce, a miss, the game over, pause
  and resume: six CC0 WAV files from Freesound (`games/orbit/assets/sounds/`, credited in
  `games/orbit/assets/CREDITS.md`), chosen by a sound layer (`orbit_sound.c`) from the step's
  events, each sound once a step at most; a file that fails to load stays silent.
- Sandbox: a ball bouncing inside a ring, in a hall of its own, with its trail, its speed and its
  bounces; the ball, the ring and the trail's dots are circles. A needle in the ring points at the
  mouse, turning the shorter way at half a turn per second, its angle under the ring; a bar orbits
  the ring, turned by the angle that places it. The ball and the needle are drawn between steps.
- Sandbox: a circles hall: a disc, a ring, a sector filling like a timer, an arc turning along a
  faint ring, a ring shrinking and growing, thin concentric rings.
- Sandbox: the HUD scale on the overlay, top right: "HUD x5" at the scale of the window's height,
  and the division it comes from; resized, it changes in whole steps only.
- Sandbox: a files hall: the asset folder and the current directory, the text of
  `sandbox/assets/città.txt` read from the asset folder, its size and reads; F reads it again, so
  an edit of the copy in `bin/` shows; a file that cannot be read shows in red.
- Sandbox: a threads hall. A `ticker` thread wakes every millisecond and logs once a second; the
  cost of its log calls (last, average, worst in microseconds), its queue and its dropped records,
  as the engine measures them; Q floods it with 200; the last record of another thread. A race
  (C): two threads add a million times each to an atomic counter (2 000 000) and to one read then
  written (additions lost). ALIVE lists every thread from the engine's registry, the audio thread
  included. The overlay's memory table shows the `thread` tag, one row more.
- Sandbox: a sound area (key 6) with an audio hall: the device (backend, name, format, buffer,
  writes and frames a second, underruns, the longest time unfed, devices lost), the test tone (N
  on and off, M through 220, 440 and 880 Hz) with a level meter and one 10 ms block drawn as the
  audio thread computes it; U stalls the audio thread 100 ms, a click and an underrun. A mixer
  hall: sounds made in code (G a blip, H noise, J a chord of three voices, K a stereo hum that
  loops, X 40 blips at once, more than the voices), the master volume (- and =), what the mixer
  counts, a level meter red when the mix is clamped, and the 32 voices as bars that fill as they
  play. A WAV hall: four CC0 sounds from Freesound (`sandbox/assets/sounds/`, credited in
  `sandbox/assets/CREDITS.md`), 8, 16 and 24-bit and float, three at another rate than 48 kHz,
  each with the format read, its length at 48 kHz and its load time, a bar while it plays (a
  click on a row plays it, V loads them again), and the resampler's kernel drawn.
- Sandbox: an input latency hall (5.3, ADR 0037): a square drawn every frame on the mouse, its
  corner on the system cursor's tip, which it trails when the mouse moves fast; the input read
  (late or early, I switches) and the input's age. The overlay's frame table shows the input's
  age, one row more.
- Sandbox: a hash map hall (5.4, ADR 0038): the slots of a live map as cells, colored by how far
  each key sits past its home slot, keys the hashes of names (`item42`); E adds keys (held: ten a
  second), O removes one and shows how many keys the backward shift moved, Z starts over. Keys,
  slots, load, doublings, the longest and the average distance.
- Sandbox: a vsync hall (5.5, ADR 0039): Y switches vsync; the vsync asked for, the present mode
  obtained, frames per second, the frame's average and worst time, and white bars sweeping across
  fast, which tear where nothing composes the window.

### Changed
- Build: the engine links libm `PUBLIC` on Linux: `reborn/math.h`'s inline functions call it from
  the code that includes them.
- Files: the log file, `--script` and the PNG writer (`screen.capture`) go through the file layer
  (ADR 0032): `--script` reads pipes and is freed when the commands stop, the PNG is written
  through a temporary file.
- App: the loop begins the renderer's frame, which waits for the GPU and a free swapchain image,
  before its steps (ADR 0037): the input is pumped after those waits, which no longer age it before
  it is drawn. With vsync, a refresh period less of latency on any hardware: the input's age at
  hand-over went from 16.5 to 0.3 ms in the sandbox (release, 60 Hz). After a resize, one frame
  still has the old swapchain size; a step that quits after the frame began still renders it.
- Renderer: the quad shader receives each quad as a corner and two edges, turned by the CPU with
  the C library's sine and cosine: push constants grow from 112 to 120 bytes. Upright quads land
  on the same pixels as before.
- Renderer: `rb_renderer_config.vsync` and `rb_renderer_info.vsync` are an `rb_vsync`
  (`RB_VSYNC_ON`, the zero, or `RB_VSYNC_OFF`) instead of a `bool` (ADR 0039, replacing ADR 0013's
  O2): a zeroed config has vsync on, and adaptive vsync can come as a value. The app's config
  refuses a value out of range.
- Commands: command tables are registered whole: a table with a bad entry adds nothing. The
  engine's own with `rb_commands_add_all` (internal), a game's with the new
  `rb_app_register_commands(app, descs, count)`; `rb_app_register_command` is its shorthand for
  one. Blink and Orbit register theirs with it instead of a loop.
- Commands: the registry finds a command through a hash map (ADR 0022, F2; ADR 0038) from its
  name's hash to its place in the table, instead of a scan; the table keeps the registration
  order for `help`. A name whose hash another name has is refused, logged. The map is sized for
  the 64 commands once, counted under the new `RB_MEMORY_TAG_COMMAND`.
- Commands: `renderer.info` replies `vsync` as `"on"` or `"off"` instead of a boolean, and moves
  with `renderer.vsync` to a file of its own (`app/app_renderer.c`).
- Commands: the `input.*` commands read their words (`down`/`up`, `on`/`off`, `late`/`early`)
  with `rb_command_arg_choice`: a wrong one is reported as `argument 2 of input.key: "sideways" is
  not one of down, up`.
- Docs: the math has a feature page of its own, `docs/features/math.md`, apart from the 2D
  camera's.
- Blink: plays fairer and answers every click (ADR blink-0001): a click is tested against the square
  as it was on screen 35 ms earlier, and a square stays clickable that long after its time; the
  square shrinks to 40% of its side, not to nothing, and the shortest lifetime is 0.6 s instead
  of 0.4 s; 0.6 s of READY before a game's first square (`blink.state` phase `ready`); effects for
  a hit (a flash, a growing outline), a click outside (a small outline where it landed) and a lost
  square (a red flash); clicks outside logged at debug level with their distance from the square.
  The rules' step fills a list of events with where they happened instead of returning bits.
- Sandbox: a gallery (ADR 0034) instead of panels in window pixels. Every feature is in a hall of
  a world, halls in rows by area (graphics, text, math, driving from outside, system); a camera
  visits them: 1-9 fly to an area, the arrows between halls, 0 the overview (the start), a click
  on a hall, WASD and the wheel (about the cursor) freely. A flight ends at a whole zoom, so the
  bitmap text is sharp. `sandbox.goto <hall|area|all>` and `sandbox.state` (where the camera
  is, every hall's name and number) for agents. L turns the overlay (stats,
  frame-time graph, HUD scale) on and off, off at start; Z is gone. A file per hall.
- Sandbox: the sliding square rolls like a wheel; the checkerboard turns on its center.

### Fixed
- Files: paths with characters outside the ANSI code page on Windows (ADR 0032): the log file,
  `--script` and `screen.capture` took them in that code page (`città` became `cittÃ `, `日本`
  failed). The command line is read again in UTF-16 when `rb_app_run` gets main's own `argv`.

## [0.2.0] - 2026-11-27

### Added
- Build: `REBORN_BUILD_GAMES` CMake option (on): builds the games under `games/`.
- Tests: `reborn_add_test_executable` (`cmake/RebornTesting.cmake`): a test executable on the
  engine's framework with CTest discovery, used by the engine's tests and by each game's.
- Platform: window icon (ADR 0020): `rb_window_desc.icons` / `icon_count`, one icon at several
  sizes as `rb_image` (`reborn/image.h`: RGBA pixels the caller owns), set before the window
  shows. Win32 picks the small and the big icon for the window's DPI (`WM_SETICON`); X11 sets
  `_NET_WM_ICON` with every size.
- Memory: `rb_process_get_memory` (ADR 0025), in `reborn/memory.h`: the process's resident memory
  and its peak, from the OS (Win32 working set, Linux `VmRSS` / `VmHWM`).
- App: frame statistics (ADR 0025): `rb_app_get_frame_stats` returns the loop's last window of
  about a second: frames and steps per second; the frame time's average, 99th percentile (from a
  0.1 ms histogram) and maximum; average and maximum of the work (the frame without its waits for
  the GPU, the swapchain and the frame cap), the steps and the game's render. In every build.
- Math: the math library (ADR 0016), `reborn/math.h`, header-only: `rb_vec2` (add, sub, scale,
  component-wise mul), `rb_rect`, `rb_mat4` column-major, `rb_mat4_ortho`.
- Renderer: textures (ADR 0017), in `reborn/renderer.h`: `rb_texture` generational handles (up to
  `RB_RENDERER_MAX_TEXTURES`, 256, alive), `rb_renderer_create_texture` from RGBA sRGB pixels with
  a nearest or linear filter, `rb_renderer_destroy_texture`, `rb_renderer_texture_is_valid`,
  `rb_renderer_draw_texture` (the whole texture over a rectangle, multiplied by a tint; a zero or
  stale handle draws a plain quad). Pixels reach device-local memory through a staging buffer;
  one memory allocation and one descriptor set per texture. Textures left alive are freed at
  renderer shutdown.
- Renderer: `rb_renderer_draw_texture_region` (ADR 0018): only a rectangle of the texture, in its
  pixels, stretched over the quad.
- Renderer: the renderer logs the GPU's memory heaps and types at DEBUG.
- Renderer: `rb_renderer_get_info` (ADR 0025): GPU name and type, present mode in use, vsync as
  requested, swapchain size and image count.
- Image: PNG writing (ADR 0024): `rb_image_write_png` in `reborn/image.h`, RGB or RGBA, a filter
  chosen per row; on internal layers any later format can reuse: CRC-32 and Adler-32, DEFLATE
  (LZ77 with fixed Huffman codes) and zlib. Memory tag `RB_MEMORY_TAG_IMAGE`.
- Camera: the 2D camera (ADR 0016), `reborn/camera2d.h`: `rb_camera2d` (center, design size,
  zoom) made with `rb_camera2d_make`; the design area is always shown whole, with bars where the
  window's aspect differs; `rb_camera2d_screen_to_world` converts mouse positions with the same
  field the renderer draws into, `rb_camera2d_world_to_screen` the other way.
- Camera: `rb_renderer_set_camera`: the draws that follow are in world units, clipped to the
  camera's field; `NULL` returns to window pixels, where each frame begins.
- Text: fonts (ADR 0018), `reborn/font.h`: `rb_font_create_builtin` makes the engine's own 8x8
  bitmap font (ASCII 32-126 and an empty box for any other character) with its glyphs packed into
  one atlas texture; `rb_font_get_glyph` (atlas rectangle, offset from the pen, advance),
  `rb_font_get_metrics` (ascent, descent, line gap), `rb_font_get_atlas`, `rb_font_destroy`.
  Memory tag `RB_MEMORY_TAG_TEXT`.
- Text (ADR 0021), `reborn/text.h`: `rb_text_style` (font, size as the line height in the current
  space, color, horizontal and vertical alignment), `rb_text_draw` anchored at a point in window
  pixels or world units, `rb_text_measure` (widest line, block height). `\n` starts a new line,
  each aligned on its own; strings are decoded as UTF-8, a missing or broken character shows the
  missing glyph once.
- Random: a random number generator (ADR 0019), `reborn/random.h`: `rb_rng` (PCG32, 8 bytes)
  made with `rb_rng_create(seed)`, the same sequence for a seed on every platform; `rb_rng_u32`,
  `rb_rng_range_u32` in `[min, max)` without modulo bias, `rb_rng_f32` in `[0, 1)`,
  `rb_rng_range_f32` in `[min, max]`.
- Commands (ADR 0022), `reborn/command.h`: named commands with arguments, each answering with one
  JSON line (`id`, `ok`, `from`, `line`, then `result` or `error`). They run once per frame,
  before the steps, from a script (`--script <file>`, replies on stdout) and from a local
  connection (`--listen <port>` on `127.0.0.1`, polled without a thread). The engine's own:
  `help`, `status`, `pause`, `resume`, `step [count]`, `quit`, `wait <steps>` (scripts). Games
  register theirs in `init` with `rb_app_register_command`; argument helpers
  (`rb_command_arg_u32` / `_u64` / `_f32`) and a typed reply writer (`rb_command_reply_*`, nested
  objects, floats in their shortest form). Paused, a game still pumps events and renders;
  `rb_app_is_paused` and `rb_app_step_index` show it.
- Commands: input injection (ADR 0023): the `input.*` commands press and release keys
  (`input.key`, `input.tap`) and mouse buttons (`input.button`, `input.click`), move the mouse
  (`input.mouse`) and turn the wheel (`input.wheel`) in the next step, the same on every platform
  and without a display; the reply names that step. Injected input reaches the game as real input
  does (events and queries) and stays held when the window loses focus. `input.real off` ignores
  keyboard and mouse, for an agent driving the game on someone's desktop; `input.state` shows what
  the engine sees. `rb_app_real_input` lets a game show it.
- Commands: screen capture (ADR 0024): `screen.capture [path]` renders a frame at once and saves
  it as PNG (`screenshot-<frame>.png` by default), replying with its path, size, file size, frame
  and step, so an agent sees what the player sees. `rb_renderer_capture_frame` books a capture of
  the frame being drawn; `rb_renderer_captured_image` returns its pixels (RGBA, sRGB, opaque).
  Swapchain images are created copyable (`TRANSFER_SRC`) where the GPU allows it.
- Commands: `stats`, `memory.stats` (tags, arenas with used, peak, committed and reserved bytes,
  the process) and `renderer.info` (GPU, present mode, swapchain, validation counts).
- Tools: `reborn-cmd` (`tools/`, `REBORN_BUILD_TOOLS` option, on): sends command lines to a game
  started with `--listen` and prints the replies; the exit code tells whether they all succeeded.
- Blink: the first game (ADR 0014), in `games/blink/`: click the square before it shrinks away,
  each hit shortens the next one's time, three lives, game over and restart. A title screen (the
  name made of squares, "PRESS SPACE"), the score and lives as a HUD, the final and best score at
  game over, in window pixels at a whole scale per 180 pixels of height. Score and lives are
  logged too. Built in layers (rules, input, view, glue); its rules, input and HUD scale are
  tested by `blink_tests`. `games/README.md` lists the games; each has a `README.md` with its
  rules and how to build and run it.
- Blink: its window icon drawn in code at 16, 32 and 64 pixels, a dark rounded tile with an
  orange square.
- Blink: `blink.state` (phase, score, lives, the square in world units and window pixels) and
  `blink.restart <seed>`.
- Sandbox: a 16x9 world field drawn through a camera (grid, a moving square, a marker where the
  left button clicks, logged in world units); the wheel zooms, Z resets; the HUD stays in pixels.
- Sandbox: two lines of text three times larger (the second with characters the font lacks), the
  font's atlas, a panel with the horizontal and vertical alignments around their anchors and
  sharp (x2) next to uneven (x2.5) text, and two centered lines in world units on a measured panel
  that zoom with the field.
- Sandbox: an 8x8 checkerboard enlarged 16 times (T swaps nearest and linear filtering, destroying
  and recreating it) and a soft yellow glow under the mouse instead of the translucent square.
- Sandbox: points and a histogram drawn each frame from a seed taken from the clock and logged; R
  takes a new seed, B goes back to the previous one, which redraws the same picture.
- Sandbox: its window icon drawn in code at 16, 32 and 64 pixels, four colored squares.
- Sandbox: `sandbox.clear [<r> <g> <b>]` fixes the clear color; a panel at the bottom shows the
  step, the pause (a ticker that moves one cell per step) and the last `sandbox.clear`. The row of
  squares, the sliding square and the world's square move on game time, so the pause freezes
  them; the clear color stays on the wall clock.
- Sandbox: an input panel above the commands panel: keys and buttons down, the mouse position,
  real input on or off.
- Sandbox: P captures the next frame, saves `sandbox-capture.png` and shows it as a thumbnail in a
  panel at the top, with its number and file size.
- Sandbox: a stats panel above the frame-time graph and the input panel, toggled with them (L):
  fps and steps per second, frame, work, update and render times, the GPU, present mode, vsync,
  swapchain and validation counts; memory used and peak per tag, the arenas (with committed
  pages) and the process.

### Changed
- Tests: test presets run the tests in parallel on every core (`jobs: 0`): about 13 s instead of
  31 s on Windows; `-j1` runs them one at a time.
- App: `rb_app_run(&callbacks, argc, argv)` takes the command line, for the engine's options
  (`--script`, `--listen`, `--help`); an unknown option fails the run. Games' `main` passes
  `argc` and `argv` (or 0 and `NULL`).
- Renderer: the quad shader receives a view matrix instead of the target size, and the texture
  region to sample: 112 bytes of push constants, the view pushed when the space changes, 48 bytes
  per quad.
- Renderer: the quad shader samples a texture and multiplies it by the quad's color; plain quads
  use an internal 1x1 white texture, so `rb_renderer_draw_quad` draws as before.
- Sandbox: the per-second log line reports the engine's frame statistics; the world field's text
  sits higher, clear of the stats panel.

## [0.1.0] - 2026-11-23

### Added
- Project: layout, `engine/` (`reborn` library), `sandbox/`, `cmake/`, `docs/`.
- Project: MIT license.
- Build: CMake build with `debug`, `release`, `debug-asan` presets (Clang + Ninja, C17).
- Build: the engine built as a static library; `REBORN_SHARED` option and `RB_API` macro ready
  for a DLL build.
- Build: Linux build container (`docker/linux.Dockerfile`: Ubuntu 26.04, Clang 23 from
  apt.llvm.org) and `scripts/linux-build.ps1`/`.sh` to build any preset on Linux from Windows and
  run `ctest` on it (the container has no X server: the sandbox runs on a Linux desktop, e.g. WSL
  with WSLg).
- Build: Linux build container: `libvulkan-dev`, `mesa-vulkan-drivers` (lavapipe, Vulkan on the
  CPU) and `vulkan-validationlayers`, so renderer tests run without a GPU; `glslc` for the
  shaders.
- Tests: unit test framework `tests/framework/rb_test.h`: auto-registered `RB_TEST`,
  `RB_EXPECT_*` / `RB_REQUIRE_*` checks, runner with `--list` / `--run`.
- Tests: CTest integration: one CTest entry per test (discovered after each build), test presets
  with JUnit output, `REBORN_BUILD_TESTS` option. First tests for `version`.
- Core: `reborn/defines.h`: fixed-width types, platform/compiler detection, utilities.
- Core: single-source version, exposed to C through a generated `reborn/version.h`.
- Core: `RB_PRINTF_FORMAT` in `defines.h`; `-fmacro-prefix-map` makes `__FILE__` relative to the
  repository; `_CRT_SECURE_NO_WARNINGS` on Windows.
- Containers: internal containers (ADR 0007): generational handle pool and index-only ring
  buffer, with tests.
- Log: logging (ADR 0008): `reborn/log.h` with TRACE…FATAL levels, `RB_LOG_*` macros
  (compile-time minimum level), up to 8 sinks, colored stderr console (UTF-8 on Windows via
  `WriteConsoleW`) and a JSON lines file. Startup logs the local date and time of `t = 0`; JSON
  lines carry `ts` (Unix milliseconds). `reborn/assert.h`: `RB_ASSERT` / `RB_ASSERT_MSG` (debug
  builds).
- Platform: the platform layer (ADR 0006): `reborn/platform.h` with generational window handles
  and an event queue; Win32 backend (UTF-8 titles, Per-Monitor V2 DPI, close as a request).
  `rb_platform_startup(allocator)` takes its state from an `rb_allocator` (`NULL` on failure,
  nothing left allocated) and shutdown frees it through the same allocator (ADR 0010, K1).
- Platform: Xlib backend for Linux (UTF-8 titles via `_NET_WM_NAME`, close as a request through
  `WM_DELETE_WINDOW`); links `libX11`, added to the Linux build container (`libx11-dev`).
- Platform: the backends log failures (Win32 `GetLastError` text), window creation and
  destruction, and event queue overflow (one warning per burst). The platform API asserts its
  pointer parameters.
- Platform: window lifecycle (ADR 0006): `RB_EVENT_WINDOW_RESIZED` (logical and pixel size),
  `FOCUS_GAINED` / `FOCUS_LOST`, `MINIMIZED` / `RESTORED`, sent only on a real change; consecutive
  resizes merge in the queue. Queries `rb_window_get_size`, `rb_window_is_focused`,
  `rb_window_is_minimized`. Win32 and Xlib backends. `rb_ring_newest_index` in the ring buffer.
- Platform: keyboard and mouse input (ADR 0006, F1 and O–U): `reborn/input.h` with physical keys
  (`rb_key`, USB HID values, US QWERTY names), mouse buttons and modifier flags; events
  `KEY_PRESSED` / `KEY_RELEASED` (with repeat flag and modifiers), `MOUSE_BUTTON_PRESSED` /
  `RELEASED`, `MOUSE_MOVED` and `MOUSE_WHEEL` (merged in the queue); per-pump state queries
  (`rb_key_is_down`, `rb_key_was_pressed`, `rb_mouse_get_position`...). Held keys and buttons are
  released on focus loss. Win32 (scancodes, mouse capture, AltGr / Shift / Print Screen quirks, no
  window menu mode on Alt) and Xlib (evdev keycodes, detectable auto-repeat) backends.
- Platform: window position (ADR 0006, V–X): `RB_EVENT_WINDOW_MOVED` and
  `rb_window_get_position`, the client area's top left in virtual screen pixels; consecutive moves
  merge, kept while minimized. The Xlib backend translates it through the server (the window
  manager's frame offsets the coordinates of `ConfigureNotify`).
- Platform: Vulkan surfaces created by the platform backends (internal
  `platform/platform_vulkan.h`: `VK_KHR_win32_surface`, `VK_KHR_xlib_surface`), so native window
  handles stay in the platform.
- Platform: internal dynamic library loading (`LoadLibraryExW` limited to the application folder
  and System32, `dlopen`).
- Clock: monotonic clock and sleep (ADR 0009): `reborn/clock.h` with `rb_time_now` (nanoseconds,
  `QueryPerformanceCounter` / `CLOCK_MONOTONIC`), `rb_time_sleep` (at least the time asked; a
  high-resolution waitable timer on Windows, so 1 ms lasts ~1.6 ms instead of ~15.6 ms) and
  `rb_time_to_seconds`. The logger's `t` uses it, so it does not jump with the system time.
- Memory: virtual memory (ADR 0010, A1), internal to the engine: reserve an address range, commit
  and decommit pages of it, release it (`VirtualAlloc` / `mmap`). Reserving costs no RAM nor
  commit charge; out-of-memory is reported at commit on both platforms. Win32 `GetLastError`
  logging is shared by the backend files (`win32_error.c`).
- Memory: arena (ADR 0010): `reborn/memory.h` with `rb_arena` over a virtual memory reservation
  (64 KiB commit steps, never moves) or a caller's buffer; zeroed `rb_arena_push`, `_push_uninit`,
  overflow-checked `_push_array`, `RB_ARENA_PUSH_TYPE` / `_ARRAY`; `rb_arena_reset` and nested
  temp scopes. ASan builds poison free memory and a 16-byte red zone before each allocation, so
  overflows between allocations and use after reset are reported.
- Memory: allocator interface (ADR 0010): `rb_allocator` (context + vtable, by value) with sized
  `rb_alloc` (zeroed) / `_uninit` / `_array`, `rb_resize` / `_uninit`, `rb_free` and
  `RB_ALLOC_TYPE` / `_ARRAY`, `RB_FREE_TYPE` / `_ARRAY`; `rb_arena_allocator` (frees and grows the
  last block in place, never below an open temp scope) and `rb_heap_allocator` (`_aligned_malloc`
  / `posix_memalign`). Failing allocator for tests in `tests/support/`.
- Memory: allocation tracking (ADR 0012): every allocator call names an `rb_memory_tag`
  (`GENERAL`, `PLATFORM`, `GAME`); the helpers count live bytes and blocks, peak, allocations and
  frees per tag, whichever allocator serves the call (`rb_memory_get_stats`). Arenas keep a
  high-water mark (`rb_arena.peak`). At the end of the run the app logs each tag's peak and
  totals, a `Memory leak` error per tag still holding blocks, and each arena's peak of reserved.
- App: the application layer (ADR 0011): `reborn/app.h` with `rb_app_run(&callbacks)`. The engine
  owns the loop and calls the game's `configure` (before any system), `init`, `on_event`,
  `update`, `render` and `shutdown`. Fixed timestep (60 updates/s by default) with an integer
  nanosecond accumulator, deltas clamped to 250 ms, `render(alpha)` for interpolation; one pump
  per step, so input edges are exact per update. Optional frame cap (none by default: vsync paces
  frames) paced on absolute deadlines; render skipped while minimized. The engine allocates the
  game's state (`RB_APP_STATE`) from a persistent arena and resets a frame arena every frame.
  `rb_app_run` also checks the game's header version against the library and starts the logger
  with `config.log`: a game's `main` is one line. `rb_app_allocator` gives the game a
  general-purpose allocator for objects freed one at a time. Each phase is logged once, nothing
  per frame: the configuration as received and the quit reason at INFO, game init, loop and game
  shutdown at DEBUG.
- App: the application layer starts the renderer on the main window (`rb_app_config.renderer`,
  vsync on by default, `rb_app_renderer`); each frame begins a renderer frame, calls `render`
  inside it and ends it; render is skipped when no frame can be shown (minimized, no pixels).
- Color: colors (ADR 0013, Y3 and Z2), `reborn/color.h`: `rb_color` holds linear RGB with
  straight alpha; `rb_color_srgb` converts from sRGB (the exact curve, clamped, alpha untouched),
  `rb_color_linear` takes values as they are, `rb_color_srgb_to_linear` converts one channel. The
  engine links libm on Linux.
- Renderer: Vulkan (ADR 0013), `reborn/renderer.h`: `rb_renderer_startup(allocator, config,
  platform, window)` / `rb_renderer_shutdown` create and destroy a Vulkan 1.3 instance, the
  window's surface, a device and a swapchain, and present a frame each loop iteration; state
  tagged `RB_MEMORY_TAG_RENDERER`. The engine opens `vulkan-1.dll` / `libvulkan.so.1` at run time
  instead of linking it, so a machine without Vulkan (or below 1.3) gets a logged error; functions
  are loaded into per-object tables (X-macro lists, `VK_NO_PROTOTYPES`). Headers come from the
  Vulkan SDK on Windows and `libvulkan-dev` on Linux.
- Renderer: Vulkan validation, `rb_renderer_config.validation` (on by default in debug builds of
  the engine), enables `VK_LAYER_KHRONOS_validation` with a `VK_EXT_debug_utils` messenger, also
  covering instance creation and destruction; without the layer, a warning and the run goes on.
  Messages go to the log at the matching level; validation errors and warnings are counted
  (`rb_renderer_get_validation_stats`) and their totals logged at shutdown; the first error of
  each kind stops in an attached debugger (`RB_DEBUG_BREAK`, shared with `RB_ASSERT`).
- Renderer: GPU choice: every GPU is logged with its verdict; suitable ones (Vulkan 1.3,
  `VK_KHR_swapchain`, one queue family that draws and presents) are ranked discrete > integrated >
  virtual > CPU, with a warning when only a CPU implementation such as lavapipe fits. The device
  enables dynamic rendering and synchronization2.
- Renderer: the swapchain, sRGB format (`B8G8R8A8_SRGB` / `R8G8B8A8_SRGB`), minimum images + 1,
  one image view each; `rb_renderer_config.vsync` picks FIFO, or MAILBOX / IMMEDIATE when off.
  Rebuilt when the window's pixel size changes, checked at the start of each frame; none while
  the window has no pixels.
- Renderer: frames (ADR 0013, R–X): two frames in flight, each with a command pool reset whole
  every frame, its command buffer, an acquire semaphore and a fence; one presentation semaphore
  per swapchain image. Each frame waits for its fence, acquires an image, clears it with dynamic
  rendering, submits with synchronization2 barriers and presents. Out-of-date or suboptimal
  swapchains are rebuilt at the next frame; an unrecoverable error (device lost) is logged once
  and stops drawing.
- Renderer: `rb_renderer_set_clear_color`: the color every frame starts from (dark gray by
  default).
- Renderer: quads (ADR 0015): `rb_renderer_draw_quad(renderer, x, y, width, height, color)` draws
  a filled rectangle from the game's `render`, in window pixels (origin top left, like the mouse),
  in call order, with straight alpha blending. One graphics pipeline, built at startup for the
  swapchain's format; the vertex shader makes the corners from the vertex index and the quad's
  push constants, so no GPU memory is allocated.
- Renderer: shaders in GLSL in `engine/src/renderer/vulkan/shaders/`, compiled to SPIR-V by
  `glslc` at build time (`find_package(Vulkan COMPONENTS glslc)`, a depfile tracks `#include`s)
  and embedded in the engine as C arrays: a shader error fails the build, nothing is loaded at
  run time.
- Docs: feature pages, ADRs, roadmap, `CLAUDE.md` for LLM agents.
- Sandbox: a game under the application layer (`main.c` is the one-line entry point, `game.c`
  holds the callbacks). It logs every window and input event (modifiers by name:
  `key S pressed [Ctrl]`) and the steps and frames of each second, to the console and to
  `reborn.log.jsonl`. The clear color turns slowly around the hue wheel, showing that frames
  reach the screen; on top, a row of colored squares, one sliding across the window and a
  translucent one under the mouse. A frame-time graph (bottom left, toggled with L) draws the
  interval between the last 120 frames as bars, green within a 60 Hz frame, yellow up to two, red
  beyond, with lines at 60 and 30 fps.

[Unreleased]: https://github.com/aski97/reborn-engine/compare/v0.5.0...HEAD
[0.5.0]: https://github.com/aski97/reborn-engine/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/aski97/reborn-engine/compare/v0.3.3...v0.4.0
[0.3.3]: https://github.com/aski97/reborn-engine/compare/v0.3.2...v0.3.3
[0.3.2]: https://github.com/aski97/reborn-engine/compare/v0.3.1...v0.3.2
[0.3.1]: https://github.com/aski97/reborn-engine/compare/v0.3.0...v0.3.1
[0.3.0]: https://github.com/aski97/reborn-engine/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/aski97/reborn-engine/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/aski97/reborn-engine/releases/tag/v0.1.0
