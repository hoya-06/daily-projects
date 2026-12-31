# Day 19 — C N-Queens backtracking operation runner
#
#   make         build ./nqueensops
#   make test    build and run the test suite
#   make run     build and run samples/sample.nq
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := nqueensops
TEST_BIN  := test_nqueensops
HEADERS   := nqueensops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c nqueensops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c nqueensops.c

$(TEST_BIN): test_nqueensops.c nqueensops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_nqueensops.c nqueensops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.nq

clean:
	rm -f $(BIN) $(TEST_BIN)
