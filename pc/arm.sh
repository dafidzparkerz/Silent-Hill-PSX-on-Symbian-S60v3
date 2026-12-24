#!/bin/bash
# the phone's code: build/arm/core/*.o + programs, build/arm/port.elf + build/arun for the emulator
cd "$(dirname "$(readlink -f "$0")")/.."; O=build/arm/core; mkdir -p $O; C=~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin
A="ENGINE KONAMI OPTION SAVELOAD STFROLL STREAM $(cd ../decomp/src/maps; ls -d map?_s?? | tr a-z A-Z)"
TAIL=20 python3 tools/build.py arm || exit 1; python3 tools/objc.py; bash tools/lib.sh arm; python3 tools/layout.py arm > build/arm/layout.log || exit 1
for f in build/arm/*/raw_*.s; do [ ${f%.s}.o -nt $f ] && [ ${f%.s}.o -nt pc/arm.sh ] || { $C/clang --target=armv6-none-eabi -c $f -o ${f%.s}.o && $C/llvm-objcopy -R .ARM.attributes ${f%.s}.o && python3 -I tools/armfix.py ${f%.s}.o; } || exit 1; done
python3 tools/ovl.py arm gte; bash tools/link.sh arm $A 2>&1 | grep -v "size of symbol"; python3 tools/ovl.py arm; . ~/symbian/env.sh
cc1() { $C/clang --target=armv6-none-eabi -mcpu=arm1136jf-s -marm -mfloat-abi=soft -mno-unaligned-access -ffreestanding -fsigned-char -fno-strict-aliasing -fwrapv -fomit-frame-pointer -fno-vectorize -fno-slp-vectorize -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-addrsig -fno-ident -std=gnu99 -DPHONE -w -DPHONEMEM -O2 -nostdinc -Isrc/shim -Isrc -Ibuild/arm -fno-builtin -c $1 -o $2.t && $C/llvm-objcopy -R .ARM.exidx -R .rel.ARM.exidx -R .ARM.attributes -R .note.GNU-stack -R .comment $2.t $2 && python3 -I tools/armfix.py $2 && rm $2.t; }
rm -f $O/stub.o; for f in src/*.c pc/stub.c; do b=$O/$(basename $f .c).o; [ $f = pc/stub.c ] && b=build/arm/stub.o; [ -n "$(find $f src/*.h tools/armfix.py pc/arm.sh -newer $b 2>/dev/null)" ] || [ ! -f $b ] && { cc1 $f $b || rm -f $b; } & done; wait
D=~/tools/recomp-venv/lib/python3.10/site-packages/unicorn; [ build/arun -nt pc/run.c ] || gcc -O2 -w -I$D/include pc/run.c -o build/arun $D/lib/libunicorn.so.2 -Wl,-rpath,$D/lib || exit 1
# one object with everything, the same for the emulator and for the phone (build_symbian.sh): what belongs to a save state and the code lie between marks
rm -f $O/id.o; PR=$(for p in $A; do echo build/arm/$p.o; done); echo "const unsigned g_buildId = 0x$(cat $O/*.o $PR build/arm/lib/*.o | md5sum | head -c 8);" > build/arm/id.c; cc1 build/arm/id.c $O/id.o || exit 1
arm-none-symbianelf-ld -r -T src/state.ld -o build/arm/core.o $O/*.o build/arm/lib/*.o && arm-none-symbianelf-ld -r -T src/all.ld -o build/arm/all.o build/arm/core.o $PR 2>&1 | grep -v "size of symbol"; python3 -I tools/secalign.py build/arm/all.o
arm-none-symbianelf-ld -Ttext 0x10010000 -e t_main --no-undefined -o build/arm/port.elf build/arm/all.o build/arm/stub.o $(arm-none-symbianelf-gcc -print-libgcc-file-name) 2>&1 | grep -v "size of symbol" | head -${LN:-30}; arm-none-symbianelf-size build/arm/port.elf
# save states: the code at two other places, high up as on the phone (pc/astate.sh)
for k in "h1 0x0a820000" "h2 0x0ab53000"; do set -- $k; arm-none-symbianelf-ld -Ttext $2 -Tdata 0x400000 -e t_main --no-undefined -o build/arm/$1.elf build/arm/all.o build/arm/stub.o $(arm-none-symbianelf-gcc -print-libgcc-file-name) 2>&1 | grep -v "size of symbol"; done
# the same at the phone's addresses (code 0x8000 read-only, data 0x400000, nothing at 0): AT=phone pc/arun.sh ...
[ build/arunp -nt pc/run.c ] || gcc -O2 -w -DB0=0u -I$D/include pc/run.c -o build/arunp $D/lib/libunicorn.so.2 -Wl,-rpath,$D/lib || exit 1
arm-none-symbianelf-ld -Ttext 0x8000 -Tdata 0x400000 -e t_main --no-undefined -o build/arm/phone.elf build/arm/all.o build/arm/stub.o $(arm-none-symbianelf-gcc -print-libgcc-file-name) 2>&1 | grep -v "size of symbol" | head
