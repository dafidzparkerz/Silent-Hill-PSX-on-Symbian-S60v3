#!/usr/bin/env python3
# points.py: the places where the doors between the maps lead to, from the user's own files -> build/points.txt: map x word z name from
import glob,struct,os,re
os.chdir(os.path.dirname(os.path.realpath(__file__))+'/../..');N=[os.path.basename(f)[:-4] for f in sorted(glob.glob('ref/build/USA/out/VIN/MAP*.BIN'))];S=set();own={}
for k,m in enumerate(N):
    d=open('ref/build/USA/out/VIN/%s.BIN'%m,'rb').read();txt=open('ref/build/USA/out/VIN/%s.BIN.map'%m,errors='replace').read()
    B=int(re.search(r'0x0*(800[0-9a-f]{5})\s+g_MapOverlayHdr',txt)[1],16) if re.search(r'0x0*(800[0-9a-f]{5})\s+g_MapOverlayHdr',txt) else 0x800C9578
    base=0x800C9578;u=lambda a,f='<I':struct.unpack_from(f,d,a-base);P,E=u(B+0x1c)[0],u(B+0x24)[0]
    own[k]=[u(P+12*i,'<iIi') for i in range(min(3,max(1,(E-P)//12)))]
    a=E
    for i in range(200):
        rq,cf,tr,mp,it,_,w=u(a,'<hhbBBBI') if 0<=a-base<len(d)-12 else (0,0,-1,0,0,0,0)
        if (tr<<28>>28 if tr&8==0 else -1)==-1 and tr&15==15:break
        if w&31==5:
            x,p,z=u(P+12*(w>>5&255),'<iIi');S.add((w>>25&63,x,p,z,k))
        a+=12
S|={(k,x,p,z,k) for k in own if k not in {s[0] for s in S} for x,p,z in own[k]};S=sorted(S);open('port/build/points.txt','w').write(''.join('%d %d %u %d %s from %s\n'%(m,x,p,z,N[m] if m<len(N) else '?',N[k]) for m,x,p,z,k in S))
print(len(S),'places; maps without:',[N[i] for i in range(43) if i not in {s[0] for s in S}],'bad',[s for s in S if s[0]>42][:4])
