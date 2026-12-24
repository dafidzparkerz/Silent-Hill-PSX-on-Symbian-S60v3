# two.py a.ppm b.ppm x y w h out.png: the same part of two pictures, enlarged, with the mean colours
import sys
from PIL import Image
import numpy as np
a,b=[Image.open(f).convert('RGB') for f in sys.argv[1:3]];x,y,w,h=map(int,sys.argv[3:7]);print(a.size,b.size);k=max(1,640//w)
im=Image.new('RGB',(w*k*2+8,h*k))
for i,q in enumerate((a,b)):
    q=q.crop((x,y,x+w,y+h));z=np.array(q).reshape(-1,3);print(z.mean(0).round(1),np.unique(z,axis=0)[:12].tolist());im.paste(q.resize((w*k,h*k),0),(i*(w*k+8),0))
im.save(sys.argv[7])
