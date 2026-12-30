# New York Race Revived

*[Leggi in italiano](README.it.md)*

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/xsauroxplayer)

![A race in the Shopping Mall](docs/screenshot.png)

**New York Race** (Kalisto, 2001), the flying taxi races inspired by the film *The Fifth Element*, now runs on
Windows 10 and 11 from a folder, at any resolution and with an Xbox controller. Menus in English, French, German,
Italian, Spanish and Portuguese.

The original program stays unchanged: this project gives it a `d3d8.dll`, which Windows loads from the game's folder,
and a small launcher to choose the language.

## Play

1. Download `New-York-Race-Revived.zip` from the [Releases](../../releases) page and extract it.
2. Run `NewYorkRace\NYRaceRevived.exe`, choose the language and press the start button.

No installation, no CD, no administrator rights. Saves, settings and log stay in the game's folder.

| Action | Keyboard | Xbox controller |
| --- | --- | --- |
| Steer | left and right arrows | left stick or directional pad |
| Accelerate | S | A or RT |
| Brake | X | B or LT |
| Go up, go down | down arrow, up arrow | left stick or directional pad |
| Slide left, right | A, D | LB, RB or right stick |
| Slide up, down | W, Z | right stick |
| Use the bonus | Space | X |
| Change view, rear view | Tab, C | Y, right stick click |
| Horn | J | |
| Confirm, cancel in the menus | Enter, Esc | A, B |
| Pause | Esc | Start |

The keys can be changed in the game (Options, Controls), the controller's buttons in `NYRaceRevived.ini`. The
controller can be connected at any time. Space, Enter or Esc skips a film.

## What it fixes

- **It starts.** On today's Windows the game stops at "DirectX 8 failed to initialize". Its Direct3D 8 is now made with
  Direct3D 9.
- **Any resolution.** The picture has the monitor's own size and shape, wide screens included, without changing the
  screen mode. The texts keep the same size on every screen; on wide screens the taxi of the main menu, which has no
  sides, stays in the middle.
- **Picture.** Antialiasing and anisotropic filtering.
- **Films.** They play again: Windows no longer has their codec (Indeo 5), which here comes with the game.
- **Controller.** Xbox controllers work in the menus and in the race.
- **Saves.** The game did not save if its `Save` folder was missing; now the folder is made at the start.

Races between several PCs (the *Multiplayer* menu) have not been tested.

## Settings

`NYRaceRevived.ini`, beside the game (open it with Notepad):

| Section | Key | Values (default first) | Effect |
| --- | --- | --- | --- |
| `[game]` | `language` | `English`, `French`, `German`, `Italian`, `Spanish`, `Portuguese` | the launcher writes it |
| `[game]` | `quality` | `2`, `1`, `0` | detail: high, medium, low |
| `[display]` | `mode` | `borderless`, `window`, `exclusive` | full screen, window, or the display's own full screen mode |
| `[display]` | `width`, `height` | `0`, a size | window and exclusive only; 0 = automatic |
| `[display]` | `antialiasing` | `4`, `0`, `2`, `8` | smoother edges |
| `[display]` | `anisotropy` | `16` ... `1` | sharper textures at a distance (1 = off) |
| `[display]` | `vsync` | `1`, `0` | wait for the screen |
| `[display]` | `max_fps` | `0`, a number | limit of pictures per second (0 = none) |
| `[controller]` | | | the buttons, listed in the file |
| `[launcher]` | `ask` | `1`, `0` | 0 starts the game at once (hold Shift to choose again) |
| `[port]` | `log` | `1`, `0`, `2` | `NYRaceRevived.log`: normal, off, detailed |

## Building

You need Python 3 (with `capstone` only for the analysis tools), 7-Zip and Visual Studio 2022 with C++. The game is not
in this repository: `tools\build.py` reads an image of the original CD (one disc, six languages; the one used here is
674,891,776 bytes, SHA-256 `0173f24da234a5a9a07fd1bf7dd00cb61884e0ef0f7e92217bbad7e9eba5cd02`).

```
pwsh -File tools/make_dist.ps1 -Iso "path\to\disc.iso"
```

It writes `dist\NewYorkRace\` and `dist\New-York-Race-Revived.zip`. For development, `python tools\build.py` (with the
image in `iso\NY_RACE.iso`) makes `game\` and `build.bat` puts the DLL and the launcher there.

| Path | Content |
| --- | --- |
| `wrapper\src\` | the sources of `d3d8.dll` (C): `main.c` start-up and hooks, `d3d8to9.c` Direct3D 8, `display.c` window and size, `engine.c` the game's settings, `film.c` films, `dinput.c` keyboard, mouse and controller, `registry.c`, `test.c` automatic tests |
| `wrapper\NYRaceRevived.ini` | the default settings |
| `launcher\` | the launcher (C) |
| `tools\` | `build.py`, `make_dist.ps1`, `run_test.ps1` (automatic tests), scripts to analyse the game |
| `NOTES.md` | how the game and the port work |

## Testing

`tools/run_test.ps1` runs the game in a window outside the screen, muted, sends it input at given seconds and saves its
pictures. From the start to the first menu, a picture every second:

```
pwsh -File tools/run_test.ps1 -Tag a -Seconds 8 -Frames 1 -Events "1.5:key:esc:300 2.5:key:esc:300"
```

More in `NOTES.md`.

## License

The code in this repository is under the [MIT license](LICENSE). New York Race and its data belong to their rights
holders.

## Support

This project is free. If you find it useful, you can [buy me a coffee on Ko-fi](https://ko-fi.com/xsauroxplayer).
