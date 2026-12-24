#!/usr/bin/env python3
# fcast.py: constants with a floating point part that do not fit in the integer they are turned into (the console's compiler wraps them, ours may give anything)
import sys,os,re,glob
os.chdir(os.path.dirname(os.path.realpath(__file__))+'/..');R={'s32':(31,32),'int':(31,32),'u32':(32,32),'q3_12':(15,16),'s16':(15,16),'q19_12':(31,32),'u16':(16,16),'s8':(7,8),'u8':(8,8),'q7_8':(15,16),'q8_7':(15,16),'q23_8':(31,32),'q20_12':(32,32)}
s=set();n=0
for f in glob.glob('build/pc/*/*.i.c'):
    ln=0;src=''
    for l in open(f,encoding='utf-8',errors='replace'):
        m=re.match(r'# (\d+) "([^"]*)"|#line (\d+) "([^"]*)"',l)
        if m:ln=int(m[1] or m[3])-1;src=m[2] or m[4];continue
        ln+=1
        for m in re.finditer(r'\((s32|u32|int|s16|u16|s8|u8)\)\s*\(',l):
            d=0;i=m.end()-1
            for j in range(i,len(l)):
                d+=(l[j]=='(')-(l[j]==')')
                if d==0:break
            e=l[i:j+1]
            if '.' not in e:continue
            e2=re.sub(r'(\d+\.\d*|\.\d+|\d+)f\b',r'\1',e);e2=re.sub(r'\((?:s32|int|float|q\w+)\)','',e2)
            if not re.fullmatch(r'[\d\s.()+\-*/<]+',e2):continue
            n+=1
            try:v=eval(e2)
            except Exception:continue
            hi,_=R[m[1]];lo=0 if m[1][0]=='u' else -2**hi
            if m[1]=='u32' and v<0 or not lo-1<v<2**hi:s.add('%s:%d (%s)%s = %.1f'%(src.replace('build/gsrc/',''),ln,m[1],e[:60],v))
print('\n'.join(sorted(s)));print(n,'constants,',len(s),'too big')
