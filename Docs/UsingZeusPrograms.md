# The preinstalled programs for Zeus

This is version 1.1\
Edit date 28-Dec-2026\
Add 3dworld documentation.

Zeus comes with programs to write, run, and debug programs, to list and copy text files,
to manage accounts, to rebuild Zeus, a calculator, and a flight simulator.

This document describes each program and all its commands.\
`UsingZeus.md` describes the commands, such as OPEN, LOAD and START, that these programs are used with.

| File | Program | Started by | What it does |
|---|---|---|---|
| 388 ATE | ATE | ATE, then START 0 | Edits a text file at a teletype |
| 378 XTV | TVEDIT | EDIT | Edits a text file at a display console |
| 34 PASS | PASS | PASS, then START 0 | Assembles a text file |
| 705 GOGOL | GOGOL II | LOAD, then START 0 | Compiles a text file |
| 383 XRAID | RAID | RAID5 | Debugs the program in core, from 5000 |
| 381 RAID | RAID | RAID6 | Debugs the program in core, from 6000 |
| 704 CALC | CALC | LOAD, then START 0 | Calculates expressions |
| 703 WISE | WISE | WISE | Calculates with a stack |
| 340 LIST | LIST | LIST | Types a text file on a teletype |
| 77 MERGE | MERGE | MERGE | Adds pages of one text file to another |
| 387 XTXCOPY | TXCOPY | TXCOPY | Copies files, and reads and punches text files |
| 702 ACCT | ACCT | LOAD, then START 0 | Lists and changes the accounts |
| 701 PARTS | PARTS | LOAD, then START 0 | Puts the parts of a debugger or of PASS in the program's file |
| 700 PATCH | PATCH | LOAD, then START 0 | Corrects the addresses in the text files of the system's banks |
| 707 SYSTAPE | SYSTAPE | LOAD, then START 0 | Makes the system tape |
| 706 READDEMO | READDEMO | LOAD, then START 0 | Shows what a display console draws |
| 708 3DWORLD | 3DWORLD | LOAD, then START 0 | Flight simulator on a READ display |

The magic numbers are decimal.\
A program with no command is loaded from its file.

```
LOAD 704 CALC
START 0
```

The installed disk also has four text files owned by GUEST, 500 SAMPLE to try the editors on,
and 501 READDEMO, 502 ACCT, and 503 3DWORLD, the PASS source files for the three programs.

At a teletype type `DUPLEX` first, so that what is typed to a program is shown.
This is not needed for a READ display.

Every program takes `#` or Backspace as the erase character.\
<esc> `S` stops any program and START continues it.

## Naming a file

ATE, PASS, GOGOL, PARTS, PATCH, and SYSTAPE ask for a file.
Answer with the magic number and the name, e.g. `500 SAMPLE`.
A name alone makes a new file and the program types its magic number.
PARTS and PATCH take only files that exist, and SYSTAPE makes a new file only for the tape.

LIST, MERGE and TXCOPY use files the user opened first.

## ATE, the teletype editor

Type `ATE` and `START 0`.\
ATE asks `FILE?`.\
It then types `*` when it is ready for a command.

ATE edits one page at a time and keeps a pointer to a line in it.
A command is a letter with a count in decimal before or after it.
The count is 1 when it is left out.

| Command | What it does |
|---|---|
| n | Moves down n lines and types the line |
| nU | Moves up n lines and types the line |
| nG | Goes to page n, or to the next page without a count |
| nP | Types n lines from the pointer |
| nW | Types 15n lines from the pointer and moves past them |
| nK | Deletes n lines from the pointer, within the page |
| I | Inserts the lines typed next above the pointer, until a line that has only a period |
| M | Puts a page mark above the pointer, and types the number of lines above it on the page |
| StextS | Finds the next line that has the text |
| SS | Finds the next line with the same text again |
| ColdCnewC | Changes the first `old` in the line to `new` |
| F | Finishes the edit and types DONE |

The text after S cannot hold an S, and the text after C cannot hold a C.\
ATE types `?` for a command it cannot do and changes nothing.\
A page mark is typed as `<PAGE>`.

This edit makes a new text file.

```zeus
.ATE
.START 0
FILE?HELLOP
1 is the magic number
*I
BEGIN
< Types hello and a <return>, then stops.
SETTOP 777
ORG 0
GO: LAW MSG
DAC PTR
NEXT: LIO I PTR
TYPE
IDX PTR
SAS [MEND]
JMP NEXT
THOR
JMP GO
PTR: 0
MSG: 31, 26, 35, 35, 40, 73
MEND: 0
END
.
*1U
END
*G1
*3P
BEGIN
< Types hello and a <return>, then stops.
SETTOP 777
*SMSG:S
MSG: 31, 26, 35, 35, 40, 73
*C40, 73C40, 76, 73C
MSG: 31, 26, 35, 35, 40, 76, 73
*F
DONE
```

`ZeusProgramming.md` will show how to assemble and debug it.

## TVEDIT, the display editor

TVEDIT runs only on a READ display console.\
Open the text file on internal file 1 first and type `EDIT`.

```
OPEN 1 500 SAMPLE
EDIT
```

TVEDIT shows its welcome screen.\
Hold the left Alt key and type `o` to edit the open file.

To start a new text file, create the file and open it, then hold the left Alt key and type `n` at
TVEDIT's welcome screen.

```
CREATE NOTES
OPEN 1 magic NOTES
EDIT
```

CREATE types the magic number to use in OPEN.

### The screen

TVEDIT shows a window with the current page.\
A window holds the lines of one disk record at most so a long page takes several windows.

A pointer in the left margin means line mode.\
A pointer between the lines, under a character of the line above, means character mode.

Text typed without the left Alt key goes into the text at the pointer.\
A character typed with the right Alt key held goes in with upper case.

### Commands

A command is a key typed with the left Alt key held.\
A count, n, is digits typed before it with the left Alt key held, and 1 when there are none.

| Key | What it does |
|---|---|
| n Space | Moves the pointer n characters right and enters character mode |
| n Backspace | Moves the pointer n characters left in character mode or n lines up in line mode |
| n <return> | Moves the pointer n lines down within the page |
| n k | Deletes n lines in line mode or n characters in character mode |
| i | Enters insert mode |
| p | Inserts a page mark ahead of the selected line |
| n g | Shows page n or the next page without a count |
| w | Shows a new window that begins with the selected line or the next window when the top line is selected |
| j | Joins the next line to the selected one |
| s | Searches for the character typed next |
| n r | Repeats the key typed next n times |
| f | Finishes the edit |

In insert mode the text goes in a new line above the selected one in line mode
or ahead of the selected character in character mode.
<return> starts a new line, and backspace erases the character to the left.

Any command ends insert mode.

An illegal command draws an error flag across the text.
The next legal command removes it.

### Finishing

Each change goes to the file as it is made but only `f` completes the file.
TVEDIT then types `tvedit ends` and the number of records the text uses.
Leaving TVEDIT any other way loses some of the text.

TVEDIT does not edit a text file that another user has open.
It types `(PROG n)` with that user's number and stops.

## PASS and GOGOL

`ZeusProgramming.md` describes both languages, with examples.

## RAID, the debugger

RAID debugs the program that is in core.
Load the program first, then type `RAID5`.

| Command | RAID is at | The program keeps |
|---|---|---|
| RAID5 | 5000 | 0 to 4777, and 7520 to 7777 except while `$T` loads symbols |
| RAID6 | 6000 | 0 to 5777 |

RAID6 is for a longer program.
It has no P, K, Q or R command, and a program must leave 7520 to 7777 unchanged while it is debugged.

PASS puts a program's literals at 7717 unless SETTOP moves them and `$T` writes over them there.
Give SETTOP an address below 5000 in a program to be debugged with RAID5.

RAID types `?` for any error.

### Expressions

`e` in the tables is an expression.
It is made of octal numbers, names, and `.` for the open location, joined by `+` and `-`.
Two terms with a space between them are added, so `LAC 113` is an instruction.
`n S` gives the low n bits.

Names are the instruction names and the program's own after `$T`.
PASS and GOGOL write the program's names to internal file 3 when it is open.
Open the same file on internal file 3 before typing `$T`.

### Looking and changing

| Typed | What it does |
|---|---|
| e/ or e: | Opens the location e and types its word, in octal and as an instruction |
| / | Opens the location that the open word addresses |
| e <return> | Puts e in the open location, and opens the next |
| e> | Puts e in the open location, and opens the next |
| e< | Puts e in the open location, and opens the one before |
| e <tab> | Puts e in the open location, and types it again |
| [ | Types the open word's address part in octal |
| $+ or $- | Adds e to the open word, or subtracts it |
| $D | Types the open word in decimal |
| $C | Types the open word as three characters |

With no e, <return>, `>`, `<` and <tab> change nothing in the location.

### Commands

A command is `$` and a letter.
A decimal number between them repeats the command, as `$5S`.

| Command | What it does |
|---|---|
| e$G | Runs the program from e, or from the open location |
| e$B | Sets the break at e, or at the open location. There is one break |
| 5000$B | Removes the break. In RAID6 it is `6000$B` |
| e$S | Steps one instruction from e, or from the open location |
| e$X | Executes the instruction e, or the open word, in place. A `jsp` runs its complete routine |
| e$A | Sets AC to e. With no e it types AC |
| e$I | Sets IO, or types it |
| e$F | Sets the program flags, or types them |
| e$L | Sets the lower limit for searches |
| e$U | Sets the upper limit |
| e$M | Sets the mask of the bits that a search compares |
| e$W | Finds the next word equal to e under the mask. With no e the search goes on |
| e$N | Finds the next word not equal to e |
| e$E | Finds the next instruction whose address is e |
| e$Z | Fills the locations between the limits with e |
| $T | Loads the symbols from internal file 3 |
| e$P | Protects the location e, or the open location, at most 16 in decimal |
| e$K | Takes the protection off. With no e it takes off all |
| e$Q | Steps without typing, until the next instruction is a protected location's, then types the last four |
| e$R | Steps without typing, until a step changes a protected location |

`$S`, `$Q` and `$R` do not step over every instruction.
RAID types `?` for one it cannot step.
A character typed stops `$Q` and `$R`.

At a break or after a step RAID types AC, IO and the PS, then opens the next instruction.
The PS is the overflow bit, the extend bit, and the address.

<esc> `S` leaves RAID.
RAID stays in core so START goes back to it.

```zeus
.OPEN 3 2 SYMBOLS
.RAID5

000000 000000 000000
0/ 700012 LAW 12 $TGO/ 700012 LAW 12 MSG/ 000031 $D 25. NEXT$BGO$G
000012 000000 000002
NEXT/ 230011 LIO I PTR $S
000012 000031 000003
NEXT+1/ 721214 IOT 1214 $Sh
000012 000031 000004
NEXT+2/ 440011 IDX PTR 5000$B$Gello!
```

## CALC, the desk calculator

CALC types `>` and reads a line.

| Typed | What it does |
|---|---|
| expression | Types `=` and the value |
| letter=expression | Stores the value in the letter |
| Q | Stops |

An expression has numbers and letters joined by `+`, `-`, `*` and `/`, with parentheses.
A number can have a decimal point and an exponent, 1.5E3.
CALC keeps 8 digits and numbers up to 1E135.
It responds `?` to a line it cannot recognize, to a division by 0, and to a letter with no assigned value.

```zeus
.LOAD 704 CALC
.START 0
>2+3*4
= 14
>1/3
= .33333333
>A=2.5
>A*A
= 6.25
```

## WISE, the stack calculator

WISE has a stack of six registers, twelve storage registers A to L, and R, the last division's remainder.
Each character acts as it is typed and WISE types the bottom register after each command.
The commands work on the bottom register and the one above it.

| Typed | What it does |
|---|---|
| a number | Is pushed on the stack when the next command is typed |
| + - * | Add, subtract and multiply |
| : or the divide sign | Divides the one above by the bottom one |
| / | Divides, with an integer result |
| V | Divides the bottom one by the one above |
| X | Divides so, with an integer result |
| = | Pushes the bottom register again |
| > | Pops the stack |
| ! or the not equal sign | Changes the sign |
| Z | Clears the stack |
| <tab> or _, then A to L | Stores the bottom register |
| A to L, or R | Pushes that register |
| 3 with either button | Pushes pi |

A number can have a decimal point and an exponent after E.
Its minus sign is typed `<`, because `-` subtracts.
WISE keeps 14 digits and an exponent has at most two digits.

At a teletype `%3` is 3 with the left button, so it pushes pi.

```zeus
.WISE; 0
2 3+ 5
10 4: 2.5
17 5/ 3
R 2
12= 12
* 144
```

| Message | Meaning |
|---|---|
| Too many digits | A 15th digit or a third exponent digit was typed. Backspace keeps the number without it and E goes on to the exponent |
| Overflow | The result is too large. Type any character to continue with 0 in the bottom register |
| ? | The character is not a command |

<esc> `S` stops WISE.

## LIST, the lister

LIST types a text file.\
Open the text file on internal file 1 first.

LIST asks for the page to begin at.
It then asks about full pages.
<return> gives sheets of 66 lines, with 3 blank lines at the top and the bottom of each for paper of 11 inches.
`N` types each page at its actual length.
A line longer than 72 columns continues on the next line.

```zeus
.OPEN 1 500 SAMPLE
.LIST
Begin at page      ? 2

Full pages?  Type N if not N

THIS IS PAGE 2. G WITH THE LEFT BUTTON BRINGS IT UP.
LINE 2 OF PAGE 2.
LINE 3 OF PAGE 2.
LINE 4 OF PAGE 2.
LINE 5 OF PAGE 2, THE LAST.
```

| Message | Meaning |
|---|---|
| No such page | The text is shorter. LIST asks again |
| File 1 is not open | OPEN the text file first |
| File 1 is not a text | The file is a binary or empty |
| Text cannot be read | The text file is damaged |

## MERGE

MERGE adds pages of one text file to the end of another.
It stops for the files to be opened.
Open the file to copy from on internal file 3 and the file to add to on internal file 1, then type `T`.
Give the page numbers as a list, such as `1-3,5`.
The pages go in the order of the list.

```zeus
.CREATE PAGES
4 is the magic number
.MERGE

MERGE FROM ___ TO ___

.OPEN 3 500 SAMPLE
.OPEN 1 4 PAGES
.T;Page numbers 2,1
Merged

.T 1
Merge ends
```

`T` adds more pages from another file when internal file 3 is opened again.\
`T 1` ends MERGE.\
A new file on internal file 1 becomes a text file of the pages merged.

## TXCOPY

TXCOPY has four options.

| Option | What it does |
|---|---|
| 1 | Writes the text file on internal file 3 again on file 1 without the unused space that editing leaves |
| 2 | Copies internal file 3, a text or a binary, to file 1 as it is |
| 3 | Punches the text file on internal file 3 on paper tape |
| 4 | Reads such a tape into internal file 1 |

Type the option's number.\
TXCOPY then stops for the files to be opened, and `T` continues it.
What internal file 1 has is lost.

```zeus
.CREATE COPY
5 is the magic number
.TXCOPY;
.....TXCOPY.....
TYPE OPTION NUMBER
1. CLEAN UP BAD TEXT
2. DUPLICATE FILE
3. PUNCH TAPE
4. READ TAPE
2
Option 2 Duplicate file
will copy file 3 into file 1
set files and continue

.OPEN 3 500 SAMPLE
.OPEN 1 5 COPY
.T
Done
```

`T` again asks for another option.
When a file is not correct TXCOPY says so and stops.
Open the correct one and type `T`.

A tape to be read is mounted in the emulator's reader, for example with pdp1central, before `T` is typed.
`UsingPdp1central.md` describes that and how to save what was punched.

## ACCT, the accounts

ACCT lists and changes the accounts, and reports what the accounting file holds.

| Typed | What it does |
|---|---|
| LIST | Types the accounts, each with its charge number, its files and segments, and whether it has a saved program |
| USAGE | Types each account's sessions, console time, and running time |
| USAGE name | Types those of one account |
| ADD charge name | Adds an account |
| REMOVE name | Removes an account and its saved program |
| RENAME name new | Changes an account's name |
| CLEAR | Empties the accounting file, after asking |
| Q | Stops |

```zeus
.LOAD 702 ACCT
.START 0
>LIST
Name          Charge Files Segments World
GUEST         G100     13    15  none
STAFF         S965      0     0  none
...
>USAGE
Name          Charge Entries  Console       Run
GUEST         G100       0     0:00     0:00.000
STAFF         S965       0     0:00     0:00.000
...
0 of 825 entries used
>ADD J001 JONES
Set the test word to 400014
>Q
```

ADD, REMOVE, RENAME and CLEAR need the test word switches set.
Set them to 400000 plus the user number that USER types.
ACCT types the setting it needs when the switches aren't set.
The switches are on the PDP-1's panel, this prevented someone not actually at the computer from changing accounts.

Set them back after the change because that user's programs are privileged while they are set.

- An account is not removed while someone is logged in with it.
- The last account of a charge number is not removed while the charge number owns files.
- The disk holds 32 accounts, and the accounting file 825 entries, both in decimal.

| Message | Meaning |
|---|---|
| Done | The change was made |
| ? | The line is not a command |
| Set the test word to 4000nn | The current setting does not allow the change |
| A name is 1 to 12 letters and digits | The name has another character or is too long |
| A charge number is a letter and 3 digits | The charge number has the wrong format |
| Not on the list | No account has the name |
| Already on the list | An account already has the name |
| It is logged in | Someone is using the account |
| Its charge number owns files | Destroy the files first |
| The list is full | 32 accounts |
| Not emptied | CLEAR was not answered with Y |
| The account list cannot be used | The disk's account list is damaged |
| Disk error | The disk failed |

## PARTS, PATCH, and SYSTAPE

These programs do the steps of rebuilding Zeus that PASS and SAVE cannot.
`RebuildingSTSSonSTSS.md` describes the complete procedure, with the dialog and the messages of each program.

| Program | Asks for | What it does |
|---|---|---|
| PARTS | The file of a debugger or of PASS, then the binary of each part | Puts the parts in the program's file after the code that SAVE put there |
| PATCH | The text file of each bank of the system and the symbols file of each bank that changed | Corrects the addresses in other banks that each text file uses |
| SYSTAPE | The binary of each bank of the system, then the tape file | Writes the system tape to the tape file, or punches it when the answer to `TAPE FILE?` is a return alone |

`zeusdisk get` copies the tape file to the host.

## READDEMO, the display demonstration

READDEMO draws the character set, vectors in multiple directions, the three brightnesses, and the seven character sizes.
Run it at a display console.

```
LOAD 706 READDEMO
START 0
```

Any key stops it.
At a teletype it types a message and stops.

```zeus
.LOAD 706 READDEMO
.START 0
This program needs a display console.
```

Its source, file 501 GUEST READDEMO is written to be an example of a display program.

## 3DWORLD, a flight simulator

3DWORLD is a flight simulator written at Stanford in 1966 for the READ display consoles.
It draws the view from an aircraft above an instrument panel and the keyboard flies it.
The world has a runway, a flagpole, a city, and a highway, all drawn as points.

Run it on a display console.

```
LOAD 708 3DWORLD
START 0
```

The view appears in a few seconds with the aircraft at rest at the near end of the runway.
It updates about once a second.

<esc> `S` stops the flight, and START with no number continues it.\
To begin again with the controls centered, LOAD the program again and type `START 0`.

### The controls

Each control has three actions: increase, decrease, and zero.
The controls ramp up and down in steps, each step increasing or decreasing the effect.

| Action | Pitch | Roll | Yaw | Throttle |
|---|---|---|---|---|
| Increase one step | q, nose down | e, bank left | w, nose left | o, more power |
| Center | a | d | s | l, no power |
| Decrease one step | z, nose up | c, bank right | x, nose right | ., less power |

Press a key once for each step, up to 18 steps on each side of the center.
The first steps are small and the last are very large.

Pitch, roll, and yaw set how fast the aircraft turns, so one `z` raises the nose until `a` is typed.
Centering a control resets the increase/decrease rate but does not reset it to its neutral setting, 

A capital letter or any key that 3DWORLD does not use centers every control and cuts the power.\
The keys `u`, `j`, `m`, `i`, `k`, and `,` are read and have no effect.

### The screen

The cross in the window indicates straight ahead.\
The line from the top of the cross is a streamer that shows the direction of the airflow,\
The instruments are below the window, from left to right.

| Instrument | What it shows |
|---|---|
| Left numbers | The horizontal speed, the vertical speed, and the angle of attack |
| Artificial horizon | The roll and the pitch |
| Middle number | The lift |
| Right numbers | The altitude, the rate of climb, and the airspeed |
| Rate of turn | The yaw rate |
| Compass | The direction of the runway, up when the aircraft is algined with it |

### Taking off

1. Type `o` 18 times for full power.
2. Wait about ten seconds.
   The aircraft leaves the runway with the other controls centered.
3. To climb faster type `z` five times, wait ten seconds, and type `a`.

Type `l` to cut the power and land.\
The aircraft cannot crash, it bounces when it hits the ground.\
The aircraft also turns in place on the ground.

Before taking off, type `w` eight times, wait 18 seconds, and type `s` to see the flagpole.
The city is a little farther to the left.

### The source

File 503 GUEST 3DWORLD is the PASS source, copied from a paper tape from 1966.
Only comments differ from the tape, `->` replaces an arrow, and `!` replaces a character that has no name in Zeus.

PASS assembles it in about five minutes.

```zeus
.PASS
.START 0
SOURCE?503 3DWORLD
BINARY?FLIGHT
1 is the magic number
DONE
```

LOAD that binary by its number and name and START 0 to run it.

The numbers that describe the aircraft are on page 2 of the source, in octal.

| Name | What it sets |
|---|---|
| cdx, cdy, cdz | The drag to the side, up, and ahead |
| cly | The lift |
| lmax | The angle of attack at which the wings stall |
| ll | The lift in level flight |
| m | The mass |
| maxpwr | The most power the engine gives |

The points of the world are on pages 51 and 52.
`INIT{x,z}` puts a point on the ground, and `LINE{n,x,z}` continues from the last point to x,z with n more.
