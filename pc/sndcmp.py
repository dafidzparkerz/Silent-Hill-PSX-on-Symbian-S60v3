# sndcmp.py our.pcm (22050) ref.pcm (44100) out.png: spectrograms of both, one above the other, and the loudness of every second after lining them up
import sys,numpy as np
from PIL import Image
a=np.fromfile(sys.argv[1],'<i2').reshape(-1,2).astype(float);b=np.fromfile(sys.argv[2],'<i2').reshape(-1,2).astype(float);b=b[:len(b)//2*2].reshape(-1,2,2).mean(1)
def sp(x):
    m=x.mean(1);n=1024;h=512;k=(len(m)-n)//h;f=np.stack([np.abs(np.fft.rfft(m[i*h:i*h+n]*np.hanning(n)))[:512] for i in range(k)]);return np.log10(f+1)
A,B=sp(a),sp(b);ea,eb=A.mean(1),B.mean(1);best=(-9,0)
for d in range(-700,700):
    i0=max(0,d);j0=max(0,-d);n=min(len(ea)-i0,len(eb)-j0)
    if n<400:continue
    x,y=ea[i0:i0+n],eb[j0:j0+n];c=np.corrcoef(x,y)[0,1]
    if c>best[0]:best=(c,d)
c,d=best;i0=max(0,d);j0=max(0,-d);n=min(len(A)-i0,len(B)-j0);A,B=A[i0:i0+n],B[j0:j0+n]
print('envelope correlation %.3f, ours later by %.2f s, common %.1f s, spectrum correlation %.3f'%(c,d*512/22050,n*512/22050,np.corrcoef(A.ravel(),B.ravel())[0,1]))
def im(X):
    s=max(1,n//1200);Y=X[:n//s*s].reshape(-1,s,512).mean(1).T[::-1][::2];return Image.fromarray(np.clip(Y/5.2*255,0,255).astype('uint8'))
p,q=im(A),im(B);o=Image.new('L',(p.width,p.height*2+6),128);o.paste(p,(0,0));o.paste(q,(0,p.height+6));o.save(sys.argv[3])
r=lambda x,o_,k:np.sqrt((x[o_+k*22050:o_+(k+1)*22050]**2).mean())
print('second ours/original:',' '.join('%d:%.0f/%.0f'%(k,r(a,i0*512,k),r(b,j0*512,k)) for k in range(0,int(n*512/22050)-1,4)))
