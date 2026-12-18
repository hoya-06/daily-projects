#!/usr/bin/env bash
# Compile and run the expression evaluator.
#   ./run.sh -e "1 + 2 * 3"
#   ./run.sh --json samples/sample.expr
#   printf '2 ^ 10\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
