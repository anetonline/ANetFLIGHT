# Building ANetFLIGHT

ANetFLIGHT is C99 with CMake, plus a small C++ JPEG XL encoder for the HD
view (`third_party/jxl_tiny`, see its `README.anetflight`). OpenDoors is vendored in
`third_party/OpenDoors` (a copy of
https://github.com/RealDeuce/OpenDoors, commit `bdf152b`, 6.4.0 and later)
and built as part of the project. Earlier versions patched OpenDoors so
Enter worked with one press over telnet; OpenDoors now does that itself.

One fix is applied to it: `patches/opendoors-send-stall.patch`, so a line that
pauses for a second doesn't lose output. Apply it with `git apply` if you swap in
a fresh OpenDoors.

## Everything at once (from Linux)

    util/build_all.sh
    util/make_release.sh 1.2.0

`build_all.sh` builds the four release targets below (skipping any whose
compiler isn't installed); `make_release.sh` strips and packages them, with
the docs, into `releases/anetflight_v1.2.0/`, plus a source archive.

Compilers used, each with its C++ twin (`g++`): `gcc`, `aarch64-linux-gnu-gcc`, `x86_64-w64-mingw32-gcc`,
`i686-w64-mingw32-gcc` (Debian/Ubuntu packages `gcc`,
`g++`, `g++-aarch64-linux-gnu`, `g++-mingw-w64`).

The FreeBSD and macOS programs are built and played by GitHub
(`.github/workflows/build.yml`), which keeps them as the artifacts
`anetflight-freebsd` and `anetflight-macos`. To package them too, before
`make_release.sh`:

    gh run download RUN_ID -n anetflight-freebsd -D build-freebsd
    gh run download RUN_ID -n anetflight-macos -D build-macos
    chmod +x build-freebsd/anetflight build-macos/anetflight

`make_release.sh` prints "skip" for a platform it can't find: a full release
is seven files.

## One target at a time

| Target | Commands |
|---|---|
| Native (development) | `cmake -S . -B build && cmake --build build` |
| Linux x86-64, static | `cmake -S . -B build-static -DCMAKE_EXE_LINKER_FLAGS=-static && cmake --build build-static` |
| Raspberry Pi / ARM64, static | `cmake -S . -B build-pi -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-toolchain.cmake -DCMAKE_EXE_LINKER_FLAGS=-static && cmake --build build-pi` |
| Windows 64-bit | `cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-toolchain.cmake && cmake --build build-win` |
| Windows 32-bit | `cmake -S . -B build-win32 -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-i686-toolchain.cmake && cmake --build build-win32` |

The static Linux builds print a linker warning about `getpwuid` from inside
OpenDoors. It is harmless: OpenDoors only uses it to look up the local user
name in local mode.

## Things that matter

- **Windows must link `OpenDoors::StaticConsole`** (CMakeLists.txt does
  this). With plain `OpenDoors::Static` the program links but OpenDoors
  refuses to start in a console.
- **CP437 glyphs are written as `\xNN` escapes**, never typed as Unicode, so
  the binary sends single CP437 bytes. Every source file is plain ASCII.
  When an escape is followed by a letter A-F or a digit, close the string
  and start a new one (`"\x02" "Down"`), or C reads the letter as part of
  the escape.
- **Input is read with `GETIN_RAW`** and arrow-key escape sequences are
  decoded in `src/term.c`. OpenDoors' own translation mode copies every
  byte that arrives within 250 ms of an ESC into a 10-byte static buffer
  without a bounds check, which an ESC followed by a burst of keys
  overflows. ANetFLIGHT never uses that path.
- All screen output goes through one function (`scr_flush` in
  `src/term.c`), which never sends a bare line feed, never writes the
  bottom-right cell, and never sends a control byte (they become spaces).
- OpenDoors' inactivity timer is turned off (`od_inactivity = 0`); the door
  keeps its own (5 minutes in menus, 10 without a key in flight).

## Test build

    cmake -S . -B build-test -DANF_TESTING=ON && cmake --build build-test

A test build reads three variables from the environment; release builds
ignore them:

| Variable | Effect |
|---|---|
| `ANF_AUTOPILOT=1` | a simple autopilot flies every mission: takeoff, navigation, approach, flare, a gliding approach for Dead Stick |
| `ANF_FAST=1` | no real-time wait, and the screen is drawn every 25th frame |
| `ANF_LOG=file` | one line a second of position, attitude and speed, and how the flight ended |

`tests/play.py PROGRAM` calls the door over a socket as a BBS would, in plain
ANSI and in HD, and hangs up on it. `tests/play.py --land build-test/anetflight`
has the autopilot fly First Hop.

## Source layout

| File | What |
|---|---|
| `src/main.c` | OpenDoors set-up, title screen and every menu: missions and briefings, daily, free flight, leaderboards, help, options, results |
| `src/flight.c` | the missions, the flight loop, the panel (text, or HD gauges), the keys, grading, the test autopilot |
| `src/sim.c` | aircraft and weather, the flight model: lift, drag, thrust, stalls, flaps, gear, ground roll, wind and turbulence, touchdown and crashes |
| `src/world.c` | the Saltwind Coast: terrain, coast, islands, towns, airfields, runway markings, lights |
| `src/view.c` | the cockpit view (ray-cast ground, clouds, fog, lights, PAPI) and the side view, in 16 colors and in full color |
| `src/pilot.c` | pilots, ranks, unlocks, leaderboards |
| `src/scene.c` | the HD view: both views as full pictures, with the painted ground and height caches |
| `src/pic.cc` | RGB pixels to JPEG XL (`third_party/jxl_tiny`) |
| `src/gfx.c` | 80x34 half-block pixel buffer (any color), the HD sprite queue, the 5x7 font |
| `src/ibbs.c` | InterBBS: score outbox, cached boards, `--enroll` / `--sync` (curl on Linux, WinHTTP on Windows), HMAC signing |
| `src/sha256.h` | SHA-256 / HMAC-SHA-256 (from PUMPKO) |
| `src/term.c` | screen buffer, changed-cells-only output (16, 256 or 24-bit), terminal replies, keyboard input, timing, the HD paste layer |
| `src/pad.c` | gamepads and joysticks, as SyncTERM reports them |
| `src/caps.c` | asking the terminal what it is; the display setting; sending and loading the HD art |
| `src/pal.c` | color helpers |
| `src/snd.c` | sound: effects, the engine, wind, tires, the stall horn, music (SyncTERM audio APCs) |
| `src/hd.h`, `src/hd_data.c` | the HD sprite sheets, one for each size of SyncTERM character cell (generated by `tools/make_hd.py`) |
| `src/sfx.h`, `src/sfx_data.c` | the sound files (generated by `tools/make_sfx.py`) |
| `src/music_data.c` | the three music tracks as MIDI files (generated by `tools/make_music.py`) |

## Regenerating the art, the sounds and the music

    python3 tools/make_hd.py       # needs Pillow, cjxl/djxl (libjxl-tools) and the DejaVu fonts
    python3 tools/make_sfx.py      # needs numpy and ffmpeg
    python3 tools/make_music.py

`make_hd.py` draws every HD sprite several times over size and scales it
down, packs them into one sheet for each size of
character cell, and writes each twice: a lossless JPEG XL
(for SyncTERMs built with JPEG XL) and a PPM (for the rest), with a PBM mask
for both. `make_sfx.py` builds every sound from scratch (no
recordings) as FLAC and as WAV; loops are made over exactly their own length
so they repeat without a click. File names carry a hash of the contents, so
a changed file is a new file in every caller's SyncTERM cache. The generated
files are checked in; you only need the tools to change them.
