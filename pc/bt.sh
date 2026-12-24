#!/bin/bash
# bt.sh NAME: the functions of a crash in build/run/NAME/stdout
cd "$(dirname "$(readlink -f "$0")")/.."; grep -q ^BT build/run/$1/stdout || exit 0; exec < /dev/null; nm -n build/shpc > build/shpc.sym; for a in $(grep ^BT build/run/$1/stdout | head -1 | cut -c4-); do awk -v a=$a 'NF!=3{next} ($1 "") <= (a "") {n=$3; next} {exit} END{print a,n}' build/shpc.sym; done | head -${N:-16}; ~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-addr2line -e build/shpc $(grep ^BT build/run/$1/stdout | head -1 | cut -c4-) | head -6
