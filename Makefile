# Uses the system -dev headers when pkg-config finds them; otherwise the ones
# unpacked into .deps by scripts/fetch-deps.sh (no sudo needed).
PREFIX  ?= $(HOME)/.local
BINDIR  := $(PREFIX)/bin
APPDIR  := $(PREFIX)/share/applications

CFLAGS  ?= -O2 -Wall -Wextra -Wno-missing-field-initializers
LDLIBS  := -lm

ifeq ($(shell pkg-config --exists x11 cairo 2>/dev/null && echo yes),yes)
  CFLAGS += $(shell pkg-config --cflags x11 cairo)
  LDLIBS += $(shell pkg-config --libs x11 cairo)
else
  DEPS    := .deps
  CFLAGS  += -I$(DEPS)/root/usr/include -I$(DEPS)/root/usr/include/freetype2
  LDFLAGS += -L$(DEPS)/lib -Wl,--as-needed
  LDLIBS  += -lcairo -lX11
endif

SRC := $(wildcard src/*.c)
BIN := captura

$(BIN): $(SRC) src/app.h
	@if ! pkg-config --exists x11 cairo 2>/dev/null && [ ! -d .deps/root ]; then \
		echo "Faltan las cabeceras de X11/Cairo: corre ./scripts/fetch-deps.sh (sin sudo)"; \
		echo "o instala libx11-dev y libcairo2-dev."; exit 1; fi
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LDFLAGS) $(LDLIBS)

install: $(BIN)
	install -Dm755 $(BIN) $(BINDIR)/$(BIN)
	install -d $(APPDIR)
	sed 's|@BIN@|$(BINDIR)/$(BIN)|' captura.desktop.in > $(APPDIR)/captura.desktop
	@echo "Instalado en $(BINDIR)/$(BIN)"

uninstall:
	rm -f $(BINDIR)/$(BIN) $(APPDIR)/captura.desktop
	@echo "Desinstalado. La configuración queda en ~/.config/captura (bórrala si quieres)."

clean:
	rm -f $(BIN)

.PHONY: install uninstall clean
