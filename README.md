# Zeus installation and management

STSS Zeus is the time-sharing system that ran on Stanford's PDP-1D recreated on the pidp1-mods emulator
from the THOR documents from 1965-1967 and various technical memos.

It serves teletypes over telnet and Philco display consoles in readdpy windows.

Each user has a 4K PDP-1D, files on an IBM 1301 disk, and programs to edit, assemble, compile, load,
run, and debug others as well as various system coimmands.

Zeus installs into an existing pidp1-mods installation at /opt/pidp1-mods, which is **required**.\
Be sure you have a current version.

This can be checked out anywhere.
Zeus is built only inside it and everything the install puts in place goes in /opt/pidp1-mods.

The system tape and the disk images are prebuilt so nothing needs to be assembled first.

A great deal of thanks goes to Paul McJones for providing both the original Thor user manual and the
original Tolliver TVEDIT sources, they were invaluable.\
They came from estate of John Allen, given to him personally by John's widow Ruth Davis.

## Checking it out

git clone --depth 1 https://github.com/wjenh/pidp1-STSS.git

## What is here

| File | What it is |
|---|---|
| zeuskit.sh | The script that installs and boots Zeus |
| zeus.config | The settings Zeus needs in pidp1.config, usually alrdady set |
| prebuilt/zeussys.rim | The system rim tape which puts Zeus on the drum and starts it |
| prebuilt/ibm1301m0.gz, ibm1301m1.gz | The two IBM 1301 disk modules, gzipped |
| sample.txt | The text sample on the disk as file 500 SAMPLE |
| Src | The sources for Zeus, its programs, and its host tools, with a Makefile |
| Tools/ReadDpy | readdpy, the Pilco READ client |
| Docs | The manuals |

The disk images have the accounts GUEST, charge number G100, and STAFF, S965,
the installed programs, and four text files owned by GUEST.
`UsingZeusPrograms.md` lists the available programs.

The manuals are in Docs.

| Document | What it covers |
|---|---|
| UsingZeus.md | The consoles, every command, files, and messages |
| UsingZeusPrograms.md | The installed programs |
| ZeusProgramming.md | Writing programs and the system calls |
| UsingZeusHostTools.md | zeuskit.sh, zeusdisk, the other host tools, and building Zeus |
| UsingReadDpy.md | The READ display client |
| UsingPhilcoREAD.md | The emulator's Philco READ display system |
| BuildingSTSSonSTSS.md | How to rebuild STSS using itself and its PASS assembler from a login |

The pidp1-mods documents *UsingIBM1301Disk.md* and *UsingTheConfigFile.md* are also relevant.

## What is needed

- A full, current, pidp1-mods installation in /opt/pidp1-mods, writable by the user who installs Zeus.
- For readdpy, pkg-config and the SDL3 development files, it will NOT work with SDL2.
  Without them the install skips readdpy and Zeus still runs with the telnet teletypes.
- A telnet client for the teletypes.
- The settings listed in zeus.config.
  These are all the default values, but verify in your pidp1.config file.

## Installing

Stop the emulator and run the install from this directory:
```
make install
```

## Using zeuskit.sh

```
bash zeuskit.sh install
```

This is used by the Makefile.
The install does these steps:

1. It checks that the installation has what Zeus needs and builds zeusdisk and readdpy.
2. It copies zeussys.rim and zeusdisk to /opt/pidp1-mods/STSS.
3. It unpacks the disk images to /opt/pidp1-mods and to the Disks subdirectory as STSS0 and STSS1.
If there is already a drum image or disk images in pidp1-mods, they are copied to .bak versions in STSS.
4. If readdpy is not installed and SDL3 is, Tools/Readdpy is added then readdpy built and installed.

After the install the emulator runs Zeus.

### Using the prebuilt files directly

The tape and the disk images can be used without the script.
Unpack the disk images in prebuilt with gunzip into pidp1-mods, verify zeus.config's settings in
pidp1.config, and load prebuilt/zeussys.rim.

## Starting Zeus

1. Start the emulator as usual, for example with `pdp1control.sh start`.
2. Boot Zeus.

   ```
   bash zeuskit.sh boot
   ```

The boot loads /opt/pidp1-mods/STSS/zeussys.rim through fastload and starts it.\
Zeus is ready a few seconds later.\
Boot again after every start of the emulator.

The tape can also be loaded using the paper tape reader, loaded via pdp1central, or via fastload,
using zeuskit is not mandatory.

## Using Zeus

At a teletype, connect with telnet and log in with the charge number and the name.

```
telnet localhost 2030
LOGIN G100 GUEST
```

At a display console, open its window and log in there.
The consoles are numbered 1 to 12.

```
bash zeuskit.sh readdpy 1
```

`Docs/UsingZeus.md` is the place to start.

## New disks

`zeuskit.sh newdisks` unpacks the prebuilt disk images again.\
Everything on the old disks is lost.\
The emulator must be stopped.

## Building Zeus

The prebuilt files are made from Src.
To make them again after a change and install them, run

```
make -C Src prebuilt
bash zeuskit.sh install
-or-
make install
```

`Docs/UsingZeusHostTools.md` describes the build process.

## Uninstalling

Stop the emulator and run the uninstall from this directory.

```
make uninstall
```

This deletes /opt/pidp1-mods/STSS, /opt/pidp1-mods/Tools/Readdpy, /opt/pidp1-mods/bin/readdpy,
and /usr/local/bin/readdpy.\
The Zeus disk images, /opt/pidp1-mods/ibm1301m0 and ibm1301m1, and Disks/STSS0 and STSS1 are left.

**IMPORTANT!** If you want to keep the disk and drum backups, copy them out of STSS first.
