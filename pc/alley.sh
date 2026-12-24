#!/bin/bash
# alley.sh name [cmp|arun] [shot every] : the dark alley of the first map from its door until the children have killed Harry, then the game over screen and the title
cd "$(dirname "$(readlink -f "$0")")/.."
S="760 START;900 START;1100 START;1150 START;1200 START;1350 START"; t=1450; for f in 1 2 3 4 7 12 13 14; do S="$S;$t flag:$f"; t=$((t+5)); done
S="$S;1500 go:0:${X:--1069056}:8388608:${Z:-1007616};1760 START;1780 START;1850 UP 330"; for k in $(seq 2200 60 3400); do S="$S;$k X"; done
S="$S;${WALK:-3500 UP 400}"; e=${END:-7000}; for k in $(seq ${FROM:-1840} ${3:-230} $e); do S="$S;$k shot"; done
[ $2 = arun ] && S=${S//flag:/flag:}; LIM=${LIM:-100} pc/$2.sh "$S;$e end" $1 ${SECS:-60}
