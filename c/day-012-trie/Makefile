# Day 12 — C character trie (prefix tree)
#
#   make         build ./trieops
#   make test    build and run the test suite
#   make run     build and run samples/sample.trie
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := trieops
TEST_BIN  := test_trieops
HEADERS   := trieops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c trieops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c trieops.c

$(TEST_BIN): test_trieops.c trieops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_trieops.c trieops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.trie

clean:
	rm -f $(BIN) $(TEST_BIN)
