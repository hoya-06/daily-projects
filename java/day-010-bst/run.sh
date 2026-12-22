#!/usr/bin/env bash
# Compile and run the binary search tree operation runner.
#   ./run.sh samples/sample.bst
#   ./run.sh --stats --variant avl samples/sample.bst
#   printf 'insert a 1\ntraversal inorder\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
