# Builds readdpy.exe, the Philco READ console client, on Windows 11 under MSYS2 UCRT64.
#
# It builds the same readdpy.c as Linux. The Windows code in it is selected by _WIN32, which
# the UCRT64 gcc defines. The socket shims are t30dpy's wincompat.c and wincompat.h, and the
# character strokes come from the READ IOT's readglyphs.h. Both are in a copy of pidp1-mods on
# this machine, whose directory is PIDP1.
#
# Prerequisites, installed once from an MSYS2 UCRT64 shell:
#   pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-pkg-config \
#             mingw-w64-ucrt-x86_64-sdl3 make
#
# Build from this Win directory, in the UCRT64 shell:
#   make PIDP1=/c/pidp1-mods
#
# This produces readdpy.exe here, statically linked, so it runs on any Windows 11 machine.

GCC=gcc -O2 -Wall -Wextra -Wno-unused-result -Wno-unused-parameter
PIDP1=/opt/pidp1-mods
GLYPHS=$(PIDP1)/IOTs/PhilcoREAD
COMPAT=$(PIDP1)/Tools/T30dpy

SDL3_CFLAGS=$(shell pkg-config --cflags sdl3)
SDL3_STATIC_LIBS=$(shell pkg-config --static --libs sdl3)

# Winsock2.
WINLIBS=-lws2_32

# libgcc, winpthread and the UCRT runtime are linked in too.
STATICFLAGS=-static

# SDL3's flags link a GUI program, whose messages never reach the terminal it is run from.
# This makes it a console program again.
# It must follow SDL3's flags.
CONSOLEFLAGS=-mconsole

all: readdpy.exe

readdpy: readdpy.exe

readdpy.o: ../readdpy.c $(GLYPHS)/readglyphs.h $(COMPAT)/wincompat.h
	$(GCC) $(SDL3_CFLAGS) -I$(GLYPHS) -I$(COMPAT) -c ../readdpy.c -o readdpy.o

wincompat.o: $(COMPAT)/wincompat.c $(COMPAT)/wincompat.h
	$(GCC) -I$(COMPAT) -c $(COMPAT)/wincompat.c -o wincompat.o

readdpy.exe: readdpy.o wincompat.o
	$(GCC) $(STATICFLAGS) $^ -o readdpy.exe $(SDL3_STATIC_LIBS) $(WINLIBS) -lm $(CONSOLEFLAGS)

clean:
	@rm -f *.o readdpy.exe

.PHONY: all readdpy clean
