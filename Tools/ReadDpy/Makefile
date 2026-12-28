# Builds readdpy, the Philco READ console client, with SDL3.
# The character strokes come from the READ IOT's readglyphs.h so the client and the IOT draw
# the same shapes.
# The socket shims come from t30dpy's wincompat.h.
# Both are in the installed # pidp1-mods whose directory is set by PIDP1.
# "make install" copies readdpy to PIDP1's bin and links /usr/local/bin/readdpy to it.

GCC=gcc -O2 -Wall -Wextra -Wno-unused-result -Wno-unused-parameter
PIDP1=/opt/pidp1-mods
GLYPHS=$(PIDP1)/IOTs/PhilcoREAD
COMPAT=$(PIDP1)/Tools/T30dpy

HAVE_PKGCONFIG := $(shell command -v pkg-config >/dev/null 2>&1 && echo 1)
ifeq ($(HAVE_PKGCONFIG),1)
HAVE_SDL3 := $(shell pkg-config --exists sdl3 2>/dev/null && echo 1)
SDL3_CFLAGS := $(shell pkg-config --cflags sdl3 2>/dev/null)
SDL3_LIBS := $(shell pkg-config --libs sdl3 2>/dev/null)
else
HAVE_SDL3 := 1
SDL3_LIBS := -lSDL3
endif

ifeq ($(HAVE_SDL3),1)
all: readdpy

install: readdpy
	cp readdpy $(PIDP1)/bin
	strip $(PIDP1)/bin/readdpy
	sudo ln -sf $(PIDP1)/bin/readdpy /usr/local/bin/readdpy
else
all install:
	@echo "The SDL3 development files were not found, readdpy can't be built."
	@exit 1
endif

readdpy: readdpy.o
	$(GCC) $^ -o readdpy $(SDL3_LIBS) -lm

readdpy.o: readdpy.c $(GLYPHS)/readglyphs.h $(COMPAT)/wincompat.h
	$(GCC) $(SDL3_CFLAGS) -I$(GLYPHS) -I$(COMPAT) -c readdpy.c

clean:
	@rm -f readdpy.o readdpy

.PHONY: all install clean
