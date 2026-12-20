#!/usr/bin/env bash
# Compile and run the deque operation runner.
#   ./run.sh samples/sample.dq
#   ./run.sh --stats --backend list samples/sample.dq
#   printf 'push_back a\ndump\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
