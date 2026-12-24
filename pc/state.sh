#!/bin/bash
# state.sh name "script that leads to the place" blank [other script ...]: saves a state there and plays on; loads it in the same run 700 blanks later; loads it in a new run from the title.
# After the window closes the three have to be the same: a sum for each part of the state (0 variables, 1 zeros, 2 picture and sound memory, 3 engine, 4 loaded files, 5 constants, 6-9 screen and map) after so many rounds, and the pictures
cd "$(dirname "$(readlink -f "$0")")/.."; n=$1; t=$3; R="1 2 10 60 200"; C=$(readlink -f build/run)/$n.card; rm -rf $C; mkdir -p $C; L="STATE;%d DOWN;%d X"; export PICS=1 T=1
SUMS="$R" CARD=$C pc/cmp.sh "$2;$t STATE;$((t+20)) shot;$((t+30)) X;$((t+1000)) UP 60;$((t+1100)) STATE;$((t+1120)) DOWN;$((t+1140)) shot;$((t+1150)) X;$((t+1900)) end" $n.a ${SECS:-55}
SUMS="$R" CARD=$C pc/cmp.sh "760 START;900 START;1000 STATE;1020 DOWN;1040 shot;1050 X;1800 end" $n.b 30
ls -l $C/states; grep -h 'state\|SUM\|CRASH\|NULL' build/run/$n.a/stdout build/run/$n.b/stdout | cut -c1-140
