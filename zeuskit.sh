#!/bin/bash
# zeuskit.sh installs STSS Zeus, Stanford's PDP-1 time-sharing system as recreated on the emulator,
# into an existing pidp1-mods installation at /opt/pidp1-mods, boots it, and manages it.
# This runs from the directory it is in, wherever that is.
# Its build output is also in this directory.
#
# Usage: zeuskit.sh install
#        zeuskit.sh newdisks
#        zeuskit.sh boot
#        zeuskit.sh readdpy [console] [readdpy options]
# where:
# install   - builds zeusdisk and copies it to /opt/pidp1-mods/STSS, and unpacks the
#             disk images into /opt/pidp1-mods/ibm1301m0 and ibm1301m1.
#             Disk images are also copied into /opt/pidp1-mods/Disk as STSS0 and STSS1.
#             If /opt/pidp1-mods has a pdp23drum, it is copied to STSS as
#             pdp23drum.bak before it is overwritten.
#             If /opt/pidp1-mods has a ibm1301m0 or m1, it is copied to STSS as
#             ibm1301m0.bak or ibm1301m1.bak before it is overwritten.
#             It also installs the readdpy files into /opt/pidp1-mods/Tools/Readdpy
#             and runs its 'make install' if readdpy is not there and SDL3 is.
#             zeussys.rim is also copied to STSS, and is the rim to load to start the system.
# newdisks  - unpacks the prebuilt disk images again.
#             This will lose anything already on the disk, but as for install, a copy is made first.
# boot      - loads the zeussys.rim tape into the running emulator using fastload, which also starts it.
# readdpy   - opens a Philco console, 1-12, 1 by default
#
# The emulator must be stopped for install or newdisks, and running for boot.

set -e
OPT=/opt/pidp1-mods
Z=$OPT/STSS
KIT=$(cd "$(dirname "$0")" && pwd)

die() {
    echo "zeuskit.sh: $*" >&2
    exit 1
}

need_stopped() {
    if pgrep -x pdp1 > /dev/null; then
        die "the emulator is running; stop it first"
    fi
}

check_install() {
    local f
    for f in bin/fastload bin/dsk1301 Tools/T30dpy/wincompat.h IOTs/PhilcoREAD/readglyphs.h \
            pidp1.config; do
        [ -e "$OPT/$f" ] || die "$OPT/$f is missing; a full, current pidp1-mods installation is needed"
    done
    for f in IOT_10.so IOT_36.so IOT_46.so IOT_37.so; do
        [ -e "$OPT/IOTs/$f" ] || die "$OPT/IOTs/$f is missing; install the current pidp1-mods first"
    done
    [ -w "$OPT" ] || die "$OPT is not writable by $(id -un)"
    command -v gcc > /dev/null || die "gcc is not installed"
    command -v make > /dev/null || die "make is not installed"
}

have_sdl3() {
    command -v pkg-config > /dev/null && pkg-config --exists sdl3
}

# Builds zeusdisk and readdpy in the kit's directory
build() {
    echo "== building zeusdisk"
    make -s -C "$KIT/Src" zeusdisk
    if have_sdl3; then
        echo "== building readdpy"
        make -s -C "$KIT/Tools/ReadDpy" PIDP1="$OPT" readdpy
    else
        echo "== readdpy not built: the SDL3 development files were not found"
    fi
}

# Saves the files install changes
save_originals() {
    if [ -e "$OPT/pdp23drum" ]; then
        cp -a "$OPT/pdp23drum" "$Z/pdp23drum.bak"
    fi
    if [ -e "$OPT/ibm1301m0" ]; then
        cp -a "$OPT/ibm1301m0" "$Z/ibm1301m0.bak"
    fi
    if [ -e "$OPT/ibm1301m1" ]; then
        cp -a "$OPT/ibm1301m1" "$Z/ibm1301m1.bak"
    fi
    echo "== the original files are saved in $Z"
}

# Unpacks the prebuilt disk images which hold two accounts GUEST G100 and STAFF S965, the
# programs for SYS and three text files for GUEST.
make_disks() {
    local m
    for m in 0 1; do
        gzip -dc "$KIT/prebuilt/ibm1301m$m.gz" > "$OPT/ibm1301m$m"
        gzip -dc "$KIT/prebuilt/ibm1301m$m.gz" > "$OPT/Disk/STSS$m"
    done
    echo "== new disk images installed in $OPT: accounts GUEST G100 and STAFF S965, and the text file 500 SAMPLE"
    echo "== copies also installed in $OPT/Disk as STSS0 and STSS1"
}

# Installs readdpy when it is not there already.
# Zeus runs without it, so a failure here is reported and does not stop the install.
install_readdpy() {
    if [ -x "$OPT/bin/readdpy" ] || ! have_sdl3; then
        return 0
    fi
    echo "== installing readdpy"
    mkdir -p "$OPT/Tools/Readdpy"
    cp -r "$KIT/Tools/ReadDpy/." "$OPT/Tools/Readdpy"
    make -C "$OPT/Tools/Readdpy" PIDP1="$OPT" install ||
        echo "== readdpy's install did not finish; Zeus is installed and runs without it"
}

install() {
    while [ $# -gt 0 ]; do
        case $1 in
        *) die "install: unknown option $1" ;;
        esac
        shift
    done
    check_install
    need_stopped
    build
    mkdir -p "$Z"
    save_originals
    echo "== installing"
    cd "$KIT/Src" ; make
    cp "$KIT/prebuilt/zeussys.rim" "$Z"
    cp "$KIT/Src/zeusdisk" "$Z/"
    cp "$KIT/Src/passtape" "$Z/"
    cp "$KIT/Src/tv2pass" "$Z/"
    make_disks
    install_readdpy
    echo "== installed; start the emulator, then run zeuskit.sh boot or load zeussys.rim from here."
}

newdisks() {
    [ -d "$Z" ] || die "run zeuskit.sh install first"
    need_stopped
    make_disks
}

boot() {
    [ -e "$Z/zeussys.rim" ] || die "run zeuskit.sh install first"
    pgrep -x pdp1 > /dev/null || die "the emulator is not running"
    "$OPT/bin/fastload" -y "$Z/zeussys.rim"
    echo "== Zeus is starting; telnet localhost 2030 for a teletype, zeuskit.sh readdpy for a display"
}

readdpy() {
    [ -x "$OPT/bin/readdpy" ] || die "readdpy is not installed; install the SDL3 development files and run zeuskit.sh install again"
    local c=1
    if [ $# -gt 0 ] && [[ $1 =~ ^[0-9]+$ ]]; then
        c=$1
        shift
    fi
    exec "$OPT/bin/readdpy" -c "$c" "$@"
}

cmd=$1
[ $# -gt 0 ] && shift
case $cmd in
install) install "$@" ;;
newdisks) newdisks ;;
boot) boot ;;
readdpy) readdpy "$@" ;;
*) sed -n '7,10p' "$0" | sed 's/^# //' >&2; exit 2 ;;
esac
