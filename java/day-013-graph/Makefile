# Day 13 — Java weighted graph (sorted adjacency lists, BFS, DFS, Dijkstra)
#
#   make         compile into out/
#   make run     compile and run samples/sample.graph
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
	$(JAVA) -cp $(OUT_DIR) Main samples/sample.graph

test: build
	$(JAVA) -cp $(OUT_DIR) GraphOpsTest

clean:
	rm -rf $(OUT_DIR)
