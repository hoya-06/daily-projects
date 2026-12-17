#!/usr/bin/env bash
# Compile and run the layered INI reader.
#   ./run.sh samples/sample.ini
#   ./run.sh --override samples/sample.local.ini samples/sample.ini
#   ./run.sh --get server.port samples/sample.ini
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
