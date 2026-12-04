MINGW_CC      = x86_64-w64-mingw32-gcc
MINGW_WINDRES = x86_64-w64-mingw32-windres
MAKENSIS      = makensis
CFLAGS_WIN    = -O2 -Wall -Wextra -std=c11

.PHONY: all sprites game updater installer feed test-headless clean

all: sprites game updater installer feed

sprites:
	python3 tools/generate_sprites.py

build:
	mkdir -p build dist

game: build sprites
	$(MINGW_WINDRES) game/game.rc -O coff -o build/game_res.o
	$(MINGW_CC) $(CFLAGS_WIN) -mwindows \
		engine/empathy_core.c engine/empathy_win32.c game/main.c build/game_res.o \
		-o build/HandsomeJellyBros.exe -lgdi32 -luser32 -lwinmm -lwininet -lws2_32 -lm -static-libgcc

updater: build sprites
	$(MINGW_WINDRES) updater/updater.rc -O coff -o build/updater_res.o
	$(MINGW_CC) $(CFLAGS_WIN) -mwindows \
		updater/updater.c build/updater_res.o \
		-o build/EmpathyUpdater.exe -lwininet -lcomctl32 -lshell32 -lgdi32 -luser32 -static-libgcc

installer: game updater
	$(MAKENSIS) -V3 installer/installer.nsi

feed: game
	python3 tools/publish_update.py --version 1.0.0

test-headless: sprites
	gcc -O2 -Wall -Wextra -std=c11 engine/empathy_core.c engine/empathy_headless.c game/main.c -o build/empathy_headless -lm
	./build/empathy_headless

clean:
	rm -rf build dist preview_*.tga
