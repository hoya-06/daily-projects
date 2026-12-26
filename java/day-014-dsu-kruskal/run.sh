#!/usr/bin/env bash
# Compile and run the disjoint-set / Kruskal operation runner.
#   ./run.sh samples/sample.dsu
#   ./run.sh --stats samples/sample.dsu
#   printf 'add a\nadd b\nedge a b 3\nmst\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
