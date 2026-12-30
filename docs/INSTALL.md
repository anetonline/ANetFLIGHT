# Installing ANetFLIGHT

## 1. Copy the files

Unpack the archive for your system into a folder of its own, for example
`/sbbs/xtrn/anetflight/` (Linux, FreeBSD, macOS) or `C:\sbbs\xtrn\anetflight\` (Windows).

| Archive | Use on |
|---|---|
| `anetflight_v1.2.1_linux-x64-static.tar.gz` | 64-bit Linux (any distribution - no libraries needed) |
| `anetflight_v1.2.1_linux-arm64-pi.tar.gz` | Raspberry Pi 3 or newer running 64-bit Raspberry Pi OS, other ARM64 Linux |
| `anetflight_v1.2.1_win64.zip` | 64-bit Windows |
| `anetflight_v1.2.1_win32.zip` | 32-bit Windows, or if the 64-bit one won't start |
| `anetflight_v1.2.1_freebsd-x64.tar.gz` | 64-bit FreeBSD 14 or newer (no libraries needed) |
| `anetflight_v1.2.1_macos.tar.gz` | macOS 11 or newer, Apple silicon or Intel |

Except on Windows, make sure the program is executable: `chmod +x anetflight`.

The macOS program isn't signed with an Apple developer certificate. If macOS
refuses to open it after a download, run this once in its folder:
`xattr -d com.apple.quarantine anetflight`.

The door must be started **in its own folder** (the "start-up directory").
It creates a `data/` folder there for pilots and leaderboards; the BBS user
the door runs as needs write access to it.

## 2. Add it to your BBS

ANetFLIGHT reads a **DOOR32.SYS** drop file and talks to the caller's
socket through it. Pass the drop file with `-D`.

### Synchronet

**The quick way:** put the files in `xtrn/anetflight`, go to Synchronet's `exec`
directory and run (`./jsexec` on Linux and other Unix systems)

    jsexec install-xtrn.js ../xtrn/anetflight

or, as sysop while online, `;exec ?install-xtrn ../xtrn/anetflight`. It reads the
door's `install-xtrn.ini`, asks which section you want it in, and adds it with
the settings below. If ANetFLIGHT is already on your menu you don't need this:
just replace the program.

**By hand**, in SCFG > External Programs > Online Programs:

| Setting | Value |
|---|---|
| Name | `ANetFLIGHT` |
| Internal Code | `ANETFLT` |
| Start-up Directory | `../xtrn/anetflight` |
| Command Line | `anetflight%. -D %f` |
| Multiple Concurrent Users | Yes |
| Native Executable/Script | Yes |
| BBS Drop File Type | DOOR32.SYS |
| Place Drop File In | Node Directory |

Synchronet turns `%.` into `.exe` on Windows and into nothing elsewhere.

Either way Synchronet runs a native door works: with the caller's socket
named in DOOR32.SYS, or with the door's standard input/output connected to
the caller (DOOR32.SYS then says comm type 0, handle -1, and ANetFLIGHT
uses stdio). Leave "Pause After Execution" off.

### Mystic

Menu command `D3` (DOOR32 door), data:
`/mystic/doors/anetflight/anetflight -D %Pdoor32.sys` (Windows:
`anetflight.exe -D %Pdoor32.sys`) with the door's folder as the working
directory.

### ENiGMA 1/2

```
anetflight: {
    module: abracadabra
    config: {
        name: ANetFLIGHT
        dropFileType: DOOR32
        cmd: /path/to/anetflight/anetflight
        args: [ "-D", "{dropFilePath}" ]
        cwd: /path/to/anetflight
        io: stdio
    }
}
```

It has to be `io: stdio`: with `io: socket`, callers see a blank screen.

### Other BBS software

Anything that writes DOOR32.SYS (or another drop file OpenDoors reads:
DOOR.SYS, DORINFO1.DEF, CHAIN.TXT, SFDOORS.DAT, ...) will work. Point `-D`
at the drop file. Some systems write DOOR32.SYS with comm type 2 and handle
-1 to mean "use standard input/output"; ANetFLIGHT recognizes that and uses
stdio instead of a socket.

## 3. Try it locally

    ./anetflight -L          (Windows: anetflight.exe -L)

starts a local session in your own terminal (an 80x24 or larger window).

## Pilots and leaderboards

Everything lives in `data/` and is shared by every node:

- `data/pilots/` - one small text file per pilot: best score on each
  mission, career points, today's Daily Challenge best, settings.
- `data/boards/` - the top 15 on each mission, the career board and one
  board per Daily Challenge day.

Pilots are known by their BBS alias. A caller who drops mid-flight loses
only that flight; everything before it is kept.

## InterBBS score sharing (optional)

ANetFLIGHT can share scores with other BBSes through the A-Net Score Hub,
https://scores.a-net.online (the same hub PUMPKO and ANetRACE use). Two
InterBBS boards appear under Leaders -> I: **career points** and the
**best Daily Challenge landing**, with each pilot's BBS beside their name.

**Turn it on** from the door's folder, once:

    ./anetflight --enroll "Your BBS Name"     (Windows: anetflight.exe --enroll "Your BBS Name")

Use the same 1-20 character BBS name you use everywhere else. This
registers your BBS with the hub and saves a private credential in
`hub/sync.json` (Linux: readable only by you). That's all. Never publish
or share that file.

- **Already enrolled for PUMPKO or ANetRACE?** The hub won't enroll the
  same BBS name twice. Copy that game's `hub/sync.json` into ANetFLIGHT's
  `hub/` folder and change `"game"` to `"anetflight"`; the same identity
  works for every game.
- **Turn it off:** delete `hub/sync.json`. Nothing is sent without it.

**How scores travel.** When a pilot's career goes up, or they beat their
own Daily Challenge score, the door appends a line to
`data/interbbs-outbox.tsv`. When a caller enters and leaves the door,
`anetflight --sync` runs in the background: it sends anything new, signed
with your credential, and downloads fresh InterBBS boards. A checkpoint
(`data/interbbs-sync.cursor`) only moves on once the hub has accepted a
score, so a dropped connection or a hub outage just means the next sync
sends it, and nothing can be counted twice. You can also run
`./anetflight --sync` from cron or the Windows Task Scheduler.

**Requirements.** Linux and Raspberry Pi: `curl` (for HTTPS, using the
system's certificate store). FreeBSD: `pkg install curl`, and if you run
`--sync` from cron, make sure the crontab's `PATH` includes `/usr/local/bin`.
macOS: nothing extra (`curl` is included). Windows: nothing extra (it uses WinHTTP;
Windows 7 needs TLS 1.2 enabled and current root certificates).

**Diagnostics:** `./anetflight --sync` prints what happened;
`./anetflight --interbbs-test` only refreshes the boards (sends nothing).
Background syncs print nowhere, so the result of the last one is kept in
`data/interbbs-sync.log`.

The two boards travel as the hub's "story" (career points) and "daily"
(best Daily Challenge landing) boards. The Daily Challenge follows the UTC
calendar, so every BBS on the hub flies the same one on the same day.

## Requirements and notes

- Callers need an ANSI terminal of at least 80x24 with the CP437 character
  set (SyncTERM, NetRunner, Mystic/ENiGMA web clients, PuTTY with
  CP437...). Callers without ANSI are told so and can still choose to try.
- ANetFLIGHT sends only the screen cells that change. In 16 colors that is
  usually 10-25 KB/s while flying at 12.5 frames a second; 256 colors about
  30 KB/s, 24-bit 60-80 KB/s, HD 100-220 KB/s. Far less in the menus. HD
  adjusts itself: a slow line gets softer pictures and fewer of them (about
  7 a second at 45 KB/s), never a backlog.
- HD draws and compresses each picture on the BBS machine: expect about
  half of one processor core, and up to 60 MB of memory, per HD caller in
  flight. A machine that can't keep up drops to half-size pictures by
  itself. The other displays cost next to nothing.
- SyncTERM callers get more: 256 and 24-bit color, HD graphics (SyncTERM
  2.0), sound and music. The door asks the terminal what it can do and sends
  these only to a terminal that says yes; every other terminal gets plain
  ANSI and nothing else. The HD art (about 400 KB), the sounds (about
  360 KB) and the music go into SyncTERM's cache for your BBS on the first
  visit, so they are sent once, not every call.
- The caller's time limit is enforced by OpenDoors. ANetFLIGHT keeps its
  own idle timers instead of OpenDoors' (a long glide with hands off the
  keys isn't idleness): 5 minutes in the menus, and a flight ends after 10
  minutes without a key.
- Several callers can fly at once; they meet on the leaderboards and the
  Daily Challenge.
