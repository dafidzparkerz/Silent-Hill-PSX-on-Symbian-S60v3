#!/bin/bash
# ubl.sh: all different places of the notes "UB" and "NULL" of the last runs: function, file:line, and the line itself
cd "$(dirname "$(readlink -f "$0")")/.."; grep -haE '\] (UB|NULL)' build/run/mk/*/stdout | awk '{print $2=="UB"?$4" "$3:$3" null_read"}' | sort | uniq -c > build/ub.txt
python3 - <<'P'
import subprocess,collections,os
R=[l.split() for l in open('build/ub.txt')];A=os.path.expanduser('~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-addr2line')
o=subprocess.run([A,'-f','-e','build/shpc']+['0x%x'%(int(r[1],16)-(r[2]!='null_read')) for r in R],capture_output=True,text=True).stdout.split('\n');C=collections.Counter()
for i,r in enumerate(R):C[(o[2*i],o[2*i+1].split(' ')[0],r[2])]+=int(r[0])
for (f,p,k),n in sorted(C.items(),key=lambda x:x[0][1]):
    f_,_,l=p.rpartition(':')
    try:s=open(f_,errors='replace').read().split('\n')[int(l)-1].strip() if l!='0' else ''
    except(OSError,IndexError,ValueError):s=''
    print(n,k,f,p.split('/src/')[-1],'|',s[:150])
P
