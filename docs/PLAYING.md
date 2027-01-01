# Playing ANetFLIGHT

## The controls

You fly by **attitude**, like a real pilot: the arrow keys set where the
nose points and how far the wings are banked, and the airplane holds that
until you change it.

| Key | In the air | On the ground |
|---|---|---|
| Down / Up | nose up / nose down, a degree per press | raise the nose for takeoff |
| Left / Right | bank (5 degrees per press) | steer |
| Space | roll the wings level | |
| A or + / Z or - | more power / less power | |
| F / R | flaps down / flaps up (three notches) | |
| G | gear up / down (Swift only) | |
| B | | brakes on / off |
| V | cockpit or side view | |
| H | flight-path marker on / off | |
| C | change the display: 16, 256, 24-bit or HD | the same |
| T | speed up time (x2, x4, x8) in the cruise | |
| P | pause | |
| Q | abandon the flight (asks first) | |

Up arrow lowers the nose, like pushing a stick. If you'd rather have it the
other way round, swap it under **Options** on the title screen.

### With a gamepad

Plug in a gamepad or a joystick (it takes the newest SyncTERM 2.0). It works
in the menus too: A chooses, B goes back.

| Gamepad | |
|---|---|
| Left stick, left / right | bank as far as you push it; let go and the wings level |
| Left stick, back / forward | nose up / nose down (Options swaps it) |
| Right / left trigger | more power / less power |
| RB / LB | flaps down / flaps up |
| A | brakes |
| B | gear |
| X | wings level |
| Y | cockpit or side view |
| Press the right / left stick | speed up time / flight-path marker |
| Start, Back | pause, abandon the flight |

## How an airplane flies

- **Pitch sets your speed.** Nose down and you speed up; nose up and you
  slow down.
- **Power sets your climb.** More power climbs, less power descends.
- **Too slow, or the nose too high, and the wing stalls.** The speed turns
  red, a warning appears, a wing drops and you sink. Lower the nose at
  once and add power; you'll fly out of it if you have the height.
- **Bank to turn.** The steeper the bank, the faster the turn, and the more
  you need the nose up to hold your height. Level the wings (Space) to
  stop turning.
- **Flaps** let you fly slower and descend more steeply: use them for
  landing (and a notch for a short takeoff). Don't use them above the
  "flaps below" speed in the briefing.
- **Wind** blows you off your line. In a crosswind, point the nose a
  little into the wind to keep your track straight (crabbing). The wheels
  straighten up when they touch.

## Taking off

Full power (A, several presses), keep straight with Left/Right. At the
"rotate" speed in the briefing, raise the nose a few degrees (Down arrow)
and the airplane flies itself off the runway. Climb at a gentle angle and
keep the speed up.

## The panel

| | |
|---|---|
| SPEED | airspeed in knots; green is safe, red is close to a stall |
| ALT / AGL | height above the sea / above the ground below you, in feet |
| CLIMB | feet per minute |
| HDG | the way the nose points, in degrees (090 is east) |
| POWER, FLAPS, GEAR, BRAKES, FUEL | what they say |
| WIND | where it blows from, its speed, and any gusts (G) |
| » | the runway you're heading for, and how far it is |
| ALIGN | left or right of the runway's center line |
| GLIDE | above (HI) or below (LO) the glide path |

Far from the runway, the line instead shows its bearing and which way to
turn.

### The HD panel

In HD the panel is a row of real gauges, with the exact
numbers in a read-out beside them:

| Gauge | |
|---|---|
| Airspeed | knots, with this aircraft's arcs: white where the flaps may be down, green for normal flying, yellow for smooth air only, the red line never to pass |
| Attitude | the horizon and your bank and pitch against the little orange aircraft |
| Altimeter | the long needle hundreds of feet, the short one thousands |
| Climb | hundreds of feet a minute, up or down |
| Compass | the way the nose points; the yellow mark on the rim is the way to the runway |
| Approach | two needles for the runway ahead: fly toward them. The upright one is the center line, the level one the glide path; both centered is right on it |
| RPM | the engine |

## Options, display and sound

Press **O** on the title screen. The top line names your terminal and what
it can do.

- **Colors**: Auto, 16, 256, 24-bit or HD. With 256 or 24-bit colors the
  coast is drawn in full color: a patchwork of fields with hedgerows, forest,
  towns with red and slate roofs, sunlit and shaded hillsides, a sky that
  deepens overhead with the sun in it, soft-edged clouds, and haze that
  fades the distance instead of a hard wall. **HD** (SyncTERM 1.10a
  or newer running in a window, or RGTerm) adds the cowling ahead of you, the
  gauges, the aircraft in detail in the side view and the briefing, and a
  few more touches. The first time, the art is sent once (about 400 KB) and
  SyncTERM keeps it. *Auto* uses the most your terminal says it can show.
- **Sound**, **Engine**, **Music** (SyncTERM): the engine and propeller,
  rising with the power; the wind, louder the faster you go; tires
  rolling on the runway and the chirp at touchdown; flaps and gear motors;
  the stall horn; warnings; and three pieces of music (the menus, a quiet
  cruise under the engine, a tune for a good landing). SyncTERMs that can
  load sound files get the full set (sent once, about 360 KB); others get
  synthesized stand-ins, or simple beeps on old versions. Any of it can be
  switched off; the choices are kept.

Press **C** on the title screen or in flight to change the display.

HD works in SyncTERM's PC screen modes: 80x25 (also LCD, VGA and EGA 80x25),
80x28 up to 80x60, and the 132 column ones. **80x25** fills the window best.
SyncTERM keeps the mode separately for each BBS: edit the BBS's entry in its
directory (F2) and set Screen Mode there. Where HD isn't possible, Options
says what to change.

The smooth view outside also needs a SyncTERM built with JPEG XL, which is an
optional part of it. Without that, the gauges and the aircraft are in HD and
the scenery is drawn in blocks; Options says so.

## Slow connection?

16 colors sends the least: about 10 KB/s while flying. 256 colors is about
three times that and 24-bit seven or eight times (60-80 KB/s), because
every shade of the sky and the haze is its own color. HD sends whole pictures: usually 100-220 KB/s,
and on a slower line it sends softer pictures, and fewer, by itself.

## Landing

1. Line up with the runway a few kilometers out, so ALIGN is centered.
2. Flaps down, and slow to the **approach speed** in the briefing.
3. Come down the **glide path**: 3 degrees at most airfields, 6 at Cedar
   Ridge. Keep GLIDE centered with **power**, and the speed steady with
   **pitch**. The **PAPI** lights left of the runway show two white and
   two red when you're on it; all white is too high, all red too low. In
   the side view (V) the glide path is drawn as a yellow line.
4. Over the runway: power off and raise the nose a touch (the **flare**),
   and let it settle onto the wheels.
5. Brakes on (B) and stop on the runway.

The green marker in the cockpit view (H turns it on and off) shows where
you're actually going: put it on the runway's near end.

## Scoring

Every landing is graded out of 1000:

| | Points | for |
|---|---|---|
| Smoothness | 300 | a gentle touchdown: 100 feet a minute or less for full marks |
| Touchdown zone | 200 | touching down 60-350 meters past the threshold |
| Center line | 150 | close to the middle of the runway |
| Lined up | 100 | wheels pointing down the runway |
| Stopped | 100 | coming to a stop on the runway |
| Approach and speed | 150 | a steady approach on the glide path, at the right speed |

A landing at the wrong airfield, or before you've flown the circuit in
Pattern Work, scores nothing. Neither does a crash. A field landing only
counts in Dead Stick.

Your **career** is the sum of your best score on each mission, so flying
one again can only help. It earns ranks:

| Career points | Rank |
|---|---|
| 0 | Student Pilot |
| 1+ | Solo Student |
| 1,500 | Private Pilot |
| 3,000 | Instrument Pilot |
| 4,500 | Commercial Pilot |
| 5,500 | Bush Pilot |
| 6,500 | Captain |
| 7,500 | Ace of the Coast |

## The Saltwind Coast

| Airfield | Runway | Notes |
|---|---|---|
| HPT Harbor Point | 09/27, 1400 m | home, on the coast; lights and PAPI |
| GUL Gull Island | 09/27, 800 m | an island in Gull Bay; lights and PAPI |
| SLT Saltmarsh | 09/27, 1100 m | among the marshes to the east; lights and PAPI |
| CDR Cedar Ridge | 09/27, 550 m | a shelf in the hills, 2,773 ft up, past a high ridge; no lights |
| PAL Port Alder | 09/27, 1600 m | the big field far to the west; lights and PAPI |

## The aircraft

| | Rotate | Approach | Flaps below | Never exceed | |
|---|---|---|---|---|---|
| Pipit 150 | 52 kt | 62 kt | 85 kt | 145 kt | a slow, forgiving trainer |
| Heron STOL | 45 kt | 55 kt | 90 kt | 150 kt | a bush plane with huge flaps, for short strips |
| Swift RG | 70 kt | 80 kt | 110 kt | 200 kt | fast and slippery, with retractable gear |

Each mission gives you the right airplane. For Free Flight the Heron
unlocks after mission 4 and the Swift after mission 6.

## The missions

Each one unlocks when you've landed the one before it.

1. **First Hop** - Harbor Point to Gull Island, in calm air.
2. **Pattern Work** - a circuit: up to 900 feet, out 2 km and back to land
   at Harbor Point.
3. **Crosswind at Saltmarsh** - an approach with the wind across the
   runway.
4. **Cedar Ridge Mail** - over the ridge, through the pass, and down
   steeply onto a short strip in the Heron.
5. **Fog at Port Alder** - low cloud and poor visibility: fly the needles.
6. **Night Freight** - Harbor Point to Saltmarsh in the Swift, in the dark.
7. **Dead Stick** - the engine stops over Gull Bay. Glide to a runway, or
   at least to dry land.
8. **Storm Run** - rain, low cloud, turbulence and a gusty crosswind, back
   into Harbor Point in the Swift.

## Daily Challenge

One flight a day, with its own weather, the same for everyone and on every
BBS on the score hub. Fly it as often as you like: your best landing
counts.

## Free Flight

Pick any runway end, a weather preset and an unlocked airplane, and fly
wherever you like. Landings are graded, but nothing goes on the boards.

## HD in SyncTERM 1.10

In SyncTERM 1.10 moving pictures flicker in HD, so Auto stays with 24-bit color
there. You can still pick HD yourself. SyncTERM 2.0 and RGTerm show it smoothly.
