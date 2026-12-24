#!/bin/bash
# cafe.sh name cmp|arun : the window scene of the cafe, the flying monster, death, CONTINUE, the scene again
cd "$(dirname "$(readlink -f "$0")")/.."
S="760 START;900 START;1100 START;1150 START;1200 START;1350 START"; t=1450; for f in 39 40 ${F:-35 38}; do S="$S;$t flag:$f"; t=$((t+4)); done
S="$S;1475 go:1:${X:-5325}:${W:-12582912}:${Z:-1104282};1830 START;1850 START;${MORE:-1950 X;2000 X}"; e=${END:-7000}
for k in $(seq ${FROM:-1900} ${3:-220} $e); do S="$S;$k shot"; done; LIM=${LIM:-100} pc/$2.sh "$S;$e end" $1 ${SECS:-60}
