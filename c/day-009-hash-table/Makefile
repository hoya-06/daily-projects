# Day 9 — C hash table with two interchangeable collision strategies
#
#   make         build ./hashops
#   make test    build and run the test suite
#   make run     build and run samples/sample.ht
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := hashops
TEST_BIN  := test_hashops
HEADERS   := hashops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c hashops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c hashops.c

$(TEST_BIN): test_hashops.c hashops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_hashops.c hashops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.ht

clean:
	rm -f $(BIN) $(TEST_BIN)
