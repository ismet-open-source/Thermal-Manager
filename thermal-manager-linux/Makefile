CC ?= gcc
APPINDICATOR ?= auto

ifeq ($(APPINDICATOR),auto)
  HAS_APPIND := $(shell pkg-config --exists ayatana-appindicator3-0.1 && echo 1)
else ifeq ($(APPINDICATOR),1)
  HAS_APPIND := 1
else
  HAS_APPIND := 0
endif

ifeq ($(HAS_APPIND),1)
  EXTRA_CFLAGS = -DUSE_APPINDICATOR $(shell pkg-config --cflags ayatana-appindicator3-0.1)
  EXTRA_LIBS   = $(shell pkg-config --libs ayatana-appindicator3-0.1)
else
  EXTRA_CFLAGS =
  EXTRA_LIBS   =
endif

CFLAGS = -O2 -Wall -Wextra -Wno-deprecated-declarations $(shell pkg-config --cflags gtk+-3.0) $(EXTRA_CFLAGS)
LIBS   = $(shell pkg-config --libs gtk+-3.0) $(EXTRA_LIBS) -lm

thermal-manager-linux: src/main.c src/campfire.c src/campfire.h src/i18n.h
	$(CC) src/main.c src/campfire.c -o thermal-manager-linux $(CFLAGS) $(LIBS)

clean:
	rm -f thermal-manager-linux
