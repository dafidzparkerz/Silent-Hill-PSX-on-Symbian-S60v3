#!/bin/bash
# go.sh: build, and show only what went wrong
cd "$(dirname "$(readlink -f "$0")")/.."; timeout ${TMO:-118} bash pc/mk.sh > build/mk.log 2>&1 || { echo "BUILD FAILED"; tail -3 build/mk.log; }; grep -vE '^ +[|0-9]' build/mk.log | grep -E 'rror|patches|undefined|failed|shpc' | cut -c1-200 | sort | uniq -c | grep -v ' 0 failed' | head -20
