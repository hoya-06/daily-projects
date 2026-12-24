#!/usr/bin/env bash
# Compile and run the trie operation runner.
#   ./run.sh samples/sample.trie
#   ./run.sh --stats samples/sample.trie
#   printf 'insert a\ncontains a\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
