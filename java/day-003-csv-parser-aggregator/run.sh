#!/usr/bin/env bash
# Compile and profile a CSV file.
#   ./run.sh samples/sample.csv --stats
#   cat export.csv | ./run.sh --delimiter tab --json
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
