# Day 5 — C layered INI reader and summary
#
#   make         build ./iniconf
#   make test    build and run the test suite
#   make run     build and summarize samples/sample.ini
#   make clean   remove the binaries
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2

BIN       := iniconf
TEST_BIN  := test_iniconf
HEADERS   := iniconf.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c iniconf.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c iniconf.c

$(TEST_BIN): test_iniconf.c iniconf.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_iniconf.c iniconf.c

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) samples/sample.ini

clean:
	rm -f $(BIN) $(TEST_BIN)
