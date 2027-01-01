<img width="1331" height="951" alt="image" src="https://github.com/user-attachments/assets/e3e96ae4-4c8b-4253-b730-64a4c39a5943" />

<img width="1161" height="772" alt="image" src="https://github.com/user-attachments/assets/62916571-a148-40ce-94f1-4a4eeaa9e958" />

<img width="1228" height="861" alt="image" src="https://github.com/user-attachments/assets/7cfe42c6-472d-4140-b0f7-be9f90844205" />

<img width="1336" height="974" alt="image" src="https://github.com/user-attachments/assets/6a92ee3a-cdb9-4a6d-b4e0-e0b7ed46ef96" />


# ANetFLIGHT 1.2.2

A flight simulator door game for BBS systems, by StingRay of A-Net Online BBS.

Fly light aircraft over the Saltwind Coast: take off, find your way, and
land. Every landing is graded out of 1000. ANetFLIGHT is a native C door
built on OpenDoors. It runs on any BBS that writes a DOOR32.SYS (or another
standard drop file), on Linux, Raspberry Pi,
Windows, FreeBSD and macOS.

- **A real flight model**: lift, drag, stalls (and a wing that drops),
  flaps, retractable gear, ground effect, fuel, wind, gusts and
  turbulence, crosswinds, and an engine that can quit.
- **Two views**: from the cockpit, with the ground, hills, towns,
  coastline, clouds, fog, rain, runway lights and a PAPI; or from the
  side, with the glide path drawn in for you. Both are drawn in CP437
  half-blocks at 12.5 frames a second, in 16, 256 or 24-bit color, and in
  **HD** on SyncTERM 1.10a or newer and RGTerm: the view as a real picture, a panel of
  real gauges, the cowling ahead of you, and the aircraft in detail.
- **Sound** on SyncTERM: the engine, wind, tires, flaps, gear, the stall
  horn, and three original pieces of music.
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

## What's new in 1.2.2

- HD now works in RGTerm too. In SyncTERM 1.10a you can turn it on yourself; Auto
  stays with 24-bit color there, because moving pictures flicker in HD. SyncTERM 2.0
  is as it was.
- A Daily Challenge flown past midnight (UTC) counts for the day it began.
- Fixes for a player who is on two nodes at once: the newest call carries on, and the
  older one says so and stops. Nobody gets locked out.
- On a slow line a caller no longer misses out on HD, sound and music because the
  terminal's answer came late.

## What's new in 1.2.1

- **Windows:** faster for callers. The game no longer draws everything a second time
  in the window on the BBS computer, so that window stays blank during a call.
- If the BBS gave the caller's speed as 0 in DOOR32.SYS, the game ran on the BBS
  computer's own screen and the caller saw nothing. It now goes to the caller.
- Gamepad buttons are named on the screen only while you use the gamepad. Before,
  having one plugged in was enough. Thanks to Deuce, SyncTERM's author, for the report.

## What's new in 1.2.0

- **Gamepads and joysticks**, in the newest SyncTERM 2.0: the stick banks and
  pitches the airplane as far as you push it, the triggers are the throttle.
  Menus work with one too. The keyboard is as it was, and terminals without gamepads
  notice nothing. Thanks to Deuce, SyncTERM's author, for the suggestion.
- The big word after a flight, such as CRASHED, was cut in half. Now you can
  read it.

## What's new in 1.1.3

- **Synchronet sysops can install it with one command**: the package now has an
  `install-xtrn.ini`. See [the install guide](docs/INSTALL.md). Thanks to Rob Swindell for
  suggesting it.

## What's new in 1.1.2

- A line that paused for a second lost the rest of what was on its way: HD could
  switch itself off after a minute of waiting, or the screen was left garbled.
  Now the door waits for the line and carries on.

## What's new in 1.1.1

- **HD in nearly every SyncTERM screen mode**: VGA 80x25, EGA 80x25, 80x28,
  80x43, 80x50, 80x60 and the 132 column modes, as well as 80x25. The scenery
  is drawn at each mode's own size. Before, HD only came on with 8x16
  characters, and in the other modes the door quietly showed 24-bit color
  instead. Thanks to Xbit for finding it.
- Where SyncTERM still can't show HD, Options and the C key now say so, and
  what to change. Options also says when the scenery is drawn in blocks
  because SyncTERM was built without JPEG XL.
- In SyncTERMs built with JPEG XL, the cowling, the aircraft and the gauge
  needles had black boxes around them, and the attitude gauge was dark.
  They are cut out properly now.
- The Windows version tells the score hub its real version number.

## What's new in 1.1.0

- **Full color.** In 256 and 24-bit color the coast is drawn properly: a
  patchwork of fields and hedgerows, forest, red and slate roofs, sand,
  hillsides lit by the sun or in shade, a sky that deepens overhead with the
  sun in it, soft clouds with gray bases, and haze that fades the distance
  instead of a wall of fog. The side view and the title are in color too.
  The 16-color look is unchanged.
- **HD scenery** on SyncTERM 1.10a or newer and RGTerm: outside, every screen pixel is drawn, not
  half a character. Hedgerows, crops, woods, villages, surf, marked and
  numbered runways, hills in sun and shade, and proper clouds.
- **FreeBSD and macOS versions.**
- The door starts when the path to DOOR32.SYS is longer than 59 characters.
- The PAPI and the threshold lights showed for the wrong end of the runway:
  on the right, and red on a perfect approach. They are now on the left,
  two white and two red on the glide path, with a green threshold.
- **HD** on SyncTERM 1.10a or newer and RGTerm: the panel becomes a row of real gauges -
  airspeed with your aircraft's own arcs, attitude, altimeter, climb, a
  compass that points to your runway, the approach needles and RPM - with
  the exact numbers beside them. A painted cowling sits ahead of you in
  the cockpit, the side view and the briefings show the aircraft in detail,
  and a good landing earns its wings. The art is sent once and SyncTERM
  keeps it.
- **Sound.** Where SyncTERM can load sound files: the engine and propeller
  rising with the power, the wind growing with your speed, tires rolling
  on the runway and a chirp at touchdown (a thump if it's hard), flaps and
  gear motors, the stall horn, warning beeps, a cough when the engine
  quits, and the crash. Elsewhere on SyncTERM, synthesized stand-ins, or
  beeps on old versions. All made from scratch.
- **Music** on SyncTERM 2.0 and RGTerm: three original pieces - "Saltwind" for the
  menus, "Over the Bay" playing quietly under the engine, and "Wheels Down"
  for a good landing - looping without a gap.
- **Options** (O; Settings is now part of it): colors, sound, engine,
  music, the pitch keys and the flight-path marker, kept per pilot. The
  title shows your display, and **C** changes it on the title and in
  flight.
- **Your terminal is asked what it is**, and only a terminal that says it
  can is sent color, graphics or sound. A plain ANSI terminal gets exactly
  what it did before.
- **Starts in its own folder** (Mystic starts doors from the BBS's folder),
  and the fixed-up DOOR32.SYS copy now lives in a private temporary folder.
- A caller hanging up at the wrong moment could kill the door before it
  saved (a broken-pipe signal from inside OpenDoors); it is now ordinary
  lost carrier.
- **OpenDoors updated** to the current RealDeuce/OpenDoors (6.4.0 and
  later), which fixes the telnet Enter key itself.
- The in-flight key lines fit the screen again, and a promotion to
  Instrument Pilot no longer reads "a Instrument Pilot".
- American spelling throughout the game and its documents.

## What's new in 1.0.1

- **A cleaner, steadier picture.** The sky, the haze and the edge of fog
  were drawn with a checkerboard dither that crawled as you flew, and far
  water, shores and fields flickered from one frame to the next. They are
  now solid colors, and each distant pixel takes the color most of the
  ground under it shares, so the view holds still.
- **Clouds** are white with gray bases, and shrink away with distance
  instead of piling up as gray streaks along the horizon.
- Where two bright colors met in one character (a cloud edge against the
  sky, the yellow wing marks on a cloud), one turned a darker shade that
  wasn't in the picture. That cell now shows one of the two colors.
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

## License

ANetFLIGHT is released under the MIT license, copyright (c) 2026 Jerry Reed
(StingRay): see [LICENSE](LICENSE).

The third-party code in `third_party/` keeps its own licenses.

ANetFLIGHT uses OpenDoors (https://github.com/RealDeuce/OpenDoors); see
`docs/OPENDOORS-LICENSE.txt` in the release archives.
