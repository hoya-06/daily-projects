#!/usr/bin/env bash
# Compile and run the Levenshtein edit-distance operation runner.
#   ./run.sh samples/sample.edit
#   ./run.sh --stats samples/sample.edit
#   printf 'setA kitten\nsetB sitting\ndistance\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
