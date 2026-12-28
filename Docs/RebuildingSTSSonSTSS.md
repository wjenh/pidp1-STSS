# Rebuilding STSS on STSS

This is version 1.0\
Edit date 28-Dec-2026\
Initial version.

Zeus can assemble its programs and itself.\
This document describes how to do that at a console and how to start Zeus from the system tape it made.

`UsingZeus.md` describes the commands used here, `ZeusProgramming.md` describes PASS,
and `UsingZeusHostTools.md` describes `zeusdisk`.

## What it does

PASS assembles every program on the disk and assembles each bank of the system from a text file.\
Three more programs do what SAVE cannot.

| File | Program | What it does |
|---|---|---|
| 34 PASS | PASS | Assembles a text file into a binary |
| 701 PARTS | PARTS | Puts the parts of a debugger or of PASS in the program's file |
| 700 PATCH | PATCH | Gives the texts of the system's banks each other's addresses |
| 707 SYSTAPE | SYSTAPE | Makes the system tape from the binaries of the banks |

Two steps remain on the host.

- The sources of Zeus are am1 sources, the host makes the PASS text files from them.
- `zeusdisk` puts the text files on the disk and copies the new system tape from the disk.

The disk itself is not rebuilt.
`zeusdisk make` makes an empty disk, and `UsingZeusHostTools.md` describes it.

## Before starting

Any part can be done separately.\
One program takes a few minutes.\
Everything takes about an hour, the system alone takes about 20 minutes of that.

The examples use these shell variables, with Zeus in `~/zeus`.

```sh
ZEUSSRC=~/zeus/Src
ZD="/opt/pidp1-mods/STSS/zeusdisk -d /opt/pidp1-mods/bin/dsk1301"
IMG=/opt/pidp1-mods/ibm1301m%d
```

Stop the emulator and copy the disk images and the system tape.
These copies are the backup if a new program or the new system does not work.
The /opt/pidp1-mods/Disk directory also contains the originals from the install as STSS0 and STSS1.

```sh
mkdir -p ~/zeusbackup
cd /opt/pidp1-mods
cp ibm1301m0 ibm1301m1 STSS/zeussys.rim ~/zeusbackup
```

**IMPORTANT!** `zeuskit.sh install` replaces the disk and the system tape with the prebuilt ones.

PASS, `zeusdisk`, and the sources must be from the same release.
A disk from an earlier release can have an older PASS but none of the other three programs.
With the emulator stopped, these commands build the four programs and `zeusdisk` and install them.
`delete` prints an error for a file that is not found.

```sh
make -C $ZEUSSRC zeusdisk programs
cp $ZEUSSRC/zeusdisk /opt/pidp1-mods/STSS
for p in PASS PARTS PATCH SYSTAPE; do
    $ZD delete $IMG SYS $p || true
done
$ZD put -m 34 $IMG SYS PASS $ZEUSSRC/build/zeuspass.rim
$ZD put -m 701 $IMG SYS PARTS $ZEUSSRC/build/zeusparts.rim
$ZD put -m 700 $IMG SYS PATCH $ZEUSSRC/build/zeuspatch.rim
$ZD put -m 707 $IMG SYS SYSTAPE $ZEUSSRC/build/zeussystape.rim
```

## The source files on the host

`make texts` makes the text source file for each program and for each bank of the debuggers, PASS, and the system.
`make tvtext` makes the source text file for TVEDIT.

```sh
make -C $ZEUSSRC texts tvtext
```

Stop the emulator and put the text files on the disk.
These commands give each file a fixed magic number which the rest of this document uses.
GUEST's charge number, G100, owns the files here.

```sh
cd $ZEUSSRC/build
n=801
for p in list calc wise merge txcopy edit gogol parts patch systape; do
    $ZD put -t -m $n $IMG G100 zeus$p text/zeus$p.txt
    n=$((n+1))
done
$ZD put -t -m 811 $IMG G100 zeustv zeustv.txt
for k in 0 1 2 3 4; do
    $ZD put -t -m 82$k $IMG G100 zeusddt$k text/raid5/bank$k.txt
done
for k in 0 1 2 3 4 5; do
    $ZD put -t -m 83$k $IMG G100 zeusraid$k text/raid6/bank$k.txt
done
for k in 0 1 2 3 4 5 6 7; do
    $ZD put -t -m 84$k $IMG G100 zeuspass$k text/pass/bank$k.txt
done
for k in 0 1 2 3 5 6 7; do
    $ZD put -t -m 90$k $IMG G100 zeussys$k text/sys/bank$k.txt
done
for k in 10 11 12; do
    $ZD put -t -m 9$k $IMG G100 zeussys$k text/sys/bank$k.txt
done
```

The names are in upper case on the disk.
The text files for READDEMO, ACCT, and 3DWORLD, 501 to 503, are already on the installed disk.

To put a newer text file on the disk, delete the old one first.

```sh
$ZD delete $IMG G100 ZEUSLIST
$ZD put -t -m 801 $IMG G100 ZEUSLIST text/zeuslist.txt
```

Start the emulator and boot Zeus when the files are in place.

## A program

Log in as GUEST and type `DUPLEX` at a teletype.
These commands assemble LIST.

```zeus
.PASS
.START 0
SOURCE?801 ZEUSLIST
BINARY?LISTB
1 is the magic number
DONE
```

A name alone at `BINARY?` makes a new file.
To assemble the same program again, give the number and name of its binary and PASS will write over it.

Zeus gives a new file the lowest free magic number when one is not given.
The numbers of the binaries in this document are those of a disk with no other user files
and can be different on another disk.

Load the binary and save it in the installed program's file.

```zeus
.LOAD 1 LISTB
.SAVE 0 7717 340 LIST
```

The next `LIST` command loads the new program.
A user who has the old one in core keeps it until the next load.

The other programs are done the same way.
The time is that of the assembly.

| Text file | Save command | Time |
|---|---|---|
| 801 ZEUSLIST | SAVE 0 7717 340 LIST | 1 minute |
| 802 ZEUSCALC | SAVE 0 7717 704 CALC | 2 minutes |
| 803 ZEUSWISE | SAVE 0 7717 703 WISE | 1.5 minutes |
| 804 ZEUSMERGE | SAVE 0 7717 77 MERGE | 1.5 minutes |
| 805 ZEUSTXCOPY | SAVE 0 7717 387 XTXCOPY | 1.5 minutes |
| 806 ZEUSEDIT | SAVE 0 7717 388 ATE | 3.5 minutes |
| 807 ZEUSGOGOL | SAVE 0 7717 705 GOGOL | 3.5 minutes |
| 808 ZEUSPARTS | SAVE 0 7717 701 PARTS | 1 minute |
| 809 ZEUSPATCH | SAVE 0 7717 700 PATCH | 2 minutes |
| 810 ZEUSSYSTAPE | SAVE 0 7717 707 SYSTAPE | 2 minutes |
| 811 ZEUSTV | SAVE 0 7717 378 XTV | 4 minutes |
| 501 READDEMO | SAVE 0 7717 706 READDEMO | 10 seconds |
| 502 ACCT | SAVE 0 7717 702 ACCT | 2 minutes |
| 503 3DWORLD | SAVE 0 7717 708 3DWORLD | 5 minutes |

The order does not matter.
PASS is in several parts, and "PASS" below describes how to rebuild it.
Rebuild PASS first if the new PASS is to assemble the others.

PASS types an error as a code, a page and a line.
Do not save a program that had an error.

## The debuggers

Each debugger is a block and several parts.
The block is the code that is in core with the user's program.
The debugger reads a part from its file when a command needs the part.
SAVE writes the block, and PARTS then puts the parts after the block.

RAID6 has a block and five parts.
Assemble the block first.

```zeus
.PASS
.START 0
SOURCE?830 ZEUSRAID0
BINARY?RAIDB0
2 is the magic number
DONE
```

Assemble 831 ZEUSRAID1 to 835 ZEUSRAID5 the same way, into RAIDB1 to RAIDB5.
Save the block, then start PARTS and give it each part.

```zeus
.LOAD 2 RAIDB0
.SAVE 6000 7500 381 RAID
.LOAD 701 PARTS
.START 0
PROGRAM?381 RAID
PART?3 RAIDB1
PART 1 IS IN
PART?4 RAIDB2
PART 2 IS IN
PART?5 RAIDB3
PART 3 IS IN
PART?6 RAIDB4
PART 4 IS IN
PART?7 RAIDB5
PART 5 IS IN
PART?
DONE
```

A return alone at `PART?` ends PARTS.
The parts can be given in any order.

No one should use the debugger between the SAVE and `DONE`.
A debugger in core reads its parts from the file and until `DONE` it types `?` for a command.

RAID5 is built the same way with these files and addresses.

| Debugger | Block | Parts | Save command |
|---|---|---|---|
| RAID5 | 820 ZEUSDDT0 | 821 ZEUSDDT1 to 824 ZEUSDDT4 | SAVE 5000 7241 383 XRAID |
| RAID6 | 830 ZEUSRAID0 | 831 ZEUSRAID1 to 835 ZEUSRAID5 | SAVE 6000 7500 381 RAID |

A block takes about 1.5 minutes to assemble, a part takes about 20 seconds.

The addresses are those of the block's first and last words.
They can change when the source of the debugger is changed.
The first number that `zeusdisk get` writes for the block's binary is its first address and the second is its last.

## PASS

PASS has a block and seven parts.
Assemble all eight text files, 840 ZEUSPASS0 to 847 ZEUSPASS7, before saving anything.
The PASS on the disk cannot run again until it has its new parts.

```zeus
.PASS
.START 0
SOURCE?840 ZEUSPASS0
BINARY?PASSB0
8 is the magic number
DONE
```

Assemble the others the same way, into PASSB1 to PASSB7.
The block takes about 6 minutes to assemble and a part takes about 20 seconds.
Save the block, then start PARTS and give it each part.

```zeus
.LOAD 8 PASSB0
.SAVE 0 7717 34 PASS
.LOAD 701 PARTS
.START 0
PROGRAM?34 PASS
PART?9 PASSB1
PART 1 IS IN
PART?10 PASSB2
PART 2 IS IN
PART?11 PASSB3
PART 3 IS IN
PART?12 PASSB4
PART 4 IS IN
PART?13 PASSB5
PART 5 IS IN
PART?14 PASSB6
PART 6 IS IN
PART?15 PASSB7
PART 7 IS IN
PART?
DONE
```

No one should use PASS between the SAVE and `DONE`.
Until `DONE` PASS types `NO PARTS` and stops.

## The system

The system is ten banks of core, each with a text file.
Assemble each one with PASS.
This is bank 11.

```zeus
.PASS
.START 0
SOURCE?911 ZEUSSYS11
BINARY?B11
24 is the magic number
DONE
```

| Text file | What the bank holds | Addresses | Time |
|---|---|---|---|
| 900 ZEUSSYS0 | The part of the system that is always in core | 0-7714 | 4 minutes |
| 901 ZEUSSYS1 | The tables | 100-7400 | 1 minute |
| 902 ZEUSSYS2 | More of the part that is always in core | 100-7712 | 3.5 minutes |
| 903 ZEUSSYS3 | The Interpreter, which executes the commands | 100-6666 | 3 minutes |
| 905 ZEUSSYS5 | The messages for a stopped program | 100-750 | 30 seconds |
| 906 ZEUSSYS6 | The file calls, the character tables, and the code that starts the system | 100-5772 | 2.5 minutes |
| 907 ZEUSSYS7 | The file system | 100-3434 | 2 minutes |
| 910 ZEUSSYS10 | The display service | 100-7534 | 3.5 minutes |
| 911 ZEUSSYS11 | The console tables | 0-7510 | 30 seconds |
| 912 ZEUSSYS12 | The buffers, which have no words on the tape | none | 10 seconds |

There is no bank 4 because Zeus uses that bank for the users' programs.

`make texts` already put the addresses each bank needs from the others in its text file.
Each bank is assembled only once, bank 12 does not have to be assembled.
The nine binaries are the ones SYSTAPE needs.

## Changing the system

There are two ways to change the system.

The first is to change the am1 source and make the text files again.
The am1 sources are the master copy, and a change that is to be kept belongs in them.
The new text files have the correct addresses and each is assembled once.
Only the banks whose text files are different need to be assembled again, `diff` lists those text files.

```sh
cd $ZEUSSRC/build
rm -rf text.old
cp -r text text.old
make -C $ZEUSSRC texts
diff -rq text.old text | grep '\.txt'
```

Change the source between the `cp` and the `make`.
Then put each text file listed on the disk in place of the old one, and assemble it.

The second way is to change a bank's text file itself.
The change is lost when the host makes that text file again.

### Changing a text file

Each text file is one page and most are too long for ATE.
TVEDIT at a display console can edit them.
On the host, `zeusdisk get` copies the text file for any editor to use.

```sh
$ZD get $IMG G100 ZEUSSYS11 bank11.txt
```

Stop the emulator to put the changed file back.

```sh
$ZD delete $IMG G100 ZEUSSYS11
$ZD put -t -m 911 $IMG G100 ZEUSSYS11 bank11.txt
```

In the text file of most banks `SETTOP` gives the address of the last literal.
The literals are placed directly above the code with no space between them.
When words are added and PASS types `CFL`, the page and the line, and then `NO BINARY`,
raise `SETTOP` by the number of words added.
Also raise `ORG` near the end of the text file, its address is one above that of `SETTOP`.

This is a `NOP` added at the start of the code in bank 11.

| Line | Becomes |
|---|---|
| `SETTOP 7510` | `SETTOP 7511` |
| `ORG 4540` | `ORG 4540` and a new line, `NOP` |
| `ORG 7511` | `ORG 7512` |

7717 is the last address of a bank that PASS can use.

### The symbols

Other banks use addresses in the changed bank and the change can move them.
PASS writes the new addresses to a symbols file when internal file 3 is open.
Make that file and assemble the changed bank with it open.

```zeus
.CREATE S11
26 is the magic number
.OPEN 3 26 S11
.PASS
.START 0
SOURCE?911 ZEUSSYS11
BINARY?24 B11
DONE
.CLOSE 3
```

Do this for each bank that was changed, with a new symbols file for each.
Assemble bank 12 also if its text file was changed.
PASS types `NO BINARY` for bank 12 and only its symbols are needed.

### PATCH

PATCH asks for the text file of each bank and for the bank's symbols.
Give it all ten text files.
A return alone at `SYMBOLS OF BANK` leaves the addresses in that bank as they are.
This is correct for a bank that was not changed.
A return alone at `TEXT?` ends the questions.

```zeus
.LOAD 700 PATCH
.START 0
TEXT?900 ZEUSSYS0
SYMBOLS OF BANK 0?
TEXT?901 ZEUSSYS1
SYMBOLS OF BANK 1?
TEXT?902 ZEUSSYS2
SYMBOLS OF BANK 2?
TEXT?903 ZEUSSYS3
SYMBOLS OF BANK 3?
TEXT?905 ZEUSSYS5
SYMBOLS OF BANK 5?
TEXT?906 ZEUSSYS6
SYMBOLS OF BANK 6?
TEXT?907 ZEUSSYS7
SYMBOLS OF BANK 7?
TEXT?910 ZEUSSYS10
SYMBOLS OF BANK 10?
TEXT?911 ZEUSSYS11
SYMBOLS OF BANK 11?26 S11
TEXT?912 ZEUSSYS12
SYMBOLS OF BANK 12?
TEXT?
NO SYMBOLS OF BANK 2
NO SYMBOLS OF BANK 1
NO SYMBOLS OF BANK 10
NO SYMBOLS OF BANK 6
NO SYMBOLS OF BANK 12
NO SYMBOLS OF BANK 0
NO SYMBOLS OF BANK 3
NO SYMBOLS OF BANK 5
NO SYMBOLS OF BANK 7
BANK 0 HAS 122 NAMES, 2 CHANGED
BANK 1 HAS 74 NAMES, 0 CHANGED
BANK 2 HAS 96 NAMES, 2 CHANGED
BANK 3 HAS 4 NAMES, 0 CHANGED
BANK 5 HAS 0 NAMES, 0 CHANGED
BANK 6 HAS 66 NAMES, 1 CHANGED
BANK 7 HAS 0 NAMES, 0 CHANGED
BANK 10 HAS 52 NAMES, 0 CHANGED
BANK 11 HAS 12 NAMES, 0 CHANGED
BANK 12 HAS 0 NAMES, 0 CHANGED
THE PROGRAM HAS 426 NAMES, 5 CHANGED
DONE
```

`NAMES` is how many addresses of other banks the text file uses and `CHANGED` is how many of them PATCH corrected.
`NO SYMBOLS` is typed for each bank whose addresses are used and whose symbols were not given.

Assemble each bank that has a `CHANGED` number other than 0 again, here banks 0, 2 and 6.

Then make the tape.

## The tape

SYSTAPE asks for the binary of each bank and types the addresses the binary uses.
Compare them with the addresses in the table above.
The addresses of a bank that was changed can be different.

```zeus
.LOAD 707 SYSTAPE
.START 0
BANK 0?16 B0
0-7714
BANK 1?17 B1
100-7400
BANK 2?18 B2
100-7712
BANK 3?19 B3
100-6666
BANK 5?20 B5
100-750
BANK 6?21 B6
100-5772
BANK 7?22 B7
100-3434
BANK 10?23 B10
100-7534
BANK 11?24 B11
0-7510
TAPE FILE?ZEUSTAPE
25 is the magic number
28530 WORDS
DONE
```

A name alone at `TAPE FILE?` makes a new file for the tape.
The number and name of an earlier tape file writes over that tape.
SYSTAPE takes about two minutes.
It reads the finished tape back and compares it before it types `DONE`.

Wrong addresses are the sign of a binary given for the wrong bank.
If they are wrong, stop SYSTAPE with Esc `S` and start it again with `START 0`.

### On paper tape

A return alone at `TAPE FILE?` punches the tape instead.
Don't forget to save the file as `UsingPdp1central.md` describes.

```
TAPE FILE?
28530 WORDS
CHECK?YES
THE TAPE IS RIGHT
CHECK?
DONE
```

Punching takes about 23 minutes at the punch's normal speed.
With `punchspeed=1000` in `pidp1.config` it takes about 2 minutes, but that's cheating.
Now you see why we don't use punched tape anymore.

At `CHECK?` mount the just-punched tape in the reader and type `YES`.
SYSTAPE reads the tape and compares it which takes about 4 minutes.
A return alone ends SYSTAPE.

## Installing it

The new tape can be copied from the disk while Zeus runs.

```sh
$ZD get $IMG G100 ZEUSTAPE ~/zeusbackup/zeusnew.rim
```

A tape that was punched is already a file on the host.

Have every user log out and stop the emulator.
Put the new tape in place of the old one.

```sh
cp ~/zeusbackup/zeusnew.rim /opt/pidp1-mods/STSS/zeussys.rim
```

Start the emulator and boot Zeus.

```
bash $ZEUSSRC/../zeuskit.sh boot
```

If you don't want to overwrite the existing zeussys.rim, just load the new one directly.

The disk is not changed, and its files and accounts remain are as they were.

PASS puts the literals in a different order than am1 does, that can show which system is running.
Look at address 105 of bank 0 with the octal debugger.

```zeus
.CORE 0
.105; 207714
```

The prebuilt system has 207375.
These two values change when the source of bank 0 is changed.
`CORE 4` selects the user's core again.

To go back to the old system, stop the emulator, copy the old tape back, and boot again.

```sh
cp ~/zeusbackup/zeussys.rim /opt/pidp1-mods/STSS/zeussys.rim
```

To go back to the old programs also, copy the two disk images back.
Everything written on the disk since the copy is lost.

When the new system works, KILL can remove the text files, the binaries, and the tape file.

## Messages

All four programs type `?` and ask again when an answer is not the number or the name of a file that can be opened.
A name alone is an answer only at `BINARY?` and `TAPE FILE?`.

### From PASS

`ZeusProgramming.md` lists all of the errors.
These are the common ones here.

| Message | Meaning |
|---|---|
| CFL | The code has reached the literals. Raise the `SETTOP` as "Changing a text file" describes |
| UDS | A name is not defined. The name is misspelled, or its definition was deleted |
| SFO | Too many forward references. The PASS on the disk is from an earlier release |
| NO BINARY | There was an error or the text file creates no words, bank 12's does not |
| NO PARTS | PASS was saved and does not have its current parts. Start PARTS and give it each one |
| NO SYMBOLS | The symbols file on internal file 3 could not be written. Open it again and assemble the bank again |

### From PARTS

| Message | Meaning |
|---|---|
| NOT A BINARY | The file is a text file or is empty |
| NOT A PART | The binary is not one of this program's parts. The block is not a part |
| MAY NOT BE WRITTEN | The program's file is protected |
| NO ROOM FOR PARTS | The file lacks the records that hold parts and it could not be given them. The disk is full, or the file is not a program that has parts |
| NO PARTS | No part was given, the file is not changed |
| DISK ERROR | The disk could not be read or written. Start again with the SAVE |

### From PATCH

| Message | Meaning |
|---|---|
| NOT A TEXT OF A BANK | The text file does not begin with the number of a bank |
| MAY NOT BE WRITTEN | The text file is protected |
| NOT SYMBOLS | The file is not a symbols file. Assemble the bank with internal file 3 open |
| NO SYMBOLS OF BANK n | The addresses in that bank were left as they are |
| name IS NOT IN BANK n | The bank no longer defines a name that another bank uses. Correct one of the two text files |
| TOO MANY NAMES | The text files use more names of other banks than PATCH can hold |
| NO TEXTS | No text file was given |
| BANK n FAILED | The text file could not be read or written. Run PATCH again |

### From SYSTAPE

| Message | Meaning |
|---|---|
| NOT A BINARY | The file is a text file or is empty |
| GIVEN FOR BANK n | The same file was already the answer for that bank |
| NO INSTALLER | The binary given for bank 6 does not have the code that starts the system |
| NOT A NEW FILE OR A TAPE | The file holds something else. SYSTAPE does not write over it |
| MAY NOT BE WRITTEN | The tape file is protected |
| PUNCH BUSY, READER BUSY | Another user has the punch or the reader |
| THE TAPE DIFFERS | The tape in the reader, or the tape file, is not what SYSTAPE wrote. Check that the correct tape is mounted or make the tape again |
| BANK n FAILED | The binary could not be read. Assemble the bank again |
| THE TAPE FILE FAILED | The tape file could not be written or read back. Run SYSTAPE again |
