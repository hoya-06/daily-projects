# Day 8 — Java deque with two interchangeable backends
#
#   make         compile into out/
#   make run     compile and run samples/sample.dq
#   make test    compile and run the test suite
#   make clean   remove out/
#
# Needs a JDK 17 or newer; no external dependencies.

JAVAC     ?= javac
JAVA      ?= java
SRC_DIR   := src
OUT_DIR   := out
SOURCES   := $(wildcard $(SRC_DIR)/*.java)
STAMP     := $(OUT_DIR)/.built

.PHONY: all build run test clean

all: build

build: $(STAMP)

$(STAMP): $(SOURCES)
	@mkdir -p $(OUT_DIR)
	$(JAVAC) -encoding UTF-8 -Xlint:all -d $(OUT_DIR) $(SOURCES)
	@touch $@

run: build
	$(JAVA) -cp $(OUT_DIR) Main samples/sample.dq

test: build
	$(JAVA) -cp $(OUT_DIR) DequeOpsTest

clean:
	rm -rf $(OUT_DIR)
