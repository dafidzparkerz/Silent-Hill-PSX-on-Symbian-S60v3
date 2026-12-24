#!/bin/bash
# gdb.sh <gdb commands file> <script> <out>
cd "$(dirname "$(readlink -f "$0")")/.."; timeout -k 2 50 gdb -q -batch -x $1 --args build/gtpc "../Gran Turismo (v1.0).bin" $2 $3 2>&1 | tail -${TAIL:-40} | cut -c1-240
