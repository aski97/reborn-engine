ORBIT
=====

A ball bounces inside a ring. Turn the arc along the ring to keep it
in: where the ball hits the arc decides where it goes next. Send it
through the stars: five of them, and the next level begins, faster and,
from the third, with bumpers in the way. Power-ups help; a ball that
gets past the arc costs a life. The legend in the game shows them all.


START
-----

Windows: double-click orbit.exe.
Linux:   from a terminal, in this folder: ./orbit
         To have it in the applications menu: ./add-to-menu.sh
         (again if you move the folder; --remove takes it away)

Nothing to install: the game runs from this folder, wherever it is.


CONTROLS
--------

Left/Right arrows, A/D   turn the arc
Mouse                    the arc turns toward it
Space, Enter             play; a new game after the game over
P, Esc, the pause button pause and resume
L, C                     the legend and the credits, on the title
Esc                      back to the menu, from them and at game over
Arrows, Enter            choose and press a button, in the menus
F11                      full screen, and back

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

Your best score (save.json), the settings (settings.json) and the game's
log are kept here:

Windows: %APPDATA%\reborn\orbit\
Linux:   ~/.local/share/reborn/orbit/

If the game does not start, the log says why: logs/orbit.log.jsonl.


CREDITS AND LICENSE
-------------------

Made with Reborn Engine. Some sounds are CC0, from Freesound: their
authors are listed in CREDITS.md. The game is under the MIT license:
LICENSE.
