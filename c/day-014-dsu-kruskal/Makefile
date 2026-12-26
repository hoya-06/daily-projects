# Day 14 — C disjoint set union and Kruskal MST
#
#   make         build ./dsuops
#   make test    build and run the test suite
#   make run     build and run samples/sample.dsu
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := dsuops
TEST_BIN  := test_dsuops
HEADERS   := dsuops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c dsuops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c dsuops.c

$(TEST_BIN): test_dsuops.c dsuops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_dsuops.c dsuops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.dsu

clean:
	rm -f $(BIN) $(TEST_BIN)
