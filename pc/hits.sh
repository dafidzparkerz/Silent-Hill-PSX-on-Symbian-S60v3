#!/bin/bash
# hits.sh ERE [from blank]: list for HIT= of the functions whose name fits
cd "$(dirname "$(readlink -f "$0")")/.."; nm -n build/shpc | awk 'NF==3&&$2~/[Tt]/{print $1,$3}' | grep -E " ($1)\$" > build/hits.txt; wc -l < build/hits.txt
