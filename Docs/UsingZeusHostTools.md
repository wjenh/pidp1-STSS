# The host tools for Zeus

This is version 1.1\
Edit date 28-Dec-2026\
Add new tools including am1pass.

These tools run on the host, not under Zeus.\
They install and boot Zeus, manage its disk, and transfer programs and text files to it.

| Tool | What it does |
|---|---|
| zeuskit.sh | Installs and boots Zeus, opens a display console |
| zeusdisk | Makes the disk images and accounts, transfers files to and from the disk |
| passtape | Assembles a PASS file on the host into a tape that zeusdisk can use |
| tv2pass | Turns TVEDIT's source into a PASS source file |
| am1pass | Turns an am1 program into a PASS source file |
| readdpy | Opens a READ display console in a window |
| dsk1301 | Reads and writes the records of an IBM disk image. zeusdisk uses it |
| telnet | Connects a teletype |

The am1 program is also used as installed in a standard pidp1-mods instance.

## The disk and the emulator

The Zeus disk is two image files, `ibm1301m0` and `ibm1301m1`, the two modules of an IBM 1301.\
`zeuskit.sh install` puts them in `/opt/pidp1-mods` and in /opt/pidp1-mods/Disk as STSS0 and STSS1.\
Copy both to keep a backup with the emulator stopped.

**IMPORTANT!** Stop the emulator before `zeusdisk` changes a disk.\
Zeus keeps parts of the disk in core and it would write over the change.

`list` and `get` only read, and they are safe while Zeus runs.

## zeuskit.sh

Run it from the directory it is in.

| Command | What it does | Emulator |
|---|---|---|
| zeuskit.sh install | Installs Zeus and unpacks the disk images, replacing any there | Stopped |
| zeuskit.sh newdisks | Unpacks the disk images again | Stopped |
| zeuskit.sh boot | Loads the system rim tape and starts it | Running |
| zeuskit.sh readdpy console options | Opens the display console, 1 to 12, 1 when none is given. The options go to readdpy | Running |

`install` and `newdisks` completely overwrite any existing disks.\
`install` first copies the images to `ibm1301m0.bak` and `ibm1301m1.bak` in `/opt/pidp1-mods/STSS`.

`make uninstall` in the same directory removes Zeus.\
`README.md` there describes the steps of the installation and what the uninstall deletes.

You can also load Zeus directly from its rim tape and connect directly with readdpy or telnet.

## zeusdisk

```
zeusdisk [-d dsk1301] command [options] image ...
```

`-d` names the `dsk1301` program which is otherwise found on the PATH.\
`image` is the full path of the disk images with `%d` in place of the module number, as in `pidp1.config`.\
These shell variables shorten the examples in this document:

`ZEUSSRC` is Zeus's `Src` directory, here with Zeus in `~/zeus`.

```sh
ZEUSSRC=~/zeus/Src
ZD="/opt/pidp1-mods/STSS/zeusdisk -d /opt/pidp1-mods/bin/dsk1301"
IMG=/opt/pidp1-mods/ibm1301m%d
```

| Command | What it does |
|---|---|
| **make** image | Makes both images, with no accounts and no files |
| **account** image add name charge | Adds an account |
| **account** image remove name | Removes an account and its saved program |
| **put** image charge name hostfile | Puts a host file on the disk |
| **get** image charge name hostfile | Writes a file to the host. `-` is standard out |
| **delete** image charge name | Destroys a file |
| **list** image | Lists the disk |

| Option | Command | What it does |
|---|---|---|
| -d dsk1301 | All | Names the `dsk1301` program |
| -f | make | Replaces images that exist |
| -t | put | Takes the host file as a text file |
| -p | put | Protects the file |
| -m magic | put | Gives the file this magic number, 1 to 999, which must be free |
| -r records | put | Gives a text file at least this many records |
| -w | get | Writes the file with its record and location information |
| -s | put | Does nothing |

An option goes before the disk image and `-d` before the command.\
The numbers in the options are decimal.\
`zeusdisk` exits 0 when it completes, 1 when it fails, and 2 if the command was invalid.

### Accounts

A name is 1 to 12 letters and digits and a charge number is a letter and three digits.

```sh
$ZD account $IMG add JONES J001
$ZD account $IMG remove JONES
```

An account is not removed while its charge number owns files and no other account has that charge number.\
Under Zeus the program ACCT does the same thing.

### Text files

`put -t` transfers an ASCII file and `get` copies one back.

```sh
$ZD put -t $IMG G100 MYTEXT mytext.txt
$ZD get $IMG G100 MYTEXT mytext-now.txt
```

- A form feed at the start of a line begins a new page.
- A line holds at most 120 characters.
- `@` and a name, as `@TEX`, is a special character the same as when using a teletype.
- `UsingZeus.md` lists the names.
- A `#` and an `@` with no valid name are refused.
- `-r` leaves additional room for a text file to grow.

### Programs

`put` without `-t` takes a read-in tape, the `.rim` file that `am1` or `passtape` writes.\
The tape must load only bank 0 and nothing past 7717.\
A debugger's tape also has parts in banks 1 to 5, and PASS's tape has PASS's parts in banks 1 to 7.\
The start address is not kept, the user types START with an address.

```sh
$ZD put -m 600 $IMG G100 HELLO hello.rim
```

A charge number allows a name only once.
Delete the old file before putting a new one with the same name.\
The charge number `SYS`, which needs no account, owns the installed programs.

`get` writes a binary as its first and last address and a line for each binary word.

### Tape files

The program SYSTAPE makes the system tape under Zeus and can write it to a tape file on the disk.
`get` writes a tape file as a `.rim` file which the paper tape reader and `fastload` accept.

```sh
$ZD get $IMG G100 ZEUSTAPE zeusnew.rim
```

`get` refuses a tape file that SYSTAPE did not finish.
`put` does not make tape files.
`RebuildingSTSSonSTSS.md` describes how to make the system tape and install it.

### List

`list` shows the label, the accounts, the files, the free segments, and the accounting entries.

```
Zeus disk /opt/pidp1-mods/ibm1301m%d, made 23-Dec-2026 13:20:37

accounts, 2 of 32
  0 GUEST        G100   no world
  1 STAFF        S965   no world

files
  1 388 ATE          SYS    BIN    -    7712 words   25 records, made 23-Dec-2026 13:20:37 by SYS, used 23-Dec-2026 13:20:37
    module 0, blocks 50+1
  2  34 PASS         SYS    BIN    -    7720 words   25 records, made 23-Dec-2026 13:20:37 by SYS, used 23-Dec-2026 13:20:37
    module 0, blocks 51+1
...
 15 500 SAMPLE       G100   PHILCO -    1300 words   25 records, made 23-Dec-2026 13:20:38 by GUEST, used 23-Dec-2026 13:20:38
    module 0, blocks 66+1

free segments, module 0 1939, module 1 2000

accounting, 0 entries
```

Three dots are not part of the output, they are lines not shown here.\
A file's line has its number, magic number, name, charge number, kind, protection, size, and dates.\
The line below it says where the file is on the disk.\
A `p` marks a protected file.\
The kind is PHILCO for a text file, BIN for a binary, and TAPE for a tape file.\
Any other file has `?`, such as an an incomplete tape file.

## passtape

```
passtape srcdir srcfile tape [--words]
```

`passtape` assembles a PASS source file.\
`make` in Zeus's `Src` directory builds it.\
`srcdir` is the directory of Zeus's sources where it finds the names and values that PASS needs.\
`srcfile` is the ASCII source as `zeusdisk put -t` accepts and `tape` is the file to write the binary to.\
`--words` also prints each address and its value.

```sh
$ZEUSSRC/passtape $ZEUSSRC hello.txt hello.rim
$ZD put $IMG G100 HELLO hello.rim
```

The binary is the source code assembled by the host version of PASS.
Any error is printed and then no binary is written.

`passtape` accepts everything that PASS does, assembling to the identical binary.
It stops at an error, PASS continues to the end of the file.
It does not check PASS's limits on the number of names, forward references and macro texts.
A very large file that `passtape` accepts can be too large for PASS.

## tv2pass

```
tv2pass srcdir text
```

`tv2pass` turns TVEDIT's source, `zeustv.am1` in `srcdir`, into a PASS source file that PASS assembles under Zeus.\
It takes no other source, `am1pass` converts the other programs.\
It reads the names of the PDP-1's instructions from the installed pidp1-mods.\
`make tvtext` in Zeus's `Src` directory builds `tv2pass` and runs it.\
The source text is `build/zeustv.txt`.

## am1pass

```
am1pass srcdir am1base text [-b bank] [-l lower] [--blocks]
```

`am1pass` turns an am1 program into a PASS source file that PASS assembles under Zeus.
The program PASS makes from that file works the same as the am1 program but its literals can be in a different order.

| Argument | What it is |
|---|---|
| srcdir | The directory containing Zeus's sources, where `am1pass` finds the names and values that PASS needs |
| am1base | The name of the files am1 wrote for the program, without an extension |
| text | The PASS source file to write |
| -b bank | Convert this bank, in octal. Without it `am1pass` converts bank 0 |
| -l lower | Assembles the program this much lower than its addresses, in octal. PASS cannot assemble a program that is above 7717 |
| --blocks | Makes each local scope a PASS block for a program with too many names for one block |

`make texts` in Zeus's `Src` directory runs `am1pass` for the debuggers, the system, and every other am1 program except TVEDIT.

To convert a program you wrote, assemble it with am1 twice, first with `-T` and then with `-d -k`.
The order matters because am1 deletes the file that `-k` keeps when it runs again without `-k`.
This converts `hello.am1`, the example in `ZeusProgramming.md`, and puts the PASS source file on the disk.

```sh
/opt/pidp1-mods/bin/am1 -I$ZEUSSRC -T hello.am1
/opt/pidp1-mods/bin/am1 -I$ZEUSSRC -d -k hello.am1
$ZEUSSRC/am1pass $ZEUSSRC hello hello.txt
$ZD put -t $IMG G100 HELLOTEXT hello.txt
```

`am1pass` also writes `hello.txt.map`, which gives the am1 file and line that each line of `hello.txt` came from.

The comments, macros, and conditions of the am1 source are not in the PASS source file.
PASS keeps only six characters of a name, and `am1pass` gives a new name to one that PASS would confuse with another.
Keep the am1 source as the master copy.

`am1pass` checks the PASS source file against the am1 version.
If PASS would find an error or create a different program, `am1pass` prints the error, writes no file, and exits 1.

## The tools with documents of their own

- `readdpy` opens a display console.
  `UsingReadDpy.md` describes it.
- `dsk1301` makes, lists, and copies the records of an IBM 1301 disk image.
  `UsingIBM1301Disk.md` describes it and the disk's settings.
- `am1` is the assembler, `UsingAM1.md`.
- `fastload` loads a rim tape into the running emulator and starts it, `UsingAM1.md`.
  `zeuskit.sh boot` runs `fastload -y /opt/pidp1-mods/STSS/zeussys.rim`.
- Any telnet client is a teletype on port 2030.

  ```sh
  telnet localhost 2030
  ```

## Building Zeus from its sources

The Makefile in Zeus's `Src` directory builds everything.\
What it builds goes in `Src/build` except the host tools, which stay in `Src`.

| Command | What it builds |
|---|---|
| make | The host tools `zeusdisk`, `passtape`, `tv2pass`, and `am1pass`. It needs only a C compiler |
| make tape | The system rim tape, `build/zeussys.rim` |
| make programs | A tape for each program on the disk |
| make tvtext | TVEDIT's source as PASS source text, `build/zeustv.txt` |
| make texts | PASS source text for the other am1 programs, each part of the debuggers, and each bank of the system, in `build/text` |
| make prebuilt | The system tape, the programs, and disk images, put in `prebuilt` |
| make clean | Removes everything built, but not `prebuilt` |

All but the first and the last use the installed pidp1-mods.\
`PIDP1` names its directory when it is not `/opt/pidp1-mods`, as in `make PIDP1=~/pidp1-mods tape`.

Zeus can also assemble its programs and itself.
`RebuildingSTSSonSTSS.md` describes how.

To build all of Zeus and install it with new disks, stop the emulator and run:

```sh
make -C $ZEUSSRC prebuilt
bash $ZEUSSRC/../zeuskit.sh install
```

To replace the system rim tape alone and keep the disk, run:

```sh
make -C $ZEUSSRC tape
cp $ZEUSSRC/build/zeussys.rim /opt/pidp1-mods/STSS
```

The next boot uses it.

A program is on the disk owned by `SYS` with its magic number.\
Its command looks for it by that number and name.

| Source | File | Magic number |
|---|---|---|
| zeusedit.am1 | ATE | 388 |
| zeuspass.am1 | PASS | 34 |
| zeusddt.am1 | XRAID | 383 |
| zeusddt.am1, with `-DRAID6` | RAID | 381 |
| zeuscalc.am1 | CALC | 704 |
| zeuswise.am1 | WISE | 703 |
| zeustv.am1 | XTV | 378 |
| zeusgogol.am1 | GOGOL | 705 |
| zeuslist.am1 | LIST | 340 |
| zeusmerge.am1 | MERGE | 77 |
| zeustxcopy.am1 | XTXCOPY | 387 |
| zeusparts.am1 | PARTS | 701 |
| zeuspatch.am1 | PATCH | 700 |
| zeussystape.am1 | SYSTAPE | 707 |
| zeusacct.txt, with passtape | ACCT | 702 |
| readdemo.txt, with passtape | READDEMO | 706 |
| 3dworld.txt, with passtape | 3DWORLD | 708 |

The rim tape of the `-DRAID6` build is `build/raid6/zeusddt.rim`.
Every other tape is in `build` and has its source's name.

To replace LIST, for example, stop the emulator and run

```sh
make -C $ZEUSSRC programs
$ZD delete $IMG SYS LIST
$ZD put -m 340 $IMG SYS LIST $ZEUSSRC/build/zeuslist.rim
```
