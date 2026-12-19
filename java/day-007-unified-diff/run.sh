#!/usr/bin/env bash
# Compile and run the unified diff generator.
#   ./run.sh samples/sample.old.txt samples/sample.new.txt
#   ./run.sh --stats samples/sample.old.txt samples/sample.new.txt
#   printf 'a\nb\n' | ./run.sh - samples/sample.old.txt
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
