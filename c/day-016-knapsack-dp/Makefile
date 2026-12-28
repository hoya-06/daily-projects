# Day 16 — C 0/1 knapsack dynamic programming solver
#
#   make         build ./knapops
#   make test    build and run the test suite
#   make run     build and run samples/sample.knap
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := knapops
TEST_BIN  := test_knapops
HEADERS   := knapops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c knapops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c knapops.c

$(TEST_BIN): test_knapops.c knapops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_knapops.c knapops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.knap

clean:
	rm -f $(BIN) $(TEST_BIN)
