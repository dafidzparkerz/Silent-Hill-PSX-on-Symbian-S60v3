#!/bin/bash
# und.sh PROG...: names a program needs and does not have, with ENGINE's own names taken off for the others
cd "$(dirname "$(readlink -f "$0")")/../build/pc"; mkdir -p und; for P in "$@"; do nm $P/*.o | awk '$1=="U"{u[$2]=1} $2~/^[TDBRCV]$/{d[$3]=1} END{for(k in u)if(!(k in d))print k}' | sort > und/$P.und; nm $P/*.o | awk '$2~/^[TDBRCV]$/{print $3}' | sort -u > und/$P.def; done
