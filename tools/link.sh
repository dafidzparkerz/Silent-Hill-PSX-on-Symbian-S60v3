#!/bin/bash
# link.sh pc|arm PROG...: build/<tgt>/<PROG>/*.o -> build/<tgt>/<PROG>.o, one object; of a screen or map only the names the engine asks for stay visible
cd "$(dirname "$(readlink -f "$0")")/.."; T=$1; shift; N=~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin
if [ $T = arm ]; then . ~/symbian/env.sh; LD=arm-none-symbianelf-ld; else LD="ld -m elf_i386"; fi
one() { local P=$1 O=build/$T/$1.o L=src/prog.ld; [ $P = ENGINE ] && L=src/engine.ld
 if [ -f $O ] && [ $O -nt $L ] && [ $O -nt tools/link.sh ] && [ $O -nt build/$T/$P.lay ] && [ -z "$(find build/$T/$P -name '*.o' -newer $O | head -1)" ]; then return 0; fi
 sed -e "/@LAYOUT@/{r build/$T/$P.lay
d}" $L | sed "s/@P@/$P/g" > build/$T/$P.ld; $LD -r -T build/$T/$P.ld -o $O.t $(ls build/$T/$P/*.o) || return 1
 local R="--redefine-sym main=game_main" s; for s in abs close open read write lseek erase format firstfile strcat strcmp strcpy strlen strncmp strncpy toupper; do R="$R --redefine-sym $s=hle_$s"; done
 [ $T = pc ] || R="$R --remove-section=.ARM.exidx* --remove-section=.rel.ARM.exidx* --remove-section=.ARM.attributes"
 if [ $P = ENGINE ]; then $N/llvm-objcopy --wildcard $R $O.t $O; else local K=; for s in ${P}_data0 ${P}_data1 ${P}_bss0 ${P}_bss1 $(grep -v '#' src/keep.txt); do K="$K --keep-global-symbol=$s"; done; $N/llvm-objcopy $R --redefine-sym g_MapOverlayHdr=${P}_hdr $O.t $O.u && $N/llvm-objcopy $K --keep-global-symbol=${P}_hdr $O.u $O; fi
 rm -f $O.t $O.u; [ $T = pc ] || python3 -I tools/secalign.py $O; }
export -f one; export T LD N PATH; printf '%s\n' "$@" | xargs -P4 -I{} bash -c 'one {} || echo "failed: {}"' | tee build/$T/link.log; ! grep -q ^failed build/$T/link.log
