# Day 3 — C CSV parser and column aggregator
#
#   make         build ./csvagg
#   make test    build and run the test suite
#   make run     build and profile samples/sample.csv
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := csvagg
TEST_BIN  := test_csvagg
HEADERS   := csvagg.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c csvagg.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c csvagg.c

$(TEST_BIN): test_csvagg.c csvagg.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_csvagg.c csvagg.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) --stats samples/sample.csv

clean:
	rm -f $(BIN) $(TEST_BIN)
