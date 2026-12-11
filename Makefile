# Accent Hold for KDE Plasma (fcitx5 module).
#
#   make              build build/libaccenthold.so
#   make test         unit tests of the state machine (no fcitx5 needed)
#   make e2e          end-to-end test against the installed fcitx5 libraries
#   sudo make install / sudo make uninstall
#   make theme / make theme-uninstall   (visual theme, no sudo)

CXX      ?= g++
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++20 -Wall -Wextra -fPIC
PKGS      = Fcitx5Core Fcitx5Config Fcitx5Utils
FCITX_CFLAGS = $(shell pkg-config --cflags $(PKGS))
FCITX_LIBS   = $(shell pkg-config --libs $(PKGS))

ADDONDIR ?= $(shell pkg-config --variable=libdir Fcitx5Core)/fcitx5
DATADIR  ?= /usr/share/fcitx5/addon

HEADERS = src/accenthold.h src/accenttable.h src/holdmachine.h

all: build/libaccenthold.so

build/libaccenthold.so: src/accenthold.cpp $(HEADERS)
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -shared -fvisibility=hidden $(FCITX_CFLAGS) -o $@ $< $(FCITX_LIBS)

build/holdmachine_test: tests/holdmachine_test.cpp src/holdmachine.h src/accenttable.h
	@mkdir -p build
	$(CXX) -std=c++17 -Wall -Wextra -O1 -o $@ $<

test: build/holdmachine_test
	./build/holdmachine_test

# A private fcitx5 instance in build/e2e: does not touch the running one or
# the user's configuration.
build/e2e_test: tests/e2e_test.cpp src/holdmachine.h
	@mkdir -p build
	$(CXX) -std=c++20 -Wall -Wextra -O1 $(FCITX_CFLAGS) -o $@ $< $(FCITX_LIBS)

e2e: build/libaccenthold.so build/e2e_test
	@rm -rf build/e2e && mkdir -p build/e2e/lib build/e2e/data/addon build/e2e/home
	cp build/libaccenthold.so build/e2e/lib/
	cp data/accenthold.conf $(DATADIR)/keyboard.conf build/e2e/data/addon/
	cd build/e2e && env -i HOME=$$PWD/home XDG_CONFIG_HOME=$$PWD/home/config \
	    XDG_DATA_HOME=$$PWD/home/share XDG_RUNTIME_DIR=$$PWD \
	    FCITX_DATA_DIRS=$$PWD/data FCITX_ADDON_DIRS=$$PWD/lib \
	    ../e2e_test 2>/dev/null

install: build/libaccenthold.so
	install -Dm644 build/libaccenthold.so $(DESTDIR)$(ADDONDIR)/libaccenthold.so
	install -Dm644 data/accenthold.conf $(DESTDIR)$(DATADIR)/accenthold.conf

uninstall:
	rm -f $(DESTDIR)$(ADDONDIR)/libaccenthold.so $(DESTDIR)$(DATADIR)/accenthold.conf

theme:
	python3 design/theme.py

theme-uninstall:
	python3 design/theme.py --uninstall

clean:
	rm -rf build

.PHONY: all test e2e install uninstall theme theme-uninstall clean
