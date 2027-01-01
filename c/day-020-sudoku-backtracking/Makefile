# Day 20 — C Sudoku backtracking operation runner
#
#   make         build ./sudokuops
#   make test    build and run the test suite
#   make run     build and run samples/sample.sd
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := sudokuops
TEST_BIN  := test_sudokuops
HEADERS   := sudokuops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c sudokuops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c sudokuops.c

$(TEST_BIN): test_sudokuops.c sudokuops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_sudokuops.c sudokuops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.sd

clean:
	rm -f $(BIN) $(TEST_BIN)
