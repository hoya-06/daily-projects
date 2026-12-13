#!/usr/bin/env bash
# Compile and run the converter.
#   ./run.sh 10 km mi
#   ./run.sh              (interactive)
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
