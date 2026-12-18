# Day 6 — C exact arithmetic expression evaluator
#
#   make         build ./exprcalc
#   make test    build and run the test suite
#   make run     build and evaluate samples/sample.expr
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler. The scaled arithmetic uses a
# 128-bit intermediate (__extension__ typedef __int128) available on GCC and
# Clang so products of two 64-bit scaled values cannot overflow silently.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := exprcalc
TEST_BIN  := test_exprcalc
HEADERS   := exprcalc.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c exprcalc.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c exprcalc.c

$(TEST_BIN): test_exprcalc.c exprcalc.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_exprcalc.c exprcalc.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.expr

clean:
	rm -f $(BIN) $(TEST_BIN)
