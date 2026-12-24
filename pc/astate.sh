#!/bin/bash
# astate.sh name "script that leads to the place" blank: the phone's code saves a state there and plays on; a second run loads it from the title with the code at another address (h1.elf, h2.elf). The pictures after it have to be the same
cd "$(dirname "$(readlink -f "$0")")/.."; n=$1; t=$3; C=$(readlink -f build/run)/$n.card; rm -rf $C; mkdir -p $C; e=${END:-340}; export T=2 LIM=${LIM:-90}
sh() { for k in 5 60 150 330; do echo -n ";$(($1+k)) shot"; done; }
CARD=$C AT=h1 pc/arun.sh "$2;$t STATE 6;$((t+30)) X 6;$((t+31)) shot$(sh $((t+90)));$((t+90+e)) end" $n.a
CARD=$C AT=h2 pc/arun.sh "760 START;900 START;1000 STATE 6;1030 DOWN 6;1060 X 6;1061 shot$(sh $((1090)));$((1090+e)) end" $n.b
ls -l $C/states; grep -h 'program: state\|STOP\| pc ' build/run/$n.a/stdout build/run/$n.b/stdout | cut -c1-140
