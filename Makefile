
CC = gcc

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2 -MMD -MP
CPPFLAGS = -Iinclude

SRC = \
    src/main.c \
    src/banner.c \
    src/shell.c \
    src/command.c \
    src/platform/linux/platform.c

OBJ = $(patsubst src/%.c,build/%.o,$(SRC))
DEP = $(OBJ:.o=.d)

TARGET = arashos

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(OBJ) -o $(TARGET)

build/%.o: src/%.c
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

clean:
	rm -rf build $(TARGET)

-include $(DEP)

.PHONY: all clean
