#!/usr/bin/env bash
# Compile and run the N-Queens backtracking operation runner.
#   ./run.sh samples/sample.nq
#   ./run.sh --stats samples/sample.nq
#   printf 'size 4\nsolve\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
