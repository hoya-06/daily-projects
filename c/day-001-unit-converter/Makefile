# Day 1 — C unit converter
#
#   make         build ./converter
#   make test    build and run the test suite
#   make run     build and try a sample conversion
#   make clean   remove build artefacts
#
# Works with gcc, clang or any C11 compiler.

CC        ?= cc
CFLAGS    ?= -std=c11 -Wall -Wextra -Wpedantic -O2
LDLIBS    ?= -lm

BIN       := converter
TEST_BIN  := test_converter
HEADERS   := converter.h

.PHONY: all build test run clean

all: build

build: $(BIN)

$(BIN): main.c converter.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ main.c converter.c $(LDLIBS)

$(TEST_BIN): test_converter.c converter.c $(HEADERS)
	$(CC) $(CFLAGS) -o $@ test_converter.c converter.c $(LDLIBS)

test: $(TEST_BIN)
	./$(TEST_BIN)

run: $(BIN)
	./$(BIN) 10 km mi

clean:
	rm -f $(BIN) $(TEST_BIN)
