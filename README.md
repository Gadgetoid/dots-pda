# Dots for PDAs

[Dots](https://github.com/Gadgetoid/dots-badgeware) for Windows CE handhelds: the Tufty 2350 version's rules, scoring, 52 puzzles and seeded boards, played with a stylus. Seeded codes deal the same boards as the badge and the browser game.

Runs on:

- Casio BE-300 (MIPS, CE 3.0, 240x320), the first target
- HP Jornada 720 and Dell Axim (ARM CE 3.0 build)
- MIPS Pocket PCs such as the Casio EG-800 (MIPS CE 3.0 build)
- greyscale Palm-size PCs such as the Compaq Aero 1520 (MIPS CE 2.11 build)
- Palm Tungsten T3 (Palm OS 5 build)

| | | |
| --- | --- | --- |
| ![A chain of dots, joined up](screenshots/chain.png) | ![A chain popping](screenshots/popping.png) | ![The puzzle picker](screenshots/puzzles.png) |
| ![The seed picker](screenshots/seeded.png) | ![A seeded round's rank](screenshots/rank.png) | ![Light theme with shapes](screenshots/light-shapes.png) |
| ![Compaq Aero 1520, in CERF](screenshots/aero-1520.png) | ![Greyscale chain](screenshots/aero-1520-chain.png) | |

![Landscape, as on the Tufty](screenshots/landscape.png)

![HP Jornada 720](screenshots/jornada-720.png)

The HP Jornada 720 is a screenshot from the real thing, taken with ce-debug, and the greyscale board is the Compaq Aero 1520 ROM running in CERF. The rest are rendered by `make shots`.

## Building

```
make be300      # build/be300/Dots.exe, linked against the BE-300's own exports
make aero       # build/aero/Dots.exe, linked against the Compaq Aero 1520's own exports
make pocketpc   # build/pocketpc/Dots.exe, for MIPS Pocket PC 2000
make packages   # build/Dots.BE-300.cbea, and a CAB, self-installer and zip in build/pocketpc/packages
make cabs       # CE 3.0 CABs for MIPS, SH3 and ARM, and a CE 2.11 Palm-size PC CAB, in build/cabs
make check-mips # checks the MIPS builds for loads and stores the compiler addressed wrongly, see below
make shots      # host build, renders a scripted session to build/shots/portrait
make palm       # build/palm/Dots.prc, for Palm OS 5 on ARM (Tungsten T3)
make palm-probe # the same, showing an alert at each step of starting up
```

| Needs | Setting |
| --- | --- |
| [grimace](https://github.com/grimace-sdk) | `GRIMACE`, default `~/Development/misc/grimace` |
| CEM Porter, for the `.cbea` | `CE_PORTER`, default `~/Development/misc/ce-porter` |
| a host C compiler, for `make shots` | `CC_HOST`, default `cc` |
| grimpalm, for `make palm` | `GRIMPALM`, default `~/Development/misc/grimpalm` |

`make dist` gathers every package into `build/dist`: the `.cbea`, a CAB and a self-installer per target, each target's `Dots.exe` on its own, and `Dots-<version>.zip` with a folder of binaries per device family. Dots.exe needs no other files, so it can be copied and run where CABs aren't supported. `make shots-landscape`, `make shots-vga` and `make shots-grey` render the same session at 320x240 and 480x640. The host run also checks a seeded board against the Python original and exits non-zero if they differ.

## CI

`.github/workflows/build.yml` builds every target on Ubuntu with Grimace, grimpalm, CEM Porter and grimace-sdk/llvm-builds, each pinned (`GRIMACE_REF`, `GRIMPALM_REF`, `CE_PORTER_REF`, `LLVM_BUILDS`), runs `make check-mips`, and uploads `build/dist` as the `dots-packages` artifact, `Dots.prc` included. A published release gets the same files attached. A second job plays the scripted session at every size and uploads the screenshots.

## Playing

Touch a dot and drag through neighbours of the same colour, up, down, left or right. Lift to pop the chain. Dragging back over the chain undoes it. The button at the top right opens the menu.

The arrow keys, Enter and Escape play it the badge's way: arrows move a cursor, Enter starts and pops a chain, Escape opens the menu.

Progress and settings are kept in `Dots.dat` beside the program. Settings > About shows the version.

## Layout

| Folder | |
| --- | --- |
| `core` | the game, in plain C99 with no platform calls: rules, effects, menus, layout, and a software renderer |
| `ce` | the Windows CE front end: a full-screen window over a 16-bit DIB section, stylus and keys |
| `host` | a command-line front end that plays a scripted session and writes PNGs |
| `tools` | generators for the level table, the font table and the icon, and the `.cbea` packager |

`core` draws into an RGB565 buffer and calls out through `core/platform.h` for the time, a seed and saving. Anything with a 16-bit framebuffer and a pen, Palm OS 5 included, needs a new front end and nothing else.

Nothing is sized for one screen. Sizes scale with the short side over 240, and a portrait screen puts the score in a bar across the top while landscape puts it in a column down the right, as on the Tufty.

## Sound

`core/sound.c` is the web build's synthesised sound in integer arithmetic: sine, triangle and square voices with a glide and an exponential envelope, filtered noise for landings, a 3.8 kHz low-pass over the mix and a soft clip. Linking climbs the mode's scale (minor pentatonic, slendro for puzzles, kumoi for seeded boards), each dot pops a step up it, and the menus have a note per row. It renders 16-bit mono at 22,050 Hz.

The CE front end plays it through `waveOut` from its own thread, four 23 ms buffers, sleeping when nothing is sounding. The host build writes the scripted session's audio to `session.wav` beside the screenshots. Settings > Sound turns it off. On the BE-300 it comes out of the headphone jack, not the speaker.

## Greyscale

A display of 4 bits per pixel or fewer plays in greyscale. The front end asks GDI for the depth, renders as usual, and converts each frame into a grey-palette DIB at the screen's own depth through a 64K lookup table (`core/grey.c`).

Colour can't tell the dots apart there, so the greyscale themes, Paper and Ink, use shape alone: triangle up, square, diamond, triangle down and ring, drawn flat in the screen's own greys. Sparks, glows and the frosted menu backdrop are off; a pop leaves a ring and the dot shrinks away.

A device without `SHFullScreen` gets the work area, so the Palm-size PC taskbar stays.

Tested on the Compaq Aero 1520 ROM (Palm-size PC 1.2, 2 bits per pixel) in CERF: launches in about a second, plays, scores and refills.

## Drawing

Everything is anti-aliased by one rasteriser (`core/gfx.c`): polygons in 24.8 fixed point, with exact signed area accumulated per cell and summed along each row. Nonzero for shapes, even-odd for text.

- Dots are baked once per board size and theme, shaded sheen to base to shade, in four sub-pixel phases down the column so a falling dot doesn't step.
- Glows, sparks and the chain's halo are baked radial falloffs, blitted with alpha.
- The chain is drawn live as one shape: a circle per dot and a rod between each pair, filled nonzero so there are no seams.
- Text is Mona Sans, the badge's face, from its `.af` outlines. Each size's glyphs are rasterised on first use and cached.
- The board's background, well and the static half of the HUD are baked into a buffer that is copied in each frame.

Blending is 5-bit alpha on RGB565, two channels at a time.

## MIPS addressing

Grimace's LLVM can split a static's address into one `lui` and several loads whose 16-bit offsets assume the same upper half. Where an offset's low half passes `0x8000`, the upper half should be one more, and the access lands 64 KB short. It hit the 27 KB glyph cache, which read garbage on the BE-300 and faulted on the Aero. Large state is now allocated, and `make check-mips` flags any load or store whose relocation resolves outside its section. It first checks itself against `tools/check_mips_hilo_test.s`, which reproduces the pattern. Fixed upstream in llvm/llvm-project#245716 and in llvm-builds v8, which CI now uses; the allocations stay, and the check still runs. SH3 builds don't have the problem.

## Regenerating

```
make levels DOTS_BADGEWARE=path/to/dots-badgeware
make font
make icon
```

`core/levels_data.c` is generated from the badge's `levels.py`, and `core/font_data.c` from `assets/MonaSans-Medium.af` (printable ASCII only).

## Palm OS

`palm/` is the Palm OS 5 front end, built with grimpalm as ARM code behind a small 68k launcher. Creator `DtsP`, unregistered.

- It closes the input area and hides the status bar (palmOne's API on the Tungsten T3, PalmSource's Pen Input Manager on later devices), runs at 320x480, and lays out again at 320x320 when the slider or the input area button opens it.
- Frames are drawn into a 320x480 bitmap from `BmpCreate` and copied to the screen, or straight to the screen if that fails.
- The 5-way and rocker are the arrow keys and select, the first application button (Date Book on the T3) and the Menu key open the menu, and the other application buttons switch applications as usual.
- Settings and records are saved as application preferences.
- Sound is a 22050 Hz mono stream (11025 Hz averaged if refused) with an ARM-native callback, writing silence when nothing is sounding.
- `palm/icon.png` and `palm/icon-small.png` come from `tools/gen_icon.py`'s artwork (`make palm-icon`).
- The ARM code is about 125 KB, over the 64 KB Palm OS documents for feature memory, but `FtrPtrNew` gives that much on the Tungsten T3 (grimpalm's loader falls back to the dynamic heap where it doesn't). The drawing buffers need about 1 MB of dynamic heap besides; the T3 has about 11 MB free.

## Not done

- The badge's backlight and case light settings are gone; theme, shapes, hints and motion remain.
- The BE-300's hardware buttons aren't mapped beyond the standard arrow, Enter and Escape keys.

Mona Sans is under the SIL Open Font License, `assets/LICENSE-MonaSans`, which ships in both packages.
