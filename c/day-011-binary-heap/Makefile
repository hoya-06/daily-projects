# Day 11 — C binary heap (min-heap and max-heap)
#
#   make         build ./heapops
#   make test    build and run the test suite
#   make run     build and run samples/sample.heap
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := heapops
TEST_BIN  := test_heapops
HEADERS   := heapops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c heapops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c heapops.c

$(TEST_BIN): test_heapops.c heapops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_heapops.c heapops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.heap

clean:
	rm -f $(BIN) $(TEST_BIN)
