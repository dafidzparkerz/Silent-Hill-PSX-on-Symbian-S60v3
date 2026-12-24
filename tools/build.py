#!/usr/bin/env python3
# build.py pc|arm [program ...]: the game's programs (ENGINE = main + bodyprog, five screens, 43 maps), one object file per source file in build/<target>/<PROG>/
import sys,os,re,subprocess,hashlib
from concurrent.futures import ThreadPoolExecutor
os.chdir(os.path.dirname(os.path.realpath(__file__))+'/..');sys.path.insert(0,'tools')
import asmc,patches
NDK=os.path.expanduser('~/Android/Sdk/ndk/28.2.13676358/toolchains/llvm/prebuilt/linux-x86_64/bin/')
S='../decomp/';G='build/gsrc/'
SCREENS={'KONAMI':'b_konami','OPTION':'option','SAVELOAD':'saveload','STFROLL':'stf_roll','STREAM':'stream'}
MAPS=sorted(x for x in os.listdir(S+'src/maps') if re.match(r'map\d_s\d\d$',x))
PROGS=['ENGINE']+list(SCREENS)+[m.upper() for m in MAPS]
def wr(p,t):
    if os.path.exists(p) and open(p,encoding='utf-8').read()==t:return
    os.makedirs(os.path.dirname(p),exist_ok=True);open(p,'w',encoding='utf-8').write(t)
def sources():
    used=set()
    for r in('src','include'):
        for d,_,fs in os.walk(S+r):
            for f in fs:
                if not f.endswith(('.c','.h','.inc')):continue
                p=d+'/'+f;q=p[len(S):];wr(G+q,patches.apply(q,open(p,encoding='utf-8').read(),used))
    miss=set(patches.P)-used
    if miss:raise SystemExit('patches for nothing: %s'%miss)
def cfiles(d):return sorted(os.path.relpath(x+'/'+f,S+'src')[:-2] for x,_,fs in os.walk(S+'src/'+d) for f in fs if f.endswith('.c'))
def yamlc(y):                                       # the C files of a program, as its segment map names them
    t=open(S+'configs/USA/%s.yaml'%y).read();b=re.search(r'src_path:\s*src/(\S+)',t).group(1);r=[]
    for m in re.finditer(r'(?m)^\s*- \[\w+,\s*c,\s*([^\]\s]+)\]',t):
        x=os.path.normpath(b+'/'+m.group(1))
        if x not in r and x not in patches.SKIP:r.append(x)
    return r
def units(p):
    if p=='ENGINE':return yamlc('main')+yamlc('bodyprog')
    if p in SCREENS:return yamlc('screens/'+SCREENS[p])
    return yamlc('maps/'+p.lower())
def flags(tgt):
    c='-std=gnu89 -fno-zero-initialized-in-bss -fdata-sections -fkeep-persistent-storage-variables -fms-extensions -funsigned-char -fno-strict-aliasing -fwrapv -fno-delete-null-pointer-checks -fno-builtin -fno-common -ffreestanding -w -Wno-int-conversion -Wno-incompatible-function-pointer-types -Wno-implicit-function-declaration -Wno-implicit-int -Wno-return-mismatch -ferror-limit=8 '
    if tgt=='pc':return [NDK+'i686-linux-android21-clang']+(c+'-O1 -g -fno-pic -fstack-protector-all -fno-omit-frame-pointer -mno-sse').split()+os.environ.get('XF','').split()
    return [NDK+'clang']+(c+'--target=armv6-none-eabi -mcpu=arm1136jf-s -marm -mfloat-abi=soft -mno-unaligned-access -fomit-frame-pointer -fno-vectorize -fno-slp-vectorize -fno-unwind-tables -fno-asynchronous-unwind-tables -fno-addrsig -fno-ident -DPHONE -mno-global-merge -O2').split()
def unalign(o):                                     # variables lie where the original has them: no extra alignment for big arrays
    import struct
    d=bytearray(open(o,'rb').read());so,=struct.unpack_from('<I',d,32);n,=struct.unpack_from('<H',d,48);sx,=struct.unpack_from('<H',d,50);st,=struct.unpack_from('<I',d,so+40*sx+16)
    for i in range(n):
        a,=struct.unpack_from('<I',d,so+40*i);k,=struct.unpack_from('<I',d,so+40*i+32)
        if d[st+a:st+a+5] in(b'.data',b'.roda') and k>4:struct.pack_into('<I',d,so+40*i+32,4)
    open(o,'wb').write(d)
def sjis(t):                                        # the game's text is Shift-JIS: such characters become escapes
    def q(m):
        s=m.group(0)
        if s.isascii():return s
        return re.sub(r'[^\x00-\x7f]+',lambda k:''.join('\\%03o'%b for b in k.group(0).encode('cp932')),s)
    t=re.sub(r'"(?:\\.|[^"\\\n])*"',q,t);return t
COMMON=['src/gte.h','src/gteops.h','src/spad.h','tools/asmc.py','tools/build.py']
COM=''.join(open(x).read() for x in COMMON)
def flagsfile(tgt):return 'build/%s/flags'%tgt
def sameflags(tgt):                                 # the file of the last complete build says which options it had
    try:return open(flagsfile(tgt)).read()==' '.join(flags(tgt))
    except OSError:return False
def one(a):
    tgt,p,u=a;o='build/%s/%s/%s.o'%(tgt,p,u.replace('/','_'));os.makedirs(os.path.dirname(o),exist_ok=True);src=G+'src/'+u+'.c';F=flags(tgt)
    inc=['-nostdinc','-I'+G+'include','-I../ref/assets/USA','-I../ref/build/USA','-I'+G+'include/psyq','-I'+G+'include/decomp','-DVER_USA','-D_LANGUAGE_C','-DSKIP_ASM']
    if p.startswith('MAP'):inc+=['-D'+p,'-DOVL_MAP']
    try:                                            # nothing it was made from is newer: done
        m=os.stat(o+'.h').st_mtime
        if sameflags(tgt) and os.path.exists(o) and all(os.stat(x).st_mtime<=m for x in open(o+'.d').read().replace('\\\n',' ').split(':',1)[1].split()+COMMON):return None
    except(OSError,IndexError):pass
    e=subprocess.run(F+inc+['-MD','-MF',o+'.d','-MT','x','-E',src],capture_output=True,text=True,encoding='utf-8')
    if e.returncode:return (p,u,e.stderr)
    try:t=asmc.run(sjis(patches.post(u,e.stdout)),u)
    except SystemExit as x:return (p,u,'asmc: %s'%x)
    t='#include "gte.h"\n#line 1 "%s"\n'%src+t;h=hashlib.md5((t+' '.join(F)+COM).encode('utf-8')).hexdigest()
    if os.path.exists(o) and os.path.exists(o+'.h') and open(o+'.h').read()==h:os.utime(o+'.h');return None
    i=o[:-2]+'.i.c';open(i,'w',encoding='utf-8').write(t)
    e=subprocess.run(F+['-Isrc','-c',i,'-o',o],capture_output=True,text=True,encoding='utf-8')
    if e.returncode:
        if os.path.exists(o+'.h'):os.remove(o+'.h')
        return (p,u,e.stderr)
    unalign(o)
    if tgt=='arm':subprocess.run([sys.executable,'-I','tools/armfix.py',o],check=True)
    open(o+'.h','w').write(h);return None
if __name__=='__main__':
    tgt=sys.argv[1];ps=sys.argv[2:] or PROGS;sources();js=[(tgt,p,u) for p in ps for u in units(p)];bad=0
    with ThreadPoolExecutor(os.cpu_count()) as ex:
        for r in ex.map(one,js):
            if r:
                bad+=1
                if bad<=int(os.environ.get('MAXE','25')):print('==',r[0],r[1]);print('\n'.join(l for l in r[2].split('\n') if 'error' in l or 'asmc' in l)[:700])
    if asmc.UN:print('unknown asm:\n '+'\n '.join(sorted(asmc.UN)))
    print(len(js)-bad,'ok,',bad,'failed')
    if bad:sys.exit(1)
    if not sys.argv[2:]:open(flagsfile(tgt),'w').write(' '.join(flags(tgt)))
