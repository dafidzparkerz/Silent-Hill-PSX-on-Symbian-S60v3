#!/usr/bin/env python3
# ovl.py pc|arm: src/ovl.h (screens and maps with their file numbers) and src/gteops.h (the geometry commands in use)
import sys,os,re,glob,struct
os.chdir(os.path.dirname(os.path.realpath(__file__))+'/..');sys.path.insert(0,'tools')
from layout import Elf,SCR;import build
T=sys.argv[1]
def put(f,t):
    if not os.path.exists(f) or open(f).read()!=t:open(f,'w').write(t)
if sys.argv[2:]==['gte']:
    ops=set()
    for f in glob.glob('build/lib/*.c'):ops|={int(x,16) for x in re.findall(r'GTE_CMD\(0x([0-9a-f]+)\)',open(f).read())}
    for f in glob.glob('build/%s/*/*.o'%T):
        for n,*_ in Elf(f).syms:
            if re.fullmatch(r'gte_0x[0-9a-f]{7}',n):ops.add(int(n[4:],16))
    ops|={0x0a00428,0x190003d}
    put('src/gteops.h',' '.join('GF(0x%07x)'%o for o in sorted(ops))+'\n');sys.exit()
en=dict(re.findall(r'(FILE_\w+) = (\d+)',open('../ref/assets/USA/fileenum.h.inc').read()));P=[p for p in build.PROGS if p!='ENGINE'];mx=[0,0];r=[]
for p in P:
    f='FILE_'+('1ST_B_KONAMI_BIN' if p=='KONAMI' else 'VIN_'+{'STFROLL':'STF_ROLL'}.get(p,p)+'_BIN');s={n:v for n,v,z,i,sh in Elf('build/%s/%s.o'%(T,p)).syms};k=0 if p.startswith('MAP') or p=='KONAMI' else 1
    mx[k]=max(mx[k],s[p+'_data1']-s[p+'_data0']);m=p.startswith('MAP');r.append('X(%s, %s, %d, %s)'%(p,en[f],k,p+'_hdr' if m else '0'))
h='/* made by tools/ovl.py */\n#define OVL_N %d\n#define OVL_MAX0 %d\n#define OVL_MAX1 %d\n#define OVLS \\\n%s\n'%(len(P),mx[0]+64,mx[1]+64,' \\\n'.join(r))
h+='#define X(p, f, s, h) extern char p##_data0[], p##_data1[], p##_bss0[], p##_bss1[], p##_hdr[];\nOVLS\n#undef X\n#define X(p, f, s, h) { #p, f, s, p##_data0, p##_data1, p##_bss0, p##_bss1, h },\nstatic const struct { const char *name; int file, slot; char *d0, *d1, *b0, *b1, *hdr; } s_ovl[] = { OVLS };\n#undef X\nextern unsigned g_FileTable[][3];\n#define ovl_sector(i) ((int)(g_FileTable[i][0] & 0x7ffff))\n'
put('build/%s/ovl.h'%T,h);print('data: maps up to %d, screens up to %d bytes'%tuple(mx))
