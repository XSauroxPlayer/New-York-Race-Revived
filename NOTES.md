# New York Race: notes

"New York Race" / "NY Race" (Kalisto, 2001), one CD, six languages. Port goal: runs on Windows 10/11 from a folder, with
nothing installed, at any resolution.

## The disc and the program

- `NYR.exe` lies loose on the disc (14 November 2001, PE time stamp 0x3BF2AA68), not packed; the installer's cabinet
  has an older one (19 October 2001). The port uses the first (`tools/build.py --exe installed` for the other).
- The data are in an InstallShield 6 cabinet (`tools/is6cab.py`); films (Indeo 5, MS ADPCM) and music (WAV) are loose.
  `Ir50_32.dll` comes from the disc's codec installer (`tools/iscab.py`).
- `Data\*.KBF/KIX`: Kalisto's archives. `TRACK13` is not a race but a field of stars.
- Direct3D 8, DirectInput 7, DirectSound, films with DirectShow. Settings in `NYR.ini`, which the port writes at each
  start (`engine.c`); saves in `Save\<name>.dat` and `Save\RECORD`. The game does not make the folder `Save` itself.
- 0x7258AC: 0 in the main menu seen from the taxi (written at 0x40B4C2), 3 at the start and in a race (0x40CE2D).

## The wrapper (wrapper/src -> d3d8.dll)

- `d3d8to9.c`: Direct3D 8 over Direct3D 9. Windows' own d3d8.dll makes the game stop at "DirectX 8 failed to initialize".
- Size: the game's texts have a size in pixels, chosen by the picture's width: at 1280x720 the titles are cut, at
  3440x1440 they are small. So the game always believes its screen has 1080 lines (width by the screen's shape) and
  Direct3D draws at the real size (`display_scale`, `Dev8.scale`). Not in exclusive mode.
- Vertical field of view is constant: wide screens see more at the sides. The menu's taxi was modelled for 4:3 and has
  no sides: there black bars leave 16:10 (`engine_cockpit`, `d_Present`).
- `film.c`: a stand-in for DirectShow's filter graph; Run plays the whole film on the game's device.
- `dinput.c`: keyboard, mouse and one XInput controller, always listed. `registry.c`: nothing goes into the registry.
- The launcher starts the game suspended and sets a bit in its process block: without it, at the first start in a folder,
  Windows' "8 and 16-bit" detector writes a compatibility layer for NYR.exe into the registry.

## Tests

`tools/run_test.ps1 -Tag <name>`: own copy of the game in `scratch/run_<name>` (hard links), a window outside the
screen, muted; several at once are fine. Input events are listed at the top of `test.c`. Direct3D 9 needs the user's
desktop: with the screen saver on or the PC locked the game cannot start ("D3DERR_NOTAVAILABLE").

Times, with a save in `Save` and `1.5:key:esc:300 2.5:key:esc:300` to skip the films:

- load it: `5:pad:a:150 6.5:pad:a:150 8:pad:a:150`; the main menu appears at about 9 s.
- controls page: `11:key:down:150 12.5:key:down:150 14:key:enter:150 16:key:enter:150`.
- single race: `11:pad:a:150 12.5:pad:down:150 14:pad:a:150 16:pad:a:150 18:pad:a:150 20:pad:a:150 22:pad:a:150`;
  the race starts at about 30 s.
- back to the menu from a race: `pad:start`, `pad:up`, `pad:a`, `pad:up`, `pad:a` ("No" is preselected).

`NYR_DUMP=<seconds>` writes one picture's draw calls into the log.
