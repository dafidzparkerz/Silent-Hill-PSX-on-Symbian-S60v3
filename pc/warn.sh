#!/bin/bash
# warn.sh: the warnings about undefined behaviour in all of the game's sources as they are compiled (build/pc/*/*.i.c)
cd "$(dirname "$(readlink -f "$0")")/.."; N=~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin
ls build/pc/*/*.i.c | xargs -P4 -n8 $N/i686-linux-android21-clang -fsyntax-only -nostdinc -Isrc -Isrc/shim -fno-builtin -Wno-everything -std=gnu99 -Wshift-count-overflow -Wshift-count-negative -Wdivision-by-zero -Winteger-overflow -Warray-bounds -Wliteral-conversion -Wconstant-conversion -Wfloat-overflow-conversion -Wuninitialized -Wsometimes-uninitialized -Wreturn-type -Wunsequenced 2>&1 | grep -E 'warning|error' | sort -u
