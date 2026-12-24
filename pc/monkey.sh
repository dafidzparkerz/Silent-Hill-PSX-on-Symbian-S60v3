#!/bin/bash
# monkey.sh seed first last blanks: random keys in these places; prints crashes and reads of address 0
cd "$(dirname "$(readlink -f "$0")")/.."; mkdir -p build/run/mk; export FAST=1 UNPAUSE=1 OUT=build/run/mk SEED=$1 EN=$4
one() { T=1 pc/cmp.sh "$(python3 pc/monkey.py $SEED $1 $EN)" m$SEED-$1 58 > build/run/mk/m$SEED-$1.out; }; export -f one
seq $2 $3 | xargs -P4 -I{} bash -c 'one {}'
for i in $(seq $2 $3); do s=build/run/mk/m$1-$i/stdout; [ -f $s ] || continue; { grep -q '\] end' $s && ! grep -qE 'CRASH|HANG|NULL|SMASH' $s; } || echo "m$1-$i $(sed -n ${i}p build/points.txt | cut -d' ' -f5-7): $(grep -aE 'CRASH|HANG|NULL|SMASH' $s | head -1) $(pc/bt.sh mk/m$1-$i 2>/dev/null | head -4 | cut -d' ' -f2 | tr '\n' ' ')"; done
