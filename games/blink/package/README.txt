BLINK
=====

A colored square appears and shrinks as its time runs out: click it
before it vanishes, or lose a life. Around it come bonuses to grab and
traps to leave alone; hits in a row multiply the points; every ten
squares, a new level. Every game earns coins, spent in the shop on room
for more lives and on new kinds of targets.

The title screen's LEGEND page shows every target and what it does.


START
-----

Windows: double-click blink.exe.
Linux:   from a terminal, in this folder: ./blink
         To have it in the applications menu: ./add-to-menu.sh
         (again if you move the folder; --remove takes it away)

Nothing to install: the game runs from this folder, wherever it is.


CONTROLS
--------

Left click         a target, a button
Space              play; a new game after the game over
Esc                pause and resume; back to the menu
S, L, C            the title's shop, legend and credits
Arrows, Enter      choose and press a button, on the title and paused
F11                full screen, and back

The settings, on the title and in the pause, have the volume, the shake,
vsync and full screen.

The game pauses by itself when its window loses the focus.


REQUIREMENTS
------------

A graphics card whose driver supports Vulkan 1.3 (most cards from 2016
on, with an up-to-date driver).

Windows: Windows 10 or 11, 64-bit.
Linux:   x86-64 with glibc 2.35 or newer (Ubuntu 22.04, Debian 12,
         Fedora 36 or later); X11, or Wayland with XWayland; PulseAudio
         or PipeWire for the sounds (without them the game is silent).

If the game does not start, its log says why, blink.log.jsonl:

Windows: %APPDATA%\reborn\blink\logs\
Linux:   ~/.local/share/reborn/blink/logs/


SAVES
-----

The best score, the coins and the items bought are kept in save.json,
the settings in settings.json:

Windows: %APPDATA%\reborn\blink\
Linux:   ~/.local/share/reborn/blink/

Delete that folder to start over.


CREDITS AND LICENSE
-------------------

Made with Reborn Engine. The sounds are CC0, from Freesound: their
authors are listed in CREDITS.md. The game is under the MIT license:
LICENSE.
