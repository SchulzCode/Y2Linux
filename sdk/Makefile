# The image's launcher (buildroot/package/y2-home) and the examples: make CC=arm-linux-gnueabihf-gcc
# An app of its own is built by ./y2app.
CFLAGS ?= -Os
FLAGS = -std=gnu11 -Wall -Wextra -Werror
LIBRARY = c/y2player.c c/y2draw.c c/y2font.c c/y2json.c c/y2listening.c c/y2music.c c/y2phone.c c/y2picture.c c/y2reborn.c c/y2system.c c/y2ui.c c/qrcodegen.c
APPS = hello launcher metronome reader news music-sync

.PHONY: all clean $(APPS)
all: $(APPS)
$(APPS):
	$(CC) $(CFLAGS) $(FLAGS) -Ic -ffunction-sections -fdata-sections $(wildcard $@/*.c) $(LIBRARY) $(LDFLAGS) \
		-Wl,--gc-sections -lm -ldl -o $@/$@
clean:
	rm -f $(foreach app,$(APPS),$(app)/$(app))
