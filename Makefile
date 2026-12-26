# asciiGame — build with `make`, run with `./run.sh`
# Requires: a C11 compiler and SDL2 development files (libsdl2-dev).

CC      ?= cc
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null || pkg-config --cflags sdl2)
SDL_LIBS   := $(shell sdl2-config --libs 2>/dev/null || pkg-config --libs sdl2)

CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -Wall -Wextra -Wpedantic -Wno-overlength-strings $(SDL_CFLAGS) -MMD -MP
LDLIBS  += $(SDL_LIBS) -lm

BUILD   := build
TARGET  := $(BUILD)/asciigame
SRCS    := $(shell find src -name '*.c')
OBJS    := $(SRCS:%.c=$(BUILD)/%.o)

.PHONY: all clean run check test

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

check: $(TARGET)
	./$(TARGET) --check

test: $(TARGET)
	sh tests/run_tests.sh

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
