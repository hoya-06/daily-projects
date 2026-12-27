#!/usr/bin/env bash
# Compile and run the DAG topological ordering / critical path operation runner.
#   ./run.sh samples/sample.dag
#   ./run.sh --stats samples/sample.dag
#   printf 'addVertex a\naddVertex b\naddEdge a b 3\ncriticalPath\n' | ./run.sh
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p out
javac -encoding UTF-8 -d out src/*.java
exec java -cp out Main "$@"
