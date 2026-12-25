# Day 13 — C weighted graph (sorted adjacency lists, BFS, DFS, Dijkstra)
#
#   make         build ./graphops
#   make test    build and run the test suite
#   make run     build and run samples/sample.graph
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := graphops
TEST_BIN  := test_graphops
HEADERS   := graphops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c graphops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c graphops.c

$(TEST_BIN): test_graphops.c graphops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_graphops.c graphops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.graph

clean:
	rm -f $(BIN) $(TEST_BIN)
