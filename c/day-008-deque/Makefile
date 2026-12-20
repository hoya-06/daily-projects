# Day 8 — C deque with two interchangeable backends
#
#   make         build ./dequeops
#   make test    build and run the test suite
#   make run     build and run samples/sample.dq
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := dequeops
TEST_BIN  := test_dequeops
HEADERS   := dequeops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c dequeops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c dequeops.c

$(TEST_BIN): test_dequeops.c dequeops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_dequeops.c dequeops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.dq

clean:
	rm -f $(BIN) $(TEST_BIN)
