# Day 17 — C Levenshtein edit distance and sequence alignment solver
#
#   make         build ./editops
#   make test    build and run the test suite
#   make run     build and run samples/sample.edit
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := editops
TEST_BIN  := test_editops
HEADERS   := editops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c editops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c editops.c

$(TEST_BIN): test_editops.c editops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_editops.c editops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.edit

clean:
	rm -f $(BIN) $(TEST_BIN)
