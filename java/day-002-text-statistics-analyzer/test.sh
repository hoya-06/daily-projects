#!/usr/bin/env bash
# Compile and run the Java test suite.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out TextStatisticsTest
