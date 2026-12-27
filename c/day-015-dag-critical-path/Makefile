# Day 15 — C DAG topological ordering and critical path
#
#   make         build ./dagops
#   make test    build and run the test suite
#   make run     build and run samples/sample.dag
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := dagops
TEST_BIN  := test_dagops
HEADERS   := dagops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c dagops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c dagops.c

$(TEST_BIN): test_dagops.c dagops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_dagops.c dagops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.dag

clean:
	rm -f $(BIN) $(TEST_BIN)
