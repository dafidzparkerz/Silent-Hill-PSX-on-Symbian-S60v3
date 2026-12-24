#!/bin/bash
# nulls.sh NAME...: the places in build/run/NAME/stdout that read address 0
cd "$(dirname "$(readlink -f "$0")")/.."; for n in "$@"; do grep -h NULL build/run/$n/stdout | while read b x ip ret y a; do echo "$b $a $(~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-addr2line -f -s -e build/shpc $ip $ret < /dev/null | tr '\n' ' ')"; done; done | sort -u -k3
