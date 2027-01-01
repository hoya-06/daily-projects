#!/usr/bin/env bash
# Compile and run the Sudoku backtracking operation runner.
#   ./run.sh samples/sample.sd
#   ./run.sh --stats samples/sample.sd
#   printf 'solve\ncount\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
