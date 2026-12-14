#!/usr/bin/env bash
# Compile and report on a file.
#   ./run.sh samples/sample.txt --top 5
#   cat notes.txt | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
