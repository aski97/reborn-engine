SEEDLING
========

A small garden by a road, and a stall that has been shut for years. Hoe,
plant, water, harvest, and sell to who passes by. The money buys other
seeds, better tools, more land, sprinklers that water by themselves.
Nobody loses and nothing ends: play at your own pace.

In English and in Italian: it starts in your system's language, and the
settings have the other.


START
-----

Windows: double-click seedling.exe.
Linux:   from a terminal, in this folder: ./seedling
         To have it in the applications menu: ./add-to-menu.sh
         (again if you move the folder; --remove takes it away)

Nothing to install: the game runs from this folder, wherever it is.


CONTROLS
--------

Arrows, W A S D   walk; a short press only turns
Space             work the cell in front; hold it to go on with the next
                  ones. At the stall and at the shop, open their page
Enter             the same, but choose again: other seeds, what to build
Q, E              the shop's tabs
Esc               pause; close a page
F11               full screen, and back

Menus and pages take the mouse too. The corner at the bottom left says
what Space does. The game pauses by itself when you leave its window:
the settings can turn that off.


REQUIREMENTS
------------

A graphics card whose driver supports Vulkan 1.3 (most cards from 2016
on, with an up-to-date driver).

Windows: Windows 10 or 11, 64-bit.
Linux:   x86-64 with glibc 2.35 or newer (Ubuntu 22.04, Debian 12,
         Fedora 36 or later); X11, or Wayland with XWayland; PulseAudio
         or PipeWire for the sounds (without them the game is silent).

If the game does not start, its log says why, seedling.log.jsonl:

Windows: %APPDATA%\reborn\seedling\logs\
Linux:   ~/.local/share/reborn/seedling/logs/


SAVES
-----

The garden is saved by itself: every minute, at the pause and when you
leave. There is room for three, in save_1.json, save_2.json and
save_3.json; the settings are in settings.json:

Windows: %APPDATA%\reborn\seedling\
Linux:   ~/.local/share/reborn/seedling/

The files whose name has "backup" are copies the game goes back to if a
save is damaged. Delete that folder to start over.


CREDITS AND LICENSE
-------------------

Made with Reborn Engine. The art is made for this game. The sounds and
the music are CC0, from Freesound: their authors are listed in
CREDITS.md. The game is under the MIT license: LICENSE.
