# Using Zeus

This is version 1.2\
Edit date 30-Dec-2026\
Give credit where credit is due.

Zeus is the time-sharing system that ran on Stanford's PDP-1D, recreated on the pidp1-mods emulator.
Up to twenty people can the machine simultaneously, eight on simulated teletypes and
twelve on Philco READ displays.

Each user sees a 4K PDP-1D, with personal and shared files on a disk, and a set of standard programs.
There are tool to write, run and debug new programs.

This document and the ones below cover starting Zeus, using a console, using commands,
writing programs, and the files and messages.

| Document | What it covers |
|---|---|
| `UsingZeusPrograms.md` | The installed programs, the editors, the debugger and the calculators among them |
| `ZeusProgramming.md` | Writing programs under Zeus and on the host, PASS, GOGOL, and the system calls |
| `UsingZeusHostTools.md` | The tools on the host and the host configuration of the disks |
| `UsingReadDpy.md` | The client that shows a READ display console |

## Where Zeus comes from

No copy of Zeus itself is known to survive.
This one is built from the documents for THOR, an earlier version and from various memos and papers.
However, the differences should be minor, Zeus was the documented and cleaned-up-for-real-use version.

The main document is Stanford Time-Sharing Project Memo 39, the THOR User's Manual, August 1966,
cited below as M39 by page.

A great deal of thanks goes to Paul McJones for providing both the original Thor user manual and the
original Tolliver TVEDIT sources, they were invaluable.\
They came from estate of John Allen, given to him personally by John's widow Ruth Davis.

The display consoles follow Philco's READ Theory and Operation, February 1965.

TVEDIT, the display editor, is Tolliver's version from 1970, directly implemented from its printed listing.
"What differs from memo 39", at the end, lists the differences implemented here.

## Setting up

Zeus needs these settings in `pidp1.config`:

| Setting | Value | What it does |
|---|---|---|
| all1D | on | Turns on the PDP-1D's memory protection and clock |
| ibm1301modules | 2 | Gives the IBM 1301 disk two modules |
| ibm1301file | /opt/pidp1-mods/ibm1301m%d | Names the disk's image files, `%d` the module |
| ibm1301format | off | Keeps the images from being formatted |
| ibm1301sbs | 2 | Puts the disk's sbs break on channel 2 |
| philcoread | on | Turns on the display consoles |
| philcoport | 3420 | Sets the port the display consoles connect to |
| ad1port | 1044 | Sets the port fastload uses to boot Zeus |

Most of these are the default settings, use *pdp1central* to easily view and modify them.

The sbs16 setting can be on or off, it is automatically managed.
Zeus uses the drum file, `pdp23drum`, and writes over what it holds, save it first if you need to.

`zeuskit.sh install` puts the disk images in /opt/pidp1-mods. It does not change `pidp1.config`.
`README.md` in the directory that has `zeuskit.sh` describes the installation.

## Starting and stopping

1. Start the emulator, for example with `pdp1control.sh start`.
2. Boot Zeus.

   ```
   bash zeuskit.sh boot
   ```

Load the system tape, `zeussys.rim` using pdp1central, the paper tape reader, or other method of your choice.

Zeus is ready a few seconds later and ready for logins.\
Boot it again after every start of the emulator.\
The disk stores the system and user files, the accounts, and each account's saved program.

To stop Zeus, have every user log out and then stop the emulator.\
A user who is still logged in loses the program in core, but not any files.

## The consoles

Zeus has two kinds of consoles.\
Each has a number which some commands take.

| Console | Numbers | How to connect |
|---|---|---|
| Teletype | 14 to 23, octal | `telnet hostname 2030` |
| Display console | 0 to 13, octal | `readdpy -c 1` to `readdpy -c 12` |

Readdpy names consoles from 1, in decimal, so its console 1 is Zeus's console 0.\
The first telnet session is console 14, the next 15, etc.\
Eight teletypes can be connected, a ninth connection waits until one is free.

A display console has a page display, 15 lines of 42 characters, where commands and messages are shown.\
A longer line continues on the next after a `*`.\
A program can draw its own images in place of the system display.\
`UsingReadDpy.md` describes the display, its keys, and its light pen.

A teletype types 10 characters a second, just as the original did.
Be patient.

### Typing

Commands are typed to the Zeus Interpreter.\
It processes a command and then types a dot, which means it is ready for the next command.

- A command ends with a <return> or a semicolon.
- Several commands can go on one line with a semicolon after each.
- The dot prompt is shown after a line that ends with a return.
- A line holds 63 characters.
- Letters are accepted in either case, but filenames are case-sensitive.
- `#` or *backspace* erases the last character.
  A teletype types `\` for each one erased and a display console erases it.

What is typed to a program does not initially show on a console.
Type `DUPLEX` once after logging in to show it.

### The CALL key

The CALL key is <esc> for both types of console.
It sends one line to the Interpreter while a program runs.\
Press <esc>, type a command and press <return>.
The program continus and does not see the line.

```
>2+3*4
= 14
>1/3
= .33333333
>A=2.5
>A*A
= 6.25
>TIME
run time 7.281 sec, console time 1 min
```

Here <esc> was pressed before `TIME` while the calculator waited for a line, still running.

Esc and `S` stop the program.
After that, everything typed goes to the Interpreter until START runs a new program.

### Characters a teletype lacks

Zeus uses the character set of the display consoles.\
A teletype user types these for the characters a teletype does not have and sees them typed in the same way.

| Typed | Character |
|---|---|
| * | The times sign |
| _ | The left arrow |
| ^ | The up arrow |
| % | The left ALT button, held for the next character |
| ' | The right ALT button, held for the next character |
| @ and a name | A special character from the next table |

| Name | Character | Name | Character |
|---|---|---|---|
| @ALP | Alpha | @LQ | Left quote |
| @AND | Logical and | @NOT | Logical not |
| @CTS | Contains | @OR | Logical or |
| @DEL | Delta | @PI | Pi |
| @EPS | Epsilon | @RQ | Right quote |
| @FAL | For all | @SCM | Similar |
| @ICE | Included in or equal | @STR | Star |
| @ICT | Inclusion | @TEX | There exists |
| @INT | Intersection | @UN | Union |
| @LAM | Lambda | @VBR | Vertical bar |
| @LEQ | Less than or equal | @GEQ | Greater than or equal |

The backslash and the grave accent have no character and are dropped.

## Logging in and out

Log in with a charge number and a name.
There is no password.

```
.LOGIN G100 GUEST
.USER
track 14   consoles 14
.TIME;run time 0.000 sec, console time 0 min
WHERE
pc = 0000   ac = 000000   io = 000000   flags = 00
.DUPLEX
```
Note the use of a semicolon, the command executes but no prompt is given until a return is seen.

The installed disk has two accounts, GUEST with the charge number G100 and STAFF with S965.
`UsingZeusPrograms.md` describes ACCT, which adds others.
`UsingZeusHostTools.md` describes `zeusdisk`, which also does.

A charge number is a letter and three digits and several accounts can have the same one.
It owns the files.

LOGIN restores the program that was in core at the last logout, stopped, with its registers.
START then continues it.

LOGOUT saves the program, closes the files, and releases the console.

```zeus
.LOGOUT
run time 16.076 sec, console time 2 min
```

A lost connection logs its user out in the same way.

## The commands

In the tables below, `o` is an internal file, 1 to 3, and `D S` is a file's magic number in decimal, and its name.\
`01` is an octal number.\
The short form of a command follows "or".\
A command is typed as its complete word or its short form and no other shortening is accepted.

### The session

| Command | What it does |
|---|---|
| LOGIN charge name | Logs in |
| LOGOUT | Saves the program, logs out, and types the time used |
| TIME | Types the running time and the console time since login |
| USER | Types the user number, as `track`, and the consoles the user has open |

### Running a program

| Command | What it does |
|---|---|
| LOAD D S or R D S | Loads a program from its file but does not start it. A running program is stopped first |
| START 01 or T 01 | Starts the program at an address with AC and IO cleared |
| START or T | Continues the program where it stopped |
| STOP or S | Stops the program and releases the paper tape reader and punch |
| WHERE or W | Types the program's PC, AC, IO and flags but does not stop it |
| SAVE 01 02 D S or V 01 02 D S | Saves the locations 01 to 02 in a file as a binary which LOAD can take |

SAVE needs an existing file so use CREATE first.\
The second address must be at least 260 above the first.\
7717 is the highest address saved, `-0` means the same.\
LOAD and SAVE close internal file 2.

```zeus
.CREATE BLOCK
7 is the magic number
.SAVE 0 1000 7 BLOCK
.SAVE 0 100 7 BLOCK
save limit error
```
Here, 100 is smaller than the minimum of 260.

### Files

| Command | What it does |
|---|---|
| CREATE S | Creates a file of one segment and types its magic number |
| OPEN o D S or A o D S | Opens a file on an internal file number, closing one already there |
| CLOSE o or C o | Closes an internal file. Up to three can be named |
| F | Types the internal files that are open, each with its magic number and name |
| FILES | Types the magic number and name of each file owned by the user's charge number |
| RENAME o D S | Gives the file open on o a new name. D is its magic number |
| EXTEND o D n | Adds n segments to the file open on o, 1 to 10 in decimal |
| REDUCE o D n | Takes n segments away |
| PROTECT D S | Protects a file from being written or destroyed |
| PERMIT D S | Takes the protection off |
| KILL D S | Destroys a file that no one has open |

PROTECT and PERMIT open the file on internal file 2 and leave it open there.
Only the file's owner can use them.

```zeus
.CREATE NOTES
1 is the magic number
.OPEN 1 1 NOTES
.F
1 1 NOTES
.EXTEND 1 1 3
.REDUCE 1 1 2
.RENAME 1 1 OLD NOTES
.CLOSE 1
.PROTECT 1 OLD NOTES
.CLOSE 2
.KILL 1 OLD NOTES
illegal request
.PERMIT 1 OLD NOTES
.CLOSE 2
.KILL 1 OLD NOTES
.OPEN 2 777 NOTES
bad magic number
.OPEN 2 500 NOTES
file does not exist
```

### The installed programs

| Command | What it does |
|---|---|
| ATE | Loads the teletype editor. START 0 starts it |
| PASS | Loads the assembler. START 0 starts it |
| RAID5 | Loads the debugger above the program in core, at 5000, and starts it |
| RAID6 | Loads a smaller debugger at 6000 and starts it |
| EDIT | Starts TVEDIT, the display editor, no START needed |
| LIST | Starts the lister |
| MERGE | Starts MERGE, which adds pages of one text file to another |
| TXCOPY | Starts TXCOPY, which copies files and reads and punches text files |
| WISE | Starts the stack calculator |
| LIST90 | Is refused. It printed on Stanford's IBM 7090 line printer |

`UsingZeusPrograms.md` describes these programs and the ones that have no command.

### The octal debugger

| Command | What it does |
|---|---|
| CORE 01 | Selects the 4K bank that the next command looks at, 0 to 7. 4 is the user's own, and LOGIN selects it |
| aaaa; | Types the word at an octal address and opens it |

With a word open, octal digits give it new contents.

| Key | What it does |
|---|---|
| return | Closes the word |
| > | Closes it and opens the next |
| < | Closes it and opens the one before |
| Tab | Closes it and opens the one its last four digits address |
| x | Erases the digits typed |

A word closed with no digits typed keeps its contents.

```zeus
.200; 000000 5>
0201; 000000 7
.200; 000005 >
0201; 000007
.0; 000000 760400
```

Any core can be read.
Only the user's own can be written, core five when the user has it through the `creq` call, and core 7 after ASSIGN.
Esc and `aaaa;` read a word while the program runs.

### The paper tape reader and punch

| Command | What it does |
|---|---|
| READER | Gives the paper tape reader to the user's program |
| PUNCH | Gives it the punch |

One user at a time has each.
STOP and LOGOUT release both.

### More consoles

One user can have several consoles, all bound to the same program.

| Command | What it does |
|---|---|
| NEWCON 01 | Gives the user a console that no one is logged in on |
| RELCON 01 | Releases a console. The last one cannot be released |
| SLAVE 01 | Makes one of the user's consoles a slave. Its CALL key goes to the program |
| UNSLAVE 01 | Ends that |

### The switchboard

The switchboard decides where each keyboard and each program sends its characters.\
A connection can be made only where the permission table allows it.\
After LOGIN a keyboard is connected to its program and the program to its display or teletype.

| Command | What it does |
|---|---|
| DUPLEX | Connects the keyboard to its own display so what is typed to a program shows |
| ALLOW 01 | Lets the keyboard of console 01 type on this display |
| LINK 01 | Connects this keyboard to the display of console 01, which must allow it, and allows 01 to do the same |
| SET L1 L2 01 L3 02 | Makes a connection or a permission |
| RESET L1 L2 01 L3 02 | Takes one away |
| READ L1 L2 01 L3 02 | Types 1 when there is one and 0 when there is not |

| Parameter | Meaning |
|---|---|
| L1 | `S` for the switchboard, `P` for the permission table |
| L2 01 | From `K`, a keyboard, or `P`, a program, and its number |
| L3 02 | To `I`, a program's input, or `O`, a display, and its number |

A program's number is its user's number, as USER types it.

For two users to talk, each types ALLOW with the other's console, and then LINK.
In this one-way example STAFF at console 15 allows console 14, and GUEST links to it.
The first LINK comes too early.

```zeus
.LINK 15
switchboard error
.LINK 15
```

After this, what GUEST types to a program also shows on console 15.
What is typed to the Interpreter does not.

### Core 7

| Command | What it does |
|---|---|
| ASSIGN C 7 | Gives the user's program core 7, a second 4K, cleared |
| RELEASE C 7 | Releases it |

One user at a time has core 7.

## Files

### Magic numbers and names

Each file has a magic number, 1 to 999 in decimal, that no other file has.
Zeus picks the lowest free number when a file is made.
A name has at most 12 characters and spaces inside it count.
Two files can have the same name.

Any user can open, read, and write any file by its number and name.
PROTECT keeps every user from writing it, its owner included, until PERMIT.
A file opened while protected must be opened again after PERMIT to be written unless PERMIT itself opened it.

### Internal files

A program reads and writes files through internal files 1, 2 and 3.\
OPEN connects a named file to one of them and the installed programs use fixed ones.\
At most seven different files can be open in the system.

### Sizes

A file is made of segments of 25 records, in decimal, and a record is 260 words.
CREATE gives one segment, and EXTEND and REDUCE change the number.
The editors and PASS add segments when they need them.
The disk holds 200 files, in decimal.

A new file's first record is zero and its other records hold what the disk last had there.

### Texts and binaries

A text file is divided into pages, at most 84 in decimal, and a line holds at most 120 characters.
ATE and TVEDIT write text filess, and PASS, GOGOL, LIST, MERGE and TXCOPY read them.
A binary is a block of core with its addresses, written by PASS, GOGOL and SAVE and read by LOAD.

## Messages

### From the Interpreter

| Message | Meaning |
|---|---|
| ? | The word is not a command |
| ich | An illegal character, for example a letter in a number |
| illegal request | The command cannot be executed, for example a KILL of an open file |
| Login please | A command was typed before LOGIN |
| Unauthorized account | No account has the charge number and name |
| Console logged in, Logout to release. | LOGIN at a console in use, or NEWCON of one |
| No drum track available for this console. | Too many users are logged in |
| bad internal file number | An internal file is 1, 2 or 3 |
| save format error | An address or the magic number is missing |
| save limit error | The first address is too high, or the second is not 260 above it |
| switchboard error | The permission table does not allow the connection, or the user does not own the console |
| reader busy, punch busy | Another user has it |

### From the file system

| Message | Meaning |
|---|---|
| nnn is the magic number | The number of the file just made |
| bad magic number | No file has the number, or the open file has a different one |
| file does not exist | The file with that number has another name |
| segment number too big | More than 10 segments |
| no disk space | The disk is full |
| create error | The file cannot be made |
| bad module number | The disk's record of the file is damaged |

### From a stopped program

A program that does something illegal is stopped and Zeus types three lines.

```
.START 0
igl halt for user 14
ac = 000000   pc = 0000   io = 000000
instr = 760400
```

| Message | Meaning |
|---|---|
| igl iot | An IOT that is invalid, or a call with a wrong argument |
| igl op | An unused operation code |
| igl mem ref | A reference to core that is not the program's |
| igl halt | A `hlt` instruction |

The number is the user number.
The next lines give AC, the PC, IO and the instruction that stopped the program.

### From the disk

A disk transfer that fails is dropped and the program continues.
Zeus types the record, the internal file, and the reason,in the form:\
`flushed at record no. 5`, `of file 1`, `for reason 57, wbn`.

| Reason | Meaning |
|---|---|
| 17, nwr | The file was protected after the request |
| 43, fnp | The file was closed after the request |
| 53, zbc | No records were asked for |
| 54, dmu | The disk failed |
| 57, wbn | A record past the file's end |

## What differs from memo 39

- LIST90 and the calls for the IBM 7090 are not built, because there is no 7090.
- A teletype is a full console, as in M39 p13.
- The Interpreter types a dot when it is ready.
- SAVE and LOAD leave locations 7720 to 7777 of the user's core as they are.
- MERGE and TXCOPY both start when their commands are typed.
- ASSIGN C 7 and RELEASE C 7 are the commands for core 7, which M39 does not give.
- FILES types each file's magic number and name.
  M39 lists the command as not yet completed, but it is implemented here.
- RAID types on the console.
  THOR's drew on the display.
- GOGOL's `external` declaration is not built.
- The calculator CALC, the account program ACCT and the demonstration READDEMO are new.
- TVEDIT is the version from 1970, whose `j`, `s` and `r` commands M39 does not have.
- M39 leaves some layouts undefined, for example those of TIME, USER and WHERE.
  They are this version's own.
