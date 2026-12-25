# The host tools for Zeus

These tools run on the host, not under Zeus.\
They install and boot Zeus, manage its disk, and transfer programs and text files to it.

| Tool | What it does |
|---|---|
| zeuskit.sh | Installs and boots Zeus, and opens a display console |
| zeusdisk | Makes the disk images and accounts, transfers files to and from the disk |
| passtape | Assembles a PASS file on the host into a tape that zeusdisk can use |
| tv2pass | Turns TVEDIT's source into a PASS source file |
| readdpy | Opens a READ display console in a window |
| dsk1301 | Reads and writes the records of an IBM disk image. zeusdisk uses it |
| telnet | Connects a teletype |

The am1 and ad1 programs are also used, as installed in a standard pidp1-mods instance.

## The disk and the emulator

The Zeus disk is two image files, `ibm1301m0` and `ibm1301m1`, the two modules of an IBM 1301.\
`zeuskit.sh install` puts them in `/opt/pidp1-mods`.\
Copy both to keep a backup, with the emulator stopped.

**IMPORTANT!** Stop the emulator before `zeusdisk` changes a disk.\
Zeus keeps parts of the disk in core, and it would write over the change.

`list` and `get` only read, and they are safe while Zeus runs.

## zeuskit.sh

Run it from the directory it is in.

| Command | What it does | Emulator |
|---|---|---|
| zeuskit.sh install | Installs Zeus and unpacks the disk images, replacing any ones there | Stopped |
| zeuskit.sh newdisks | Unpacks the disk images again | Stopped |
| zeuskit.sh boot | Loads the system rim tape and starts it | Running |
| zeuskit.sh readdpy console options | Opens the display console, 1 to 12, 1 when none is given. The options go to readdpy | Running |

`install` and `newdisks` lose every file and saved program on the disk.\
`install` first copies the images there to `ibm1301m0.bak` and `ibm1301m1.bak` in `/opt/pidp1-mods/STSS`.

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
The start address is not kept, the user types START with an address.

```sh
$ZD put -m 600 $IMG G100 HELLO hello.rim
```

A charge number allows a name only  once.
Delete the old file before putting a new one with the same name.\
The charge number `SYS`, which needs no account, owns the installed programs.

`get` writes a binary as its first and last address and a line for each word.

### The list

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
 12 500 SAMPLE       G100   PHILCO -    1300 words   25 records, made 23-Dec-2026 13:20:38 by GUEST, used 23-Dec-2026 13:20:38
    module 0, blocks 63+1

free segments, module 0 1942, module 1 2000

accounting, 0 entries
```

Three dots are not part of the output, they are lines not shown here.\
A file's line has its number, magic number, name, charge number, kind, protection, size, and dates.\
The line below it says where the file is on the disk.\
A `p` marks a protected file.\
The kind is PHILCO for a text file and BIN for a binary.

## passtape

```
passtape srcdir srcfile tape [--words]
```

`passtape` assembles a PASS source file.\
`make` in Zeus's `Src` directory builds it.\
`srcdir` is the directory of Zeus's sources, where it finds the names and values that PASS needs.\
`srcfile` is the ASCII source, as `zeusdisk put -t` accepts and `tape` is the file to write the binary to.\
`--words` also prints each address and its value.

```sh
$ZEUSSRC/passtape $ZEUSSRC hello.txt hello.rim
$ZD put $IMG G100 HELLO hello.rim
```

The binary is the source code assembled by the host version of PASS.
Any error is printed and then no binary is written.

`passtape` does not accept `@TEX`, `@AND`, `@OR`, the Greek letters, or a name that begins with a digit.
Assemble a file with those under Zeus.

## tv2pass

```
tv2pass srcdir text
```

`tv2pass` turns TVEDIT's source, `zeustv.am1` in `srcdir`, into a PASS source file that PASS assembles under Zeus.\
It takes no other source.\
It reads the names of the PDP-1's instructions from the installed pidp1-mods.\
`make tvtext` in Zeus's `Src` directory builds `tv2pass` and runs it.\
The source text is `build/zeustv.txt`.

## The tools with documents of their own

- `readdpy` opens a display console.
  `UsingReadDpy.md` describes it.
- `dsk1301` makes, lists, and copies the records of an IBM 1301 disk image.
  `UsingIBM1301Disk.md` describes it and the disk's settings.
- `am1` is the assembler, `UsingAM1.md`.
- `fastload` loads a rim tape into the running emulator and starts it, `UsingAM1.md`.
  `zeuskit.sh boot` runs `fastload -y /opt/pidp1-mods/STSS/zeussys.rim`.
- `ad1` is the debugger, `UsingAD1.md`.
- Any telnet client is a teletype on port 2030.

  ```sh
  telnet localhost 2030
  ```

## Building Zeus from its sources

The Makefile in Zeus's `Src` directory builds everything.\
What it builds goes in `Src/build` except the host tools, which stay in `Src`.

| Command | What it builds |
|---|---|
| make | The host tools `zeusdisk`, `passtape`, and `tv2pass`. It needs only a C compiler |
| make tape | The system rim tape, `build/zeussys.rim` |
| make programs | A tape for each program on the disk |
| make tvtext | TVEDIT's source as PASS source text, `build/zeustv.txt` |
| make prebuilt | The system tape, the programs, and disk images, put in `prebuilt` |
| make clean | Removes everything built, but not `prebuilt` |

All but the first and the last use the installed pidp1-mods.\
`PIDP1` names its directory when it is not `/opt/pidp1-mods`, as in `make PIDP1=~/pidp1-mods tape`.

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
| zeusacct.txt, with passtape | ACCT | 702 |
| readdemo.txt, with passtape | READDEMO | 706 |

The rim tape of the `-DRAID6` build is `build/raid6/zeusddt.rim`.
Every other tape is in `build` and has its source's name.

To replace LIST, for example, stop the emulator and run

```sh
make -C $ZEUSSRC programs
$ZD delete $IMG SYS LIST
$ZD put -m 340 $IMG SYS LIST $ZEUSSRC/build/zeuslist.rim
```
