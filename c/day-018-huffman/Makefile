# Day 18 — C Huffman coding operation runner
#
#   make         build ./huffops
#   make test    build and run the test suite
#   make run     build and run samples/sample.huff
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := huffops
TEST_BIN  := test_huffops
HEADERS   := huffops.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c huffops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c huffops.c

$(TEST_BIN): test_huffops.c huffops.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_huffops.c huffops.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.huff

clean:
	rm -f $(BIN) $(TEST_BIN)
