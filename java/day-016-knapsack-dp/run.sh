#!/usr/bin/env bash
# Compile and run the 0/1 knapsack dynamic programming operation runner.
#   ./run.sh samples/sample.knap
#   ./run.sh --stats samples/sample.knap
#   printf 'add a 2 3\nadd b 3 4\nsolve 5\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
