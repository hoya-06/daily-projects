# Day 4 — C strict JSON reader, path query and tree summary
#
#   make         build ./jsonread
#   make test    build and run the test suite
#   make run     build and summarize samples/sample.json
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := jsonread
TEST_BIN  := test_jsonread
HEADERS   := jsonread.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c jsonread.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c jsonread.c

$(TEST_BIN): test_jsonread.c jsonread.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_jsonread.c jsonread.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.json

clean:
	rm -f $(BIN) $(TEST_BIN)
