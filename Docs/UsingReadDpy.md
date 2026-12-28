# Using readdpy

This is version 1.0\
Edit date 28-Dec-2026\
Initial version.

Readdpy is a Philco READ display console for the Stanford PDP-1D STSS system, shown in a window.

It connects to the emulator's Philco READ system, claims one console, and draws what is sent.\
It sends the console's keys from the host's keyboard and its light pen information from the mouse.

Twelve copies of readdpy can connect simultaneosly to STSS.

READ itself, its IOTs and the protocol readdpy speaks are described in `UsingPhilcoREAD.md`.\
READ must be enabled, `philcoread=on` in `pidp1.config`, the default, before readdpy can connect.

## Building

`zeuskit.sh install` builds readdpy and installs it, `zeuskit.sh readdpy` runs it.
It can also be built by itself.

On Linux readdpy needs the SDL3 development files and an installed pidp1-mods.

In `Tools/ReadDpy`:

```
make
make install
```

`make install` copies readdpy to `/opt/pidp1-mods/bin`.

On Windows 11 readdpy is built under MSYS2 UCRT64, as t30dpy is.
Install SDL3 once from a UCRT64 shell.

```
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-pkg-config mingw-w64-ucrt-x86_64-sdl3 make
```

The build also uses two directories of pidp1-mods, `IOTs/PhilcoREAD` and `Tools/T30dpy`,
so a copy of pidp1-mods must be on the machine.
In `Tools/ReadDpy/Win`, run `make` with that copy's directory in `PIDP1`.

```
make PIDP1=/c/pidp1-mods
```

It produces `readdpy.exe`, statically linked, so it runs on any Windows 11 machine.

## Running

**readdpy** *-c console* [*-h host*] [*-p port*] [*-a aperture*] [*-s size*] [*-t tail*] [*-n*]
[*-k*] [*-r renderer*] [*-T script*]

| Option | What it does | Default |
|---|---|---|
| -c console | Identifies the console, 1-12 | none, it must be given |
| -h host | Connects to the emulator on the host | localhost |
| -p port | Connects to the port, the emulator's `philcoport` | 3420 |
| -a aperture | Sets the light pen's aperture in screen units, 1-511 | 17 |
| -s size | Sets the window's width and height in pixels, at least 256 | 1056 |
| -t tail | Sets the seconds the phosphor takes to fade to black, 0.8-2.7 | 1.3 |
| -n | Opens the window without a border | |
| -k | Prints the keyboard map and exits | |
| -r renderer | Uses the SDL renderer named, `opengl`, `opengles2`, `software`, `vulkan`, `gpu` or `auto`, described below | auto |
| -T script | Replays a test script, described below | |

To show consoles 1 and 2 of an emulator on the same machine, run

```
readdpy -c 1 &
readdpy -c 2 &
```

A window taller than the display minus room for the task bar, opens smaller unless `-s` gives
its size explicitly.
The window can be resized, but the image area always keeps its square aspect ratio.

Readdpy exits 2 when the emulator refuses the console with the reason shown.
The console cannot be claimed when another client has claimed it or it does not exist, outside of 1-12.
Readdpy exits with 1 when it cannot connect or when the emulator closes the connection.
It exits with 0 when the window is closed.

### The renderer

readdpy picks its SDL renderer as t30dpy3 does.\
With `-r auto`, the default, it opens the first of `opengl`, `opengles2` and `software` that works.\
Where OpenGL works, on a Pi or a desktop with a graphics driver, that is `opengl`.

SDL's own order tries `vulkan` and `gpu` before `software`.\
Where OpenGL can't be opened, those can land on lavapipe, a Vulkan renderer that draws on the CPU and is far too slow.
It also probe every Vulkan driver installed, and a driver for other hardware can print an error such as:

`TU: error: ... failed to open device`.

With `software`, readdpy prevents SDL from opening a Vulkan renderer.

Any other name given to `-r` opens that renderer and if it can't open, readdpy says so and exits.
With no `-r`, when the SDL_RENDER_DRIVER environment variable is set SDL will use it.
Otherwise SDL's choice is used.

On Windows SDL's choice is used and Direct3D comes first.

## What readdpy shows

The screen is READ's 1024 by 1024 grid with 0 at the center and +Y up.\
A dark border of 16 units surrounds the grid so a character in the first column is clear of
the window's edge.
The default window, 1056 pixels, shows the grid and its border at one pixel per unit.
Readdpy draws the points, the vectors and the characters of each READ pass.
A pass ends when the program's display list blanks every console with a control word for
console 00.

The image of the last pass stays on the screen as long as the program keeps refreshing it.
When the passes stop for more than three frames, the picture fades as the original phosphor did.

The characters are drawn by strokes from the same table the READ IOT uses for light pen detection
so the pen sees a character where readdpy draws it.

Philco's actual stroke table is not known to survive and the shapes are rebuilt from the printed
characters of READ's code table from its documentation.

Every stroke of a picture is drawn the same width at least a pixel and a half.
A window smaller than the default shows the strokes at full brightness, not thinned and dimmed
by the scaling.

The smallest characters are the exception.
Their strokes are drawn thinner where the full width would fill the gaps between them, for example,
in the `m` of size 1.

A character's dot as in the period and the colon is a square twice the stroke's width, or a
grid step of the character's size where that is more, making a lone dot is easy to see.

READ has three brightnesses.
Their ratios are not given in READ's manual, so readdpy draws them at a quarter, a half, and
full before the gamma correction is applied.

### The phosphor

READ's standard CRT was a Thomas Electronics 16M31P-28 with a P28 phosphor (READ Theory and
Operation, Feb 1965, p21, p49).
No published decay curve for P28 has been found.

P28 is a copper-activated zinc-cadmium sulfide, yellow to yellow-green, of medium to long
persistence.
P7's long-persistence layer is the same phosphor, and READ's specification states the
brightness of "a P 7 or P 7 equivalent phosphor" (p10).

Readdpy draws in P7's yellow-green color and fades by P7's curve, the same t30dpy uses, without
P7's blue flash.
The fade rate is assumed from the characteristics.

`-t` lengthens or shortens its decay time.

Every renderer shows the fading.
The renderer does the fading when it has custom blend modes, as OpenGL and Direct3D do.
Otherwise readdpy fades the picture on the CPU with the same curve and color.
SDL's software renderer needs the CPU, the others use the GPU.

## The keyboard

READ's keyboard had 64 keys, one for each code of its key table, and two switches on either side of it.
The host's keys type the characters they show, as on a teletype.
Letters, digits and most punctuation map directly to READ's characters.

A few READ characters are close to an ASCII key and use that key.

| Key | READ character |
|---|---|
| * | The times sign |
| _ | The left arrow |
| . | The center dot |
| ^ | The up arrow |
| ~ | The similar sign |
| ` | The open quote |
| Return | The carriage return, code 73 |
| Tab | The tab, code 71 |
| Esc | The CALL key, code 74 |
| Backspace | The backspace, code 77 |

`#`, `%`, `@` and the backslash type nothing, READ has no such characters.

Upper and lower case are key codes of their own, codes 70 and 72.
Readdpy sends the case code before a character of the other case as needed.
The first character with a case always sends its case key because the console's case is not
known until then.\
Space, tab, return, CALL, and backspace have no case.

The left Alt key and the right Alt key are the left and right switches.
Hold a switch while typing a key and the switch is sent with that key.

A key held down types once, there is no auto-repeat.
READ's keyboard mechanically locked until the program read the key.

### The characters ASCII lacks

The function keys type the rest of READ's characters.
`readdpy -k` prints this table.

The names in the last column are from the THOR User's Manual, which a teletype user types after `@`, e.g. '@ICE'.

| Key | Case and code | Character | Name |
|---|---|---|---|
| F1 | lower 04 | Greater than or equal | |
| F2 | lower 63 | Less than or equal | |
| F3 | lower 54 | Not equal | |
| F4 | lower 07 | Divide | |
| F5 | upper 54 | Right arrow | |
| F6 | upper 04 | Double arrow | |
| F7 | upper 01 | Equivalence | |
| F8 | upper 12 | Element of | EPS |
| F9 | upper 10 | Alpha | ALP |
| F10 | upper 11 | Delta | DEL |
| F11 | upper 13 | Pi | PI |
| F12 | upper 14 | Lambda | LAM |
| Shift F1 | upper 02 | Included in or equal | ICE |
| Shift F2 | upper 03 | Contains | CTS |
| Shift F3 | upper 05 | Inclusion | ICT |
| Shift F4 | upper 55 | Intersection | INT |
| Shift F5 | upper 64 | Union | UN |
| Shift F6 | upper 66 | Logical and | AND |
| Shift F7 | upper 63 | Logical or | OR |
| Shift F8 | upper 60 | Logical not | NOT |
| Shift F9 | upper 57 | For all | FAL |
| Shift F10 | upper 62 | There exists | TEX |
| Shift F11 | upper 76 | Partial | |
| Shift F12 | upper 16 | Star | STR |

### The window's keys

With Ctrl held, a key is for readpy itself and sends nothing to the console.

| Key | What it does |
|---|---|
| Ctrl F | Switches between full screen and windowed |
| Ctrl B | Shows or hides the window's border |
| Ctrl Q | Quits |

## The light pen

The mouse is the light pen, as in t30dpy.\
The pen is on the screen while the left button is held.
In the border the pen is at the nearest place on the grid.

The pen's switch is on while the right button is held.
readdpy sends the pen's location and state to the emulator as they change.
The aperture, `-a`, is how far from the pen in screen units a drawn dot can be seen.

## Test scripts

`-T` replays a script through the window's event queue so its keys and light pen moves are handled
exactly as a person's are.
It is for testing readdpy or scripting a demonstration without needing to actually type and move the mouse.

Each line is one command.
A line starting with `#` is a comment.

| Command | What it does |
|---|---|
| wait ms | Waits the milliseconds before the next line |
| passes n | Waits until n pass commands have arrived since readdpy started |
| key name [shift] [lalt] [ralt] [ctrl] | 'Presses' a key, such as `A`, `Return` or `F1`, with the modifiers listed |
| pen x y | Puts the pen down at the screen at x, y in screen units |
| move x y | Moves the pen on the screen to x, y |
| penup | Moves the pen off the screen |
| switch on, switch off | Turns the pen's switch on or off |
| shot file | Saves the next frame drawn as a BMP file |
| quit | Ends readdpy |

This script waits for an image, saves it, types `a` with the left switch down and touches
the pen to the point at 80, 80.

```
passes 10
shot /tmp/console.bmp
key A lalt
pen 80 80
wait 500
penup
quit
```
