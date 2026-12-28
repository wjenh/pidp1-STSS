# Using the Philco READ display system

This is version 1.0\
Edit date 28-Dec-2026\
Initial version.

The Stanford PDP-1 drove twelve Philco display consoles through the READ display system.
Each console had a screen, a keyboard with two switches, one on either side of it, and a light pen.
This IOT recreates what the PDP-1's programs saw, the display device connected via the 131M data
channel, the display controller, the keyboard multiplexer, and the light pens.

The consoles themselves are display clients that connect to the emulator over TCP, one client
per console, see *UsingReadDpy.md*.

What each operation does follows Philco's READ Theory and Operation, February 1965, cited below by page.
Numbers are octal where READ's are, for IOT codes, character codes, consoles and break channels.

## Turning READ on

READ shares devices 36 and 46 with the IBM 1301 disk's 131D data channel, as it did at
Stanford, so READ is part of the disk's IOT, `IOT_10`.
`IOT_37` is an alias of `IOT_10` for the keyboards.

READ is on by default. Set `philcoread=off` in `pidp1.config` to turn it off.\
With `philcoread=off`, the IOTs that READ adds to devices 36 and 46 do nothing,\
`rkb` leaves IO as 0 and no client can connect.

| Setting | What it does | Default |
|---|---|---|
| philcoread | Turns READ on | on |
| philcoport | The TCP port the display clients connect to | 3420 |

Both are read when the IOT loads and again at a reload and take effect at the next start.

The light pens and the keyboards signal the program by sequence breaks on channels 3 and 11.
These channels need the 16-channel break system, `sbs16=on`.

## The IOTs

| Name | Code | What it does |
|---|---|---|
| swm+5000 | 725546 | Stops the channel and sets its word count from IO bits 6-17, one more than the words to move |
| sim | 720346 | Sets the channel's address from IO bits 2-17 and starts the transfer |
| rlm | 720036 | Returns the channel's state in IO |
| rkb | 720037 | Returns the next key in IO and clears it |

None of them skip or wait, and none change AC.

A transfer moves a display list from core to the display controller.\
Give `swm+5000` first, then `sim` with the list's address.\
A count of 1 moves nothing and a count of 0 moves 07777, a full bank.\
The controller takes each word as it needs it as the timing below shows.\
The CPU timing is not affected.

**rlm** leaves the channel's state in IO.
Bit 0, 400000, is 1 when the channel is idle.\
Bits 2-17 are the location counter, the address of the next word the channel will fetch.\
The channel holds one word ahead of the word being drawn, so while a list is drawn the counter
is two words past it.\
A transfer that reaches an address above 37777 stops there, as on the original (p62).

**rkb** leaves the next key in IO, or 0 when no key is waiting.

| Bits | Mask | Meaning |
|---|---|---|
| 6-9 | 007400 | The keyboard, 1-14 |
| 10 | 000200 | The left switch was down |
| 11 | 000100 | The right switch was down |
| 12-17 | 000077 | The key's code |

## The display list

The words of a list are control words, vector words, and typewriter words.\
A control word switches the controller between vector mode and typewriter mode.\
The positioning registers X and Y are 10-bit one's complement values from -511 to +511 with
0 at the center of the screen, as for the Type 30 display.\
Each register adds in straight binary and drops the overflow.\
A vector that runs off one edge wraps to the other (p37, p58).

### Control words

A word whose bits 0-5 are 74 is a control word in either mode (p56).

| Bits | Field | Meaning |
|---|---|---|
| 0-5 | 74 | Identifies a control word |
| 6-10 | Console | 00 blanks every console, 01-14 adds that console to those intensified |
| 11-13 | Size | The character size, 1-7, 1 the smallest |
| 14-15 | Mode | 2 typewriter, 3 vector |
| 16-17 | Brightness | 1-3, 3 the brightest |

A field of 0 leaves its setting unchanged as do modes 0 and 1 and consoles 20-37.\
Console 00 ends a pass of the display list and turns every console's crt 'beam' off.\
A program starts each pass with console 00, then adds the consoles that display the pass.\
A control word takes 1.6 us.

### Vector words

In vector mode bits 0-1 give a word's type.

**Type 1**, bits 0-1 00, 01 or 10, moves the current display coordinates by a signed amount on each axis.

| Bits | Meaning |
|---|---|
| 0-1 | 00 draws a line, 01 draws a point at the end, 10 moves without drawing |
| 2 | 1 when dX is negative |
| 3-9 | The magnitude of dX, 0-177 |
| 10 | 1 when dY is negative |
| 11-17 | The magnitude of dY, 0-177 |

A type 1 word takes 10(D + 2)/6 us, where D is the top three bits of the larger magnitude,
and 5 us when D is 0 (p39).

**Type 2**, bits 0-1 11, sets the current position.

| Bits | Meaning |
|---|---|
| 3-8 | The top six bits of X |
| 9 | 1 to set X |
| 10-15 | The top six bits of Y |
| 16 | 1 to set Y |

An axis set by a type 2 word has its low four bits cleared.
A type 2 word takes 18 us.

### Typewriter words

In typewriter mode each word holds three 6-bit codes, the first in bits 0-5.
A character code draws its character at the current location and moves the location one space to the right.

| Code | Meaning | Time |
|---|---|---|
| 00 | Space | 1.6 us |
| 70 | Upper case | 1.6 us |
| 71 | Tab, one space | 8 us |
| 72 | Lower case | 1.6 us |
| 73 | Carriage return, X to -511 and Y down one line | 18 us |
| 74 | Call, one space, in the second or third place only | 8 us |
| 77 | Nothing | 1.6 us |

A character takes 1.3 us plus 0.33 microseconds for each stroke of its shape.\
The case is lower when the pdp-1 starts and stays set until a case code changes it.\
The character codes are the original Philco codes (Table 5-1, p65-66).

The size sets the character spacing and the line spacing.

| Size | Characters per line | Lines per screen |
|---|---|---|
| 1 | 127 | 63 |
| 2 | 85 | 31 |
| 3 | 63 | 31 |
| 4 | 42 | 15 |
| 5 | 31 | 15 |
| 6 | 21 | 7 |
| 7 | 15 | 7 |

A space at a size moves X by 1024 divided by the characters per line, and a line moves Y down by
1024 divided by the lines per screen.

The strokes for the characters were designed for this recreation.
Philco's stroke table is not known to survive, but the stokes used are likely the same.

## The keyboards

A key a client sends is presented to the program 5 ms after it arrives with a break on
channel 11.
When keys wait from more than one keyboard the lowest-numbered keyboard goes first.\
After `rkb` reads a keyboard that keyboard is locked for 18 ms, so its next key comes 23 ms
after the read at the earliest (p31, p60-61).\
Each keyboard can buffer up to 64 keys and a key that arrives when the keyboard is full is lost.

## The light pens

A client tells READ where its console's pen is when the pen is on the screen and whether
its switch is down.
Two `cks` bits give the pen status.

| Bit | Mask | Name | Meaning |
|---|---|---|---|
| 15 | 000004 | LPS1 | A pen is on its screen, pen down |
| 14 | 000010 | LPS2 | A pen switch was down when its console was added |

**LPS1** is set when a point, a line, or a character is drawn within a pen's aperture
and the pen is on the screen of a console being intensified.

Setting LPS1 gives a break on channel 3.\
LPS1 stays set and no other pen sets it again until a control word for console 00 is sent.\
A program that wants to know which console saw a point draws each console's targets in its
part of the display list.

**LPS2** is set when a control word adds a console while the pen switch of an intensified
console is down (p33).
A control word for console 00 clears both bits.

## The clients

A client connects to `philcoport` and claims a console.
It is then sent what is drawn while its console is intensified and sends its console's
keys and pen location back.

Up to 16 clients can connect at once and each can claim one console.\
The display client is readdpy, described in `UsingReadDpy.md`.
Neither t30dpy nor t30dpy3 can be used, the protocols are completely different.

Every message is a type word followed by a fixed number of words.\
Each word is a 32-bit signed integer, least significant byte first.\
Positions are screen units from -511 to +511, X increasing to the right and Y increasing
upward.

### What a client sends

| Type | Name | Word 1 | Word 2 | Word 3 | Word 4 |
|---|---|---|---|---|---|
| 1 | CLAIM | The console, 1-12 | | | |
| 2 | KEY | The code, 0-77 octal | 1 when the left switch is down | 1 when the right switch is down | |
| 3 | PEN | X | Y | The flags | The aperture in screen units |

The PEN flags are 1 when the pen sees a point, plus 2 when its switch is down.

- A client sends CLAIM first.
- KEY and PEN sent before an accepted CLAIM are ignored.
- A PEN with an aperture outside 1-511 gets 17.
- A message of any other type closes the connection.
- A client that disconnects frees its console.

### What a client is sent

| Type | Name | Words after the type |
|---|---|---|
| 401 octal, 257 | ACCEPT | The console |
| 402 octal, 258 | REFUSE | The reason, 1 when the console is taken and 2 when there is no such console |
| 421 octal, 273 | POINT | X, Y and the brightness, 1-3 |
| 422 octal, 274 | VECTOR | X and Y of the start, X and Y of the end, and the brightness |
| 423 octal, 275 | CHAR | X, Y, the code, the case, the size and the brightness |
| 424 octal, 276 | PASS | None |

A CHAR's case is 1 for upper and 0 for lower, and its size is 1-7.\
After REFUSE the connection is closed.\
A line moved without drawing is not sent.\
CHAR gives the position before the character, the lower left corner of the
character's cell on its base line.\
The client draws the character's shape from the table in `IOTs/PhilcoREAD/readglyphs.h`.\
Each shape is a list of strokes on a grid 4 steps wide and 6 high above the base line with
descenders 2 steps below it, starting at the lower left corner of the cell.\
One grid step at size n is `readUnit16[n]` sixteenths of a screen unit.

PASS is sent when a control word for console 00 ends a pass on which the console was intensified.\
A client shows what it received since the last PASS, and keeps showing it until the next PASS.

A client that cannot keep up loses whole messages rather than slowing the emulator.\
Set `TCP_NODELAY` on a client's socket so a KEY and a PEN sent together arrive together.

## An example

This program draws a line, a point, and two characters on console 1, then waits for the
channel to finish.

```
Draw on console 1
100/
go, lio [10]                // seven words, plus one
    iot 5546                // swm+5000
    lio [list]
    iot 346                 // sim
wait, iot 36                // rlm
    spi i                   // idle when bit 0 is set
    jmp wait
    hlt

list, 740000                // console 00, the end of the last pass
    740237                  // console 1, size 1, vector mode, brightness 3
    604422                  // type 2, X and Y to 100 octal
    010000                  // a line 20 octal to the right
    200020                  // a point 20 octal up
    744050                  // typewriter mode, size 2
    702223                  // upper case, A, B

constants
start go
```
