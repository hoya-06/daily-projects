#!/usr/bin/env bash
# Compile and run the binary heap operation runner.
#   ./run.sh samples/sample.heap
#   ./run.sh --stats --variant max samples/sample.heap
#   printf 'push a 1\nsort\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
