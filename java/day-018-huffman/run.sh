#!/usr/bin/env bash
# Compile and run the Huffman coding operation runner.
#   ./run.sh samples/sample.huff
#   ./run.sh --stats samples/sample.huff
#   printf 'text abracadabra\nbuild\nencode\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
