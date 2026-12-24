# ANetFLIGHT 1.0.1

A flight simulator door game for BBS systems, by StingRay of A-Net Online BBS.

Fly light aircraft over the Saltwind Coast: take off, find your way, and
land. Every landing is graded out of 1000. ANetFLIGHT is a native C door
built on OpenDoors. It runs on any BBS that writes a DOOR32.SYS (or another
standard drop file), on Linux, Raspberry Pi and Windows.

- **A real flight model**: lift, drag, stalls (and a wing that drops),
  flaps, retractable gear, ground effect, fuel, wind, gusts and
  turbulence, crosswinds, and an engine that can quit.
- **Two views**: from the cockpit, with the ground, hills, towns,
  coastline, clouds, fog, rain, runway lights and a PAPI; or from the
  side, with the glide path drawn in for you. Both are drawn in CP437
  half-blocks at 12.5 frames a second.
- **Five airfields** and **three aircraft**: the Pipit 150 trainer, the
  Heron STOL bush plane and the Swift RG tourer.
- **Eight missions**, from a first hop across the bay to a dead-stick
  landing and a night freight run, unlocked one by one.
- **The Daily Challenge**: the same flight and weather for everyone, the
  same day on every BBS.
- **Ranks**: your career is the sum of your best landing on each mission,
  and it takes you from Student Pilot to Ace of the Coast.
- **Free Flight** from any runway in any weather, just for fun.
- **Leaderboards** for every mission, the daily and career, plus
  InterBBS boards through the A-Net Score Hub.

## What's new in 1.0.1

- **A cleaner, steadier picture.** The sky, the haze and the edge of fog
  were drawn with a checkerboard dither that crawled as you flew, and far
  water, shores and fields flickered from one frame to the next. They are
  now solid colours, and each distant pixel takes the colour most of the
  ground under it shares, so the view holds still.
- **Clouds** are white with grey bases, and shrink away with distance
  instead of piling up as grey streaks along the horizon.
- Where two bright colours met in one character (a cloud edge against the
  sky, the yellow wing marks on a cloud), one turned a darker shade that
  wasn't in the picture. That cell now shows one of the two colours.
- The green flight-path marker is drawn solid, in dark green against the
  sky so it stays whole.
- About 40% less data is sent each second, which helps on slow links.

| Document | |
|---|---|
| [docs/INSTALL.md](docs/INSTALL.md) | setting it up on your BBS, InterBBS scores |
| [docs/PLAYING.md](docs/PLAYING.md) | how to fly, the missions, scoring |
| [docs/BUILDING.md](docs/BUILDING.md) | compiling it yourself |

Quick local try: `./anetflight -L` (Windows: `anetflight.exe -L`) in an
80x24 or larger terminal.

ANetFLIGHT uses OpenDoors (https://github.com/RealDeuce/OpenDoors); see
`docs/OPENDOORS-LICENSE.txt` in the release archives.
