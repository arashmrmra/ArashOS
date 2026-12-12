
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

# Tests: one binary per tests/test_*.c, linked against all objects
# except main.o (each test provides its own main). See tests/README.md.
TEST_SRC = \
    tests/test_command.c \
    tests/test_platform.c \
    tests/test_shell.c \
    tests/test_core.c

TEST_BIN = $(patsubst tests/%.c,build/tests/%,$(TEST_SRC))

# Sources the test binaries link against (everything except main.c).
LIB_OBJ = $(filter-out build/main.o,$(OBJ))

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CC) $(OBJ) -o $(TARGET)

build/%.o: src/%.c
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

clean:
	rm -rf build $(TARGET)

build/tests/%: tests/%.c $(LIB_OBJ)
	mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/$*.c $(LIB_OBJ) -o $@

test: $(TARGET) $(TEST_BIN)
	@fail=0; \
	for t in $(TEST_BIN); do \
		echo "== $$t =="; \
		./$$t || fail=1; \
	done; \
	echo "== tests/integration_test.sh =="; \
	sh tests/integration_test.sh ./$(TARGET) || fail=1; \
	if [ $$fail -ne 0 ]; then \
		echo "TESTS FAILED"; \
		exit 1; \
	fi; \
	echo "ALL TESTS PASSED"

-include $(DEP)

.PHONY: all clean test
