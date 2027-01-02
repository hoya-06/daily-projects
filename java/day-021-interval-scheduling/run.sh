#!/usr/bin/env bash
# Compile and run the greedy interval scheduling operation runner.
#   ./run.sh samples/sample.iv
#   ./run.sh --stats samples/sample.iv
#   printf 'add a 1 4\nschedule\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
