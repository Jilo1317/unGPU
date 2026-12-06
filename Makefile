












CC        ?= cc
CSTD      ?= -std=c11
OPT       ?= -O2
WARN      := -Wall -Wextra -Wpedantic -Wshadow -Wstrict-prototypes \
             -Wconversion -Wno-sign-conversion
CPPFLAGS  ?=
CFLAGS    ?=
LDFLAGS   ?=
BUILD     ?= build



VERSION   := 2.0.0
PREFIX    ?= /usr/local
BINDIR    ?= $(PREFIX)/bin
LIBDIR    ?= $(PREFIX)/lib
DATADIR   ?= $(PREFIX)/share/ungpu
DOCDIR    ?= $(PREFIX)/share/doc/ungpu
DESTDIR   ?=
INSTALL   ?= install



CPPFLAGS  += -DUNGPU_ASSET_DIR='"$(DATADIR)/assets"' -I. -Iassets -Isrc

.DEFAULT_GOAL := ungpu


DIST_UI   := unGPU-ui-$(VERSION).zip
DIST_DIR  := dist/unGPU-rc2
CORE_DIST_FILES :=  src/lib.c src/run.c src/ui.c src/main.c
UI_ASSET_FILES  := assets/logo.svg assets/add.svg assets/close.svg
UI_DIST_FILES   :=  Makefile nuklear.h asan.supp assets/ungpu_ui_icons.h \
                   src/sim.c \
                   src/gui.c src/lib.c src/run.c src/ui.c src/main.c
DOC_FILES := 

CORE_SRCS := src/main.c src/run.c src/ui.c src/lib.c
UI_SRCS   := src/gui.c \
             src/lib.c src/run.c src/ui.c




GPU_SRCS  := src/sim.c src/run.c src/ui.c src/lib.c
INTERPOSE_SRCS := src/sim.c
GL_LIBS   := -lEGL -lGL

NK_DEFS   := -DNK_INCLUDE_VERTEX_BUFFER_OUTPUT \
             -DNK_INCLUDE_FONT_BAKING \
             -DNK_INCLUDE_DEFAULT_FONT \
             -DNK_UINT_DRAW_INDEX

SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null || sdl2-config --cflags 2>/dev/null)
SDL_LIBS   := $(shell pkg-config --libs sdl2 2>/dev/null || sdl2-config --libs 2>/dev/null)

CORE_OBJS := $(patsubst %.c,$(BUILD)/core/%.o,$(CORE_SRCS))
UI_OBJS   := $(patsubst %.c,$(BUILD)/ui/%.o,$(UI_SRCS))
GPU_OBJS  := $(patsubst %.c,$(BUILD)/gpu/%.o,$(GPU_SRCS))

.PHONY: cli ui test check asan gpu gpu-check interpose gpu-asan clean \
        ui-check install uninstall dist

cli: ungpu-core

ifeq ($(strip $(SDL_LIBS)),)
ui:
	@echo "ungpu needs SDL2 development files." >&2
	@echo "  Debian/Ubuntu: sudo apt install libsdl2-dev" >&2
	@echo "  Fedora:        sudo dnf install SDL2-devel" >&2
	@echo "  FreeBSD:       sudo pkg install sdl2" >&2
	@echo "  macOS:         brew install sdl2" >&2
	@echo "  Windows:       use MSYS2/mingw-w64 or vcpkg" >&2
	@exit 1
else
ui: ungpu
endif

ungpu-core: $(CORE_OBJS)
	$(CC) $(LDFLAGS) $^ -o ungpu-core -lm

ungpu: $(UI_OBJS)
	$(CC) $(LDFLAGS) $^ -o ungpu $(SDL_LIBS) -lm


gpu: ungpu-gpu

ungpu-gpu: $(GPU_OBJS)
	$(CC) $(LDFLAGS) $^ -o $@ $(SDL_LIBS) $(GL_LIBS) -lm


gpu-check: ungpu-gpu
	./ungpu-gpu --frames 32 --quiet


interpose: libungpu_interpose.so

libungpu_interpose.so: $(INTERPOSE_SRCS)
	$(CC) $(CSTD) $(WARN) $(OPT) $(CPPFLAGS) $(CFLAGS) -DSIM_INTERPOSE -fPIC -shared \
		$(INTERPOSE_SRCS) -o $@ -ldl

$(BUILD)/gpu/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CSTD) $(WARN) $(OPT) $(CPPFLAGS) $(CFLAGS) -DSIM_GPU \
		$(SDL_CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/core/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CSTD) $(WARN) $(OPT) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(BUILD)/ui/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CSTD) $(WARN) $(OPT) $(CPPFLAGS) $(CFLAGS) \
		$(NK_DEFS) $(SDL_CFLAGS) -MMD -MP -c $< -o $@




$(BUILD)/ui/gui.o: WARN := $(filter-out -Wconversion,$(WARN))

test: ungpu-core
	./ungpu-core --selftest

check: ungpu-core
	./ungpu-core --selftest



ui-check: ui
	./ungpu --selftest

install: ungpu-core ungpu libungpu_interpose.so
	$(INSTALL) -d "$(DESTDIR)$(BINDIR)" "$(DESTDIR)$(LIBDIR)/ungpu" \
		"$(DESTDIR)$(DOCDIR)" "$(DESTDIR)$(DATADIR)/assets"
	$(INSTALL) -m 0755 ungpu-core ungpu "$(DESTDIR)$(BINDIR)"
	$(INSTALL) -m 0644 libungpu_interpose.so "$(DESTDIR)$(LIBDIR)/ungpu"
	$(INSTALL) -m 0644 $(UI_ASSET_FILES) "$(DESTDIR)$(DATADIR)/assets"
	@echo "installed UNGPU $(VERSION) under $(DESTDIR)$(PREFIX)"

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/ungpu-core" "$(DESTDIR)$(BINDIR)/ungpu"
	rm -f "$(DESTDIR)$(LIBDIR)/ungpu/libungpu_interpose.so"
	rm -f $(addprefix "$(DESTDIR)$(DOCDIR)/",$(notdir $(DOC_FILES)))
	rm -f $(addprefix "$(DESTDIR)$(DATADIR)/assets/",$(notdir $(UI_ASSET_FILES)))
	-rmdir "$(DESTDIR)$(LIBDIR)/ungpu" "$(DESTDIR)$(DATADIR)/assets" \
		"$(DESTDIR)$(DATADIR)" "$(DESTDIR)$(DOCDIR)" 2>/dev/null || true
	@echo "removed UNGPU $(VERSION) from $(DESTDIR)$(PREFIX)"



dist:
	rm -rf dist $(DIST_UI)
	mkdir -p dist/unGPU-rc2
	cp Makefile nuklear.h dist/unGPU-rc2/
	mkdir -p dist/unGPU-rc2/src dist/unGPU-rc2/assets
	cp src/*.c dist/unGPU-rc2/src/
	cp assets/* dist/unGPU-rc2/assets/
	cp asan.supp dist/unGPU-rc2/
	(cd dist && zip -qr "../$(DIST_UI)" unGPU-rc2)
	rm -rf dist
	@echo "wrote $(DIST_UI)"

asan:
	$(CC) $(CSTD) $(WARN) -O1 -g -fsanitize=address,undefined \
		-fno-omit-frame-pointer $(CPPFLAGS) $(CORE_SRCS) -o ungpu-core-asan -lm
	$(CC) $(CSTD) $(WARN) -O1 -g -fsanitize=address,undefined \
		-fno-omit-frame-pointer $(CPPFLAGS) $(NK_DEFS) $(SDL_CFLAGS) \
		$(UI_SRCS) -o ungpu-asan $(SDL_LIBS) -lm
	ASAN_OPTIONS=detect_leaks=1 ./ungpu-core-asan --selftest
	ASAN_OPTIONS=detect_leaks=1 ./ungpu-asan --selftest




gpu-asan:
	$(CC) $(CSTD) $(WARN) -O1 -g -fsanitize=address,undefined \
		-fno-omit-frame-pointer $(CPPFLAGS) $(SDL_CFLAGS) -DSIM_GPU \
		$(GPU_SRCS) -o ungpu-gpu-asan $(SDL_LIBS) $(GL_LIBS) -lm
	ASAN_OPTIONS=detect_leaks=1 LSAN_OPTIONS=suppressions=markdown/asan.supp \
		./ungpu-gpu-asan --frames 16 --quiet

clean:
	rm -rf $(BUILD) build-asan dist ungpu-core ungpu ungpu-core-asan ungpu-asan \
		ungpu-gpu ungpu-gpu-asan libungpu_interpose.so

-include $(CORE_OBJS:.o=.d) $(UI_OBJS:.o=.d) $(GPU_OBJS:.o=.d)
