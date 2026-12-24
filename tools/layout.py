#!/usr/bin/env python3
# layout.py pc|arm [PROG ...]: where every variable goes. The game relies on neighbours, and the engine on fixed places, so each variable gets the place
# it has in the original, taken from the byte exact MIPS build in ../ref. Data that is not C yet comes from there too, as assembler text with its pointers.
# Writes build/<target>/<PROG>.lay (for the linker script) and build/<target>/<PROG>/raw_*.s
import sys,os,re,struct,glob,bisect
from collections import defaultdict
os.chdir(os.path.dirname(os.path.realpath(__file__))+'/..');sys.path.insert(0,'tools')
R='../ref/build/USA/'
SCR={'KONAMI':('1ST/B_KONAMI.BIN','screens/b_konami'),'OPTION':('VIN/OPTION.BIN','screens/option'),'SAVELOAD':('VIN/SAVELOAD.BIN','screens/saveload'),'STFROLL':('VIN/STF_ROLL.BIN','screens/stf_roll'),'STREAM':('VIN/STREAM.BIN','screens/stream')}
class Elf:
    def __init__(s,f):
        d=s.d=open(f,'rb').read();so,=struct.unpack_from('<I',d,32);n,x=struct.unpack_from('<HH',d,48);s.sec=[]
        for i in range(n):s.sec.append(list(struct.unpack_from('<10I',d,so+40*i)))
        st=s.sec[x][4]
        for q in s.sec:q.append(s.str(st+q[0]))
        s.syms=[]
        for q in s.sec:
            if q[1]==2:
                b=s.sec[q[6]][4]
                for o in range(q[4],q[4]+q[5],16):
                    nm,v,z,inf,oth,sh=struct.unpack_from('<IIIBBH',d,o);s.syms.append((s.str(b+nm),v,z,inf,sh))
    def str(s,o):return s.d[o:s.d.index(0,o)].decode('latin1')
    def rel(s,i):                                   # relocations of section i: offset -> (type, symbol)
        r={}
        for q in s.sec:
            if q[1]==9 and q[7]==i:
                for o in range(q[4],q[4]+q[5],8):a,k=struct.unpack_from('<II',s.d,o);r[a]=(k&255,s.syms[k>>8])
        return r
def refsyms(f):
    m=defaultdict(set)
    for n,v,z,inf,sh in Elf(f).syms:
        if n and inf&15<3 and v>=0x80000000 and not n.endswith('.NON_MATCHING'):m[re.sub(r'\.\d+$','',n)].add(v)
    return m
_eng=None
def engsyms():
    global _eng
    if _eng is None:
        _eng=refsyms(R+'out/SLUS_007.07.elf')
        for k,v in refsyms(R+'out/1ST/BODYPROG.BIN.elf').items():_eng[k]|=v
    return _eng
def info(p):
    if p=='ENGINE':return None,['main','bodyprog'],0x80010000
    if p in SCR:return R+'out/'+SCR[p][0]+'.elf',[SCR[p][1]],0x800C9578 if p in('KONAMI',) else 0x801E2600
    return R+'out/VIN/%s.BIN.elf'%p,['maps/'+p.lower()],0x800C9578
def name_of(names,w):                               # C name for an address of the console
    if w<0x800C9578:c=[n for n,a in engsyms().items() if w in a and not n.startswith('D_')];return c[0] if c else None
    if w>=0x80180000:return 'g_ram+0x%x'%(w-0x80000000)
    c=[(max(x for x in a if x<=w),n) for n,a in names.items() if any(0x800C9578<=x<=w for x in a) and not re.search('_(START|END|SIZE|VRAM)|^L8|^jtbl',n)]
    if not c:return None
    v,n=max(c);return n+('+%d'%(w-v) if w>v else '')
def raw(p,dirs,base,tgt,names,log):                 # the data that is not C: list of (address, size, section name)
    r=[]
    for d in dirs:
        b={'main':0x80010000-0x800,'bodyprog':0x80024B60}.get(d,base)
        for f in sorted(glob.glob(R+'asm/USA/%s/data/*.s.o'%d)):
            e=Elf(f)
            for i,q in enumerate(e.sec):
                if q[10] not in('.data','.rodata','.bss') or not q[5]:continue
                lab=defaultdict(list)
                for n,v,z,inf,sh in e.syms:
                    if sh==i and n and inf&15!=3 and not n.endswith('.NON_MATCHING'):lab[v].append(n)
                m=re.match(r'([0-9A-F]+)\.',os.path.basename(f));k=os.path.basename(f).split('.')[0]
                if m:at=b+int(m.group(1),16)
                else:
                    v,n=[(v,n[0]) for v,n in lab.items()][0];at=min(names[n])-v
                nob=q[1]==8;d_=b'' if nob else e.d[q[4]:q[4]+q[5]];rel=e.rel(i);sec='.data.raw_%s_%s'%(os.path.basename(d),k);out=['.section %s,"aw",%%progbits'%sec,'.balign 4' if at%4==0 else '.balign 1'];o=0
                while o<q[5]:
                    for n in lab.get(o,[]):out.append('.globl %s\n%s:'%(n,n))
                    if o in rel:
                        t,sy=rel[o];w,=struct.unpack_from('<I',d_,o)
                        if t!=2:raise SystemExit('%s: relocation %d'%(f,t))
                        n=sy[0]
                        if not n or sy[3]&15==3:           # inside a section
                            n='1f';raise SystemExit('%s: section relocation'%f)
                        out.append('.long %s%s'%(n,'+%d'%w if w else ''));o+=4;continue
                    e2=min([x for x in list(lab)+list(rel) if x>o]+[q[5]])
                    if nob:out.append('.space %d'%(e2-o));o=e2;continue
                    x=o+(-(at+o)%4);pt=None                      # an address that the data holds as a bare number: up to there, then the name
                    while x+4<=e2 and p[:3]=='MAP' and not pt:
                        w,=struct.unpack_from('<I',d_,x)
                        if 0x80010000<=w<0x80200000 and w!=0x80808080:
                            nm=name_of(names,w)
                            if nm:pt=(x,nm);break
                        x+=4
                    if pt:
                        if pt[0]>o:out.append('.byte '+','.join(str(c) for c in d_[o:pt[0]]))
                        out.append('.long '+pt[1]);o=pt[0]+4;continue
                    for x in range(o,e2):
                        if (at+x)%4==0 and x+4<=e2:
                            w,=struct.unpack_from('<I',d_,x)
                            if 0x80010000<=w<0x80200000 and w not in(0x80808080,):log.append('%s: pointer %08x at %08x stays a number'%(p,w,at+x))
                    out.append('.byte '+','.join(str(c) for c in d_[o:e2]));o=e2
                for n in lab.get(q[5],[]):out.append('.globl %s\n%s:'%(n,n))
                s='build/%s/%s/raw_%s_%s.s'%(tgt,p,os.path.basename(d),k);t='\n'.join(out)+'\n'
                if not os.path.exists(s) or open(s).read()!=t:open(s,'w').write(t)
                r.append((at,q[5],s[:-2]+'.o',sec))
    return r
def undefined(tgt,p):                               # names used and not defined in the program's own objects
    d,u=set(),set()
    for o in glob.glob('build/%s/%s/*.o'%(tgt,p)):
        for n,v,z,inf,sh in Elf(o).syms:
            if n and inf&15!=3:(d if sh else u).add(n)
    return u-d
def defined(tgt,ds):
    return {n for d in ds for o in glob.glob('build/%s/%s/*.o'%(tgt,d)) for n,v,z,inf,sh in Elf(o).syms if sh and inf>>4 and n}
HI={}
def extras(tgt,p,names,base,size):                  # variables without a first value, past the end of the file, and names for places inside others: name -> address
    r={}
    if p!='ENGINE':
        for n in undefined(tgt,p):
            a=[x for x in names.get(n,()) if x>=base]
            if a and x_ok(n,p):r[n]=min(a)
    else:
        import build;have=defined(tgt,['ENGINE','lib']);un=undefined(tgt,'ENGINE')
        for n in un:
            if n in names and n not in have and n[:2] in('D_','g_'):r[n]=min(names[n])   # the rest are functions of the libraries
        for q in build.PROGS:
            if q=='ENGINE':continue
            f,_,b=info(q);nn=refsyms(f)
            for n in undefined(tgt,q):
                a=[x for x in nn.get(n,()) if x<0x800C9578]
                if a and n not in have and not [x for x in nn[n] if x>=b]:r.setdefault(n,min(a))
        own=set(re.findall(r'\b(\w+)\(',''.join(open(x).read() for x in glob.glob('src/*.c'))));ov=defined(tgt,[x for x in build.PROGS if x!='ENGINE']);r={n:a for n,a in r.items() if n not in FUN and n not in own and not (n in ov and a>=0x800C9578)}
    return r
def ownf():return set(re.findall(r'\b(\w+)\(',''.join(open(x).read() for x in glob.glob('src/*.c'))))
def x_ok(n,p):return n not in engdef() and n not in FUN and n not in ownf()
_ed=None
def engdef():
    global _ed
    if _ed is None:_ed=defined(TGT,['ENGINE','lib'])|defined(TGT,[x for x in ('STFROLL',)])
    return _ed
FUN=set('StCdIntrFlag g_mapHdr g_ram g_scratch g_gte mips_hi mips_lo'.split());TGT='pc'
def run(tgt,p):
    log=[];f,dirs,base=info(p);names=engsyms() if p=='ENGINE' else refsyms(f);pl=[];un=[]
    allv=sorted({v for s in names.values() for v in s})
    for s,at in [(x,None) for x in glob.glob('build/%s/%s/raw_*.s'%(tgt,p))]:pass
    pl+=raw(p,dirs,base,tgt,names,log);rawn=[(a,z) for a,z,_,_ in pl]
    for o in sorted(glob.glob('build/%s/%s/*.o'%(tgt,p))):
        if os.path.basename(o).startswith('raw_'):continue
        for q in Elf(o).sec:
            n=q[10];m=re.match(r'\.(data|bss|rodata)\.(.+)$',n)
            if n in('.data','.bss') and q[5]:un.append('%s %s %d'%(o,n,q[5]))
            if not m or n.startswith('.rodata.str') or not q[5]:continue
            v=m.group(2);v=re.sub(r'^\.L__const\.|^\.compound.*|^\.Lswitch.*','',v)
            if not v:continue
            k=v if v in names else re.sub(r'\.\d+$','',v).split('.')[-1];c=names.get(k)
            if not c:un.append('%s %s %d'%(o,n,q[5]));continue
            if len(c)>1:un.append('%s %s %d: %d places'%(o,n,q[5],len(c)));continue
            pl.append((min(c),q[5],o,n))
    fend=base+(os.path.getsize(f[:-4]) if f else 0);ex=extras(tgt,p,names,base,0)
    cov=sorted((a,a+z) for a,z,_,_ in pl);cs=[a for a,_ in cov];evs={}
    for n,a in ex.items():
        if not (0x80010000<=a<0x80200000):log.append('%s: %s at %08x left out'%(p,n,a));continue
        if p!='ENGINE' and a>=fend:pl.append((a,4,None,n))
        evs[n]=a
    pl.sort(key=lambda x:(x[0],-x[1],x[2] or ''));out=[];end=0;prev=None;segs=[]
    lo=min(a for a,*_ in pl) if pl else base
    # a gap of more than 4 KB is the program's code: left out (not in the engine, whose places are fixed)
    off=0x80000000 if p=='ENGINE' else lo&~15
    for a,z,o,n in pl:
        if o is None:
            if a>=end and end and end<fend and p!='ENGINE' and fend-end>4096:off+=(fend-end)&~15;end=fend
            segs.append((a,off));end=max(end,a+z);continue
        segs.append((a,off))
        if a<end:log.append('%s: %s %s at %08x reaches into the one before it, %s, by %d'%(p,o,n,a,prev,end-a));un.append('%s %s %d: no room'%(o,n,z));continue
        if p!='ENGINE' and end and a-end>4096:off+=(a-end)&~15;segs[-1]=(a,off)
        i=bisect.bisect_right(allv,a);room=allv[i]-a if i<len(allv) else 1<<30
        if z>room+3 and not n.startswith('.data.raw'):log.append('%s: %s %s is %d long, the original has room for %d'%(p,o,n,z,room))
        out.append('. = 0x%x; %s(%s)'%(a-off,o,n));end=a+z;prev=n
    t='\n'.join(out)+'\n'
    for n,a in sorted(evs.items()):
        o2=off if not segs or p=='ENGINE' else ([k for x,k in segs if x<=a] or [segs[0][1]])[-1];t+='%s = @P@_orig + 0x%x;\n'%(n,a-o2)
    if p=='ENGINE':t+='. = 0x200000;\n'
    elif evs and max(evs.values())>=fend:t+='. = 0x%x;\n'%(max(max(evs.values())+4096,end)-off)
    q='build/%s/%s.lay'%(tgt,p)
    if not os.path.exists(q) or open(q).read()!=t:open(q,'w').write(t)
    return p,len(out),un,log
if __name__=='__main__':
    import build
    TGT=sys.argv[1]
    for p in sys.argv[2:] or build.PROGS:
        p,n,un,log=run(sys.argv[1],p);print('%s: %d placed, %d not'%(p,n,len(un)))
        if os.environ.get('V'):print(''.join('   '+x+'\n' for x in un+log)[:6000],end='')
