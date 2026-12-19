# Day 7 — C LCS-based unified diff generator
#
#   make         build ./unidiff
#   make test    build and run the test suite
#   make run     build and diff samples/sample.old.txt samples/sample.new.txt
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := unidiff
TEST_BIN  := test_unidiff
HEADERS   := unidiff.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c unidiff.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c unidiff.c

$(TEST_BIN): test_unidiff.c unidiff.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_unidiff.c unidiff.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.old.txt samples/sample.new.txt || test $$? -eq 1

clean:
	rm -f $(BIN) $(TEST_BIN)
