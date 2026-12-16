#!/usr/bin/env bash
# Compile and run the JSON reader.
#   ./run.sh samples/sample.json
#   ./run.sh --path user.name samples/sample.json
#   cat export.json | ./run.sh --json
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
