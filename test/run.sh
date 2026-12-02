#!/bin/sh
# Message parsing against events modelship generates, and the device's session.update against its session code.
# Usage: test/run.sh <modelship checkout with a .venv>
set -e
here=$(cd "$(dirname "$0")" && pwd)
checkout=$1
out=$(mktemp -d)
cd "$checkout"
.venv/bin/python "$here/events.py" > "$out/events.jsonl"
g++ -std=c++17 -Wall -I "$here/../components/realtime" "$here/parse_test.cpp" -o "$out/parse_test"
"$out/parse_test" "$out/events.jsonl"
PYTHONPATH=. .venv/bin/python "$here/session_check.py"
rm -rf "$out"
