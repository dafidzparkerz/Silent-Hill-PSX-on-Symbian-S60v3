#!/bin/bash
# build_symbian.sh [e6]: dist/SilentHill_S60v3.sisx, or with e6 dist/SilentHill_E6_640x480.sisx (Symbian^3, full screen, touch launcher) = the program alone. The game reads the user's own disc image from the folder Data\silenthill of the memory card.
# Machine paths can be put in ./local.env: SYMBIAN_ENV (script that sets EPOCROOT and PATH), SIGNKEY (.cer/.key without extension)
set -e; cd "$(dirname "$0")"; R=$(pwd); [ -f local.env ] && . ./local.env; . "${SYMBIAN_ENV:-$HOME/symbian/env.sh}"; E=${EPOCROOT%/}/epoc32; mkdir -p build dist symbian/sis
OUT=SilentHill_S60v3; MAP=silenthill; IDS=; if [ "$1" = e6 ]; then OUT=SilentHill_E6_640x480; MAP=silenthill_e6; IDS=$'\n[0x1028315F], 0, 0, 0, {"S60ProductID"}\n[0x20022E6D], 0, 0, 0, {"Symbian^3ProductID"}'; M=symbian/group/silenthill.mmp; cp $M build/mmp.keep; trap "cp $R/build/mmp.keep $R/symbian/group/silenthill.mmp" EXIT; echo 'MACRO           E6' >> $M; fi
bash pc/arm.sh; O=build/arm; V=$(sed -n 's/^#define VERSION "\([0-9]*\)\.\([0-9]*\)".*/\1,\2,0/p' symbian/src/main.cpp)
mkdir -p $E/release/armv5/urel;
rm -f $E/release/armv5/urel/silenthillcore.lib; arm-none-symbianelf-ar rcs $E/release/armv5/urel/silenthillcore.lib $O/all.o
rm -f $E/release/gcce/urel/silenthill.exe; (cd symbian/group; bldmake bldfiles; abld clean gcce urel; abld build gcce urel) > build/symbian.log 2>&1 || true
grep -iE "error|undefined ref|multiple def" build/symbian.log | head -40 || true; [ -f $E/release/gcce/urel/silenthill.exe ] || { tail -30 build/symbian.log; exit 1; }
cp $E/release/gcce/urel/silenthill.exe.map dist/$MAP.map
python3 - dist/$MAP.map <<'Q'
# the profiler and crash.txt look at gt_run - 0x30000 .. + 0x300000: all of the code must lie there
import re,sys
t=open(sys.argv[1]).read();a=int(re.search(r'0x(\w+) +gt_run\n',t)[1],16);b=int(re.search(r'0x(\w+) +PROVIDE \(_etext',t)[1],16)
if a-0x30000>0x8000 or b>a//0x1000*0x1000+0x300000:raise SystemExit('gt_run lies at %x, the code ends at %x: change the range in main.cpp'%(a,b))
Q
cat > symbian/sis/silenthill.pkg <<P
&EN
#{"Silent Hill"},(0xE0A7B00F),$V
%{"Port"}
:"Port"
[0x101F7961], 0, 0, 0, {"S60ProductID"}$IDS
"$E/release/gcce/urel/silenthill.exe" - "!:\\sys\\bin\\silenthill.exe"
"$E/data/z/resource/apps/silenthill.rsc" - "!:\\resource\\apps\\silenthill.rsc"
"$E/data/z/resource/apps/silenthill_aif.mbm" - "!:\\resource\\apps\\silenthill_aif.mbm"
"$E/data/z/private/10003a3f/apps/silenthill_reg.rsc" - "!:\\private\\10003a3f\\import\\apps\\silenthill_reg.rsc"
"$R/symbian/data/ui0.bin" - "!:\\data\\silenthill\\ui0.bin"
"$R/symbian/data/ui1.bin" - "!:\\data\\silenthill\\ui1.bin"
P
cd symbian/sis; K=${SIGNKEY:?put SIGNKEY=<path of the .cer/.key without extension> in local.env}; makesis silenthill.pkg silenthill.sis; signsis silenthill.sis $R/dist/$OUT.sisx $K.cer $K.key; rm -f silenthill.sis; ls -l $R/dist/*.sisx
