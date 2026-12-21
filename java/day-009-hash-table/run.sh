#!/usr/bin/env bash
# Compile and run the hash table operation runner.
#   ./run.sh samples/sample.ht
#   ./run.sh --stats --strategy probing samples/sample.ht
#   printf 'put a 1\nkeys\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
