# Day 21 — C greedy interval scheduling operation runner
#
#   make         build ./intervalops
#   make test    build and run the test suite
#   make run     build and run samples/sample.iv
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := intervalops
TEST_BIN  := test_intervalops
HEADERS   := intervalops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c intervalops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c intervalops.c

$(TEST_BIN): test_intervalops.c intervalops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_intervalops.c intervalops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.iv

clean:
	rm -f $(BIN) $(TEST_BIN)
