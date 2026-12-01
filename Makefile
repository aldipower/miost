CROSS ?= m68k-atari-mint-
CC = $(CROSS)gcc
LIBCMINI ?= $(HOME)/.local/opt/libcmini-0.54
HOSTCC ?= cc
BUILD ?= build

CFLAGS = -m68000 -Os -std=c99 -Wall -Wextra -fomit-frame-pointer -I$(LIBCMINI)/include
LDFLAGS = -nostdlib $(LIBCMINI)/lib/crt0.o
LIBS = -L$(LIBCMINI)/lib -lgem -lcmini -lgcc

SRC = main.c dlg.c ui.c lang.c atari.c mio.c proto.c sim.c
OBJ = $(addprefix $(BUILD)/,$(SRC:.c=.o))

all: MIOST.PRG

MIOST.PRG: $(OBJ)
	$(CC) $(CFLAGS) $(LDFLAGS) $(OBJ) -o $@ $(LIBS) -s

$(BUILD)/%.o: src/%.c src/*.h | $(BUILD)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD):
	mkdir -p $(BUILD)

src/lang.c src/lang.h: tools/strings.txt tools/mklang.py
	python3 tools/mklang.py

test: $(BUILD)/test_main
	$(BUILD)/test_main

$(BUILD)/test_main: test/test_main.c src/proto.c src/mio.c src/sim.c src/*.h | $(BUILD)
	$(HOSTCC) -std=c99 -D_POSIX_C_SOURCE=200809L -O0 -g -Wall -Wextra -o $@ test/test_main.c src/proto.c src/mio.c src/sim.c

tools/simbridge: tools/simbridge.c src/proto.c src/mio.c src/sim.c src/*.h
	$(HOSTCC) -std=c99 -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -O1 -Wall -o $@ tools/simbridge.c src/proto.c src/mio.c src/sim.c

disk: MIOST.ST

MIOST.ST: MIOST.PRG tools/mkst.py
	python3 tools/mkst.py $@ -l MIOST MIOST.PRG

clean:
	rm -rf $(BUILD) MIOST.PRG MIOST.ST tools/simbridge

.PHONY: all test disk clean
