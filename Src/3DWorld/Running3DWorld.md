# Running 3DWorld

3DWorld is a flight simulator written at Stanford in 1966 for the Philco READ display consoles
used with the PDP-1 STSS time-sharing system.
It shows the view from a airplane cockpit and an instrument panel
The world has a runway, a flagpole, a cit,y and a highway, all drawn as points.
The keyboard flies the plane.

3DWorld runs under pidp1-STSS, the recreation of that system.

![Gotham City from the air](city.png)

*Gotham City with The Great Highway leaving it at the right.
The images here are plotted from what the program actually sends to the display.*

## The files

| File | What it is |
|---|---|
| 3dworld.rim | The program, ready to put on the Zeus disk |
| 3dworld.txt | The 1966 source with comments added |
| pass66.py | The assembler for the source |
| 3dworld.lst | The listing, with the address, word and source line of every word |

You do not need to build 3DWorld to fly it.

## Installing

Zeus must be installed and the emulator stopped.
`zeusdisk` puts the program on the Zeus disk as file 750, 3DWORLD.
In this directory, run

```sh
ZD="/opt/pidp1-mods/STSS/zeusdisk -d /opt/pidp1-mods/bin/dsk1301"
IMG=/opt/pidp1-mods/ibm1301m%d
$ZD put -m 750 $IMG SYS 3DWORLD 3dworld.rim
```

`UsingZeusHostTools.md`, which comes with STSS, describes `zeusdisk`.
To replace the program after building a new one, delete the old one first.

```sh
$ZD delete $IMG SYS 3DWORLD
```

## Starting

3DWorld needs a readdpy READ display console.
It does not run on a telnet teletype.

1. Start the emulator and boot Zeus.
2. Open a display console with `readdpy -c 1`.
3. Log in.
4. Load the program and start it.

```
LOGIN G100 GUEST
LOAD 750 3DWORLD
START 0
```

The view appears in a few seconds.
The plane is at rest at the near end of the runway.
Two rows of points, the edges of the runway, meet at the horizon.

To stop, press Esc, then type `S` and press Return.
Esc is the console's CALL key.\
`START` with no number continues the flight.\
`START 0` returns the plane to the runway but leaves the controls where they were.\
To start over with the controls centered, load the program again first.

## The controls

Each control has a column of three keys.
The top key moves the control up one step, the middle key centers it, and the bottom key moves it down one step.

| | Pitch | Roll | Yaw | Throttle |
|---|---|---|---|---|
| Up one step | q, nose down | e, bank left | w, nose left | o, more power |
| Center | a | d | s | l, no power |
| Down one step | z, nose up | c, bank right | x, nose right | . , less power |

The keys do not repeat when held.
Press a key once for each step.

**A control stays where you set it.**
Pitch, roll and yaw set how fast the plane turns, not how far.
Press `z` once and the nose keeps rising until you press `a`.

Centering a control stops the the action that control started but does not chnage the state of the plate itself.
To level the wings after a bank, roll back the other way and then center the roll.

**Use lower case.**
A capital letter centers every control, including the throttlem, before it acts.
Turn Caps Lock off.

**Any key not used by the program centers every control.**
The space bar is a quick way to stop a turn, but it also cuts the power.

The keys `u`, `j`, `m`, `i`, `k` and `,` set two more controls that the program reads and never uses.

### How big a step is

Each control has 18 steps on each side of center.
The first steps are small and the last are very large.

| Steps | Turn in one second, in degrees | Throttle |
|---|---|---|
| 1 | 0.2 | 0.2% |
| 3 | 0.4 | 0.4% |
| 5 | 0.9 | 0.8% |
| 8 | 2.7 | 2.3% |
| 10 | 5.4 | 4.7% |
| 13 | 14 | 13% |
| 16 | 43 | 38% |
| 18 | 115 | 100% |

Three to eight steps are enough for pitch, roll and yaw.
The throttle needs all 18 to take off.
Extra presses past 18 do nothing.
Below its center the throttle pushes backwards, not really the way a real one works.

## The screen

![Climbing over the runway](climb.png)

*Climbing over the runway.*

The cross in the window marks straight ahead.
The line that hangs from the top of the cross is a streamer in the air stream.
It moves to the side the plane slips toward, and down as the plane climbs.
This is a classic pilot trick and a clever addition.

The panel is below the window, from left to right.

| Instrument | What it shows |
|---|---|
| Left numbers | The horizontal speed, the vertical speed, and the angle of attack of the wings |
| Artificial horizon | The bar tilts with the roll and moves vertically with the pitch. The marks at its sides are the wings, and the dot is above the side that is tilted up |
| Middle number | The lift |
| Right numbers | The altitude, the rate of climb, and the airspeed |
| Rate of turn | The hand is straight down with no yaw and swings to the side of the yaw |
| Compass | The hand points in the direction the runway runs, it points up when you face along the runway |

The numbers are decimal.
They have no units, but the altitude is the same scale as the world.
The runway is 640 wide and 11,776 long.

The display updates about once a second.
The program sets that rate.
It treats every display interval as the same amount of time.

## Flying

### Taking off

1. Press `o` 18 times.
2. Wait.

The airspeed passes 5,000 in about ten seconds and the plane leaves the runway with no other action needed.
With the controls centered it settles at an airspeed of 5,137 and climbs about 25 a second.

To climb faster, press `z` five times, wait about ten seconds, and press `a`.
The runway drops toward the bottom of the window as you climb.

### Seeing the sights

You can look around before you take off because the plane turns in place on the ground.

- **The flagpole** is near the start, to the left.
  Press `w` eight times, wait 18 seconds, and press `s`.
- **Gotham City** is beyond the flagpole and a little farther left.
  From the flagpole, press `w` eight times, wait three seconds, and press `s`.
  From the ground the city is a row of points on the horizon.
- **The wedge** is to the right of the runway.
  The source calls it a tetrahedron, with a question mark.
  From the start, press `x` eight times, wait 12 seconds, and press `s`.

![The flagpole](flagpole.png)

*The flagpole, with the points of the city along the horizon.*

### Flying to Gotham City

1. Turn toward the city on the ground, as above.
2. Press `o` 18 times.
3. Hold the controls centered.

The streets separate as you climb.
The best view is after about two and a half minutes, above an altitude of 3,000.
From there you can see First Ave, Main Street, Whiskey Gulch, and Third Ave.
The Great Highway starts at the end of Whiskey Gulch, runs around the runway, and comes back to the city.

### Landing

Press `l` to cut the power.
The airspeed drops, the plane climbs for a few seconds, and then falls.
From high up it settles into a descent of about 80 a second with the wings level.

There is no crash.
A plane that reaches the ground bounces then rises at about three quarters of the speed at which it fell.
The runway is only a drawing, you can land anywhere.

## Building

The source is written for a version of PASS, Stanford's assembler, that has macros.
The PASS that comes with Zeus does not have them.
`pass66.py` assembles it on the host.
It needs Python 3 and am1.

```sh
python3 pass66.py 3dworld.txt
am1 3dworld.am1
```

`pass66.py` writes `3dworld.am1`, an am1 source file, and `3dworld.lst`.
It prints `1929 words, no errors`.
When the source has an error, `pass66.py` prints the line number and the reason and writes nothing.
`am1` makes the rim tape, `3dworld.rim`.

### The source

A line in `3dworld.txt` that starts with `<<` was added to explain the program.
Every other line is the 1966 text, with its original spelling.
This command removes the added lines.

```sh
grep -v '^<<' 3dworld.txt > original.txt
```

The comments at the start of `3dworld.txt` describe the layout of the program and how to read the language.
The file is UTF-8 because the Philco character set has characters that ASCII does not.

### Changing the plane

The numbers that describe the plane are on page 2 of the source.
They are octal.

| Name | What it sets |
|---|---|
| cdx, cdy, cdz | The drag to the side, up, and ahead |
| cly | The lift |
| lmax | The angle at which the wings stall |
| ll | The lift in level flight |
| m | The weight |
| maxpwr | The maximum thrust |

`ts`, on page 1, sets the time between pictures in milliseconds.
The program adds up to 100 milliseconds to `ts`.
A lower value makes the plane fly faster because the program moves it the same distance for each frame.

### Changing the world

The world is on page 51 and page 52 of the source.
`INIT{x,z}` puts a point on the ground.
`LINE{n,x,z}` continues from the last point to `x`,`z` with `n` more points.
`3INIT{x,y,z}` and `3LINE{n,x,y,z}` do the same at a height of `y`.

A program can use only addresses through 7717 and the console buffer uses 507 words, octal.
A picture with too many points loses any past the size of the buffer.
