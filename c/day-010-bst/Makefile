# Day 10 — C binary search tree (plain BST and AVL tree)
#
#   make         build ./bstops
#   make test    build and run the test suite
#   make run     build and run samples/sample.bst
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := bstops
TEST_BIN  := test_bstops
HEADERS   := bstops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c bstops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c bstops.c

$(TEST_BIN): test_bstops.c bstops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_bstops.c bstops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.bst

clean:
	rm -f $(BIN) $(TEST_BIN)
