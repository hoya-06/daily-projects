# Day 2 — C text statistics analyser
#
#   make         build ./textstats
#   make test    build and run the test suite
#   make run     build and report on samples/sample.txt
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := textstats
TEST_BIN  := test_textstats
HEADERS   := textstats.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c textstats.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c textstats.c

$(TEST_BIN): test_textstats.c textstats.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_textstats.c textstats.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) --top 5 samples/sample.txt

clean:
	rm -f $(BIN) $(TEST_BIN)
