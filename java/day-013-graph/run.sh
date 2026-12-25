#!/usr/bin/env bash
# Compile and run the graph operation runner.
#   ./run.sh samples/sample.graph
#   ./run.sh --variant directed --stats samples/sample.graph
#   printf 'addEdge a b 3\nshortestPath a b\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
