#!/bin/bash
# maps.sh [first last]: jumps into every place of build/points.txt (one start of the program each), looks around and walks; sheets build/run/maps/N.png and what went wrong
cd "$(dirname "$(readlink -f "$0")")/.."; mkdir -p build/run/maps; export OUT=build/run/maps
one() { read -r n m x p z name rest <<< "$1"; T=1 pc/cmp.sh "760 START;900 START;1100 START;1150 START;1200 START;1350 START;1450 go:$m:$x:$p:$z;1800 shot;1810 X;1830 UP+SQR 250;1950 X;2000 shot;2050 RIGHT 60;2120 UP+SQR 200;2150 X;2300 shot;2350 X;2400 X;2450 shot;2451 end" p$n 60 > build/run/maps/p$n.out; }
export -f one; nl -w1 -s' ' build/points.txt | sed -n "${1:-1},${2:-999}p" | xargs -d '\n' -P6 -I{} bash -c 'one "{}"'
for i in $(seq ${1:-1} ${2:-999}); do s=build/run/maps/p$i/stdout; [ -f $s ] || continue; grep -q '\] end' $s && ! grep -qE 'CRASH|HANG' $s || echo "p$i $(sed -n ${i}p build/points.txt | cut -d' ' -f5-7): $(grep -aE 'CRASH|HANG' $s | head -1)"; done
