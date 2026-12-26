# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
# pair.py name : run (left) and reference (right) side by side per frame -> pairs/name.jpg
import sys,glob,os
from PIL import Image,ImageDraw,ImageChops,ImageStat
import os as _os; W=_os.environ['W']
n=sys.argv[1]; cols=int(sys.argv[2]) if len(sys.argv)>2 else 4
fs=sorted(glob.glob(f'{W}/run/{n}/s*.ppm'))
tw,th=180,135
rows=(len(fs)+cols-1)//cols
im=Image.new('RGB',(cols*(2*tw+8),rows*(th+14)),(40,40,40))
d=ImageDraw.Draw(im)
for i,f in enumerate(fs):
    a=Image.open(f).convert('RGB'); x=(i%cols)*(2*tw+8); y=(i//cols)*(th+14)
    im.paste(a.resize((tw,th)),(x,y+12))
    r=f.replace('/run/','/ref/'); lab=os.path.basename(f)[1:7].lstrip('0')
    if os.path.exists(r):
        b=Image.open(r).convert('RGB')
        if b.size[1]==a.size[1]+16 and b.size[0]==a.size[0]: b=b.crop((0,8,b.size[0],8+a.size[1]))
        im.paste(b.resize((tw,th)),(x+tw+1,y+12))
        if a.size==b.size:
            dv=sum(ImageStat.Stat(ImageChops.difference(a,b)).mean); lab+=' diff %.0f'%dv; print(lab,end='; ')
        else: lab+=' %dx%d/%dx%d'%(a.size+b.size)
    d.text((x+2,y),lab,fill=(255,255,0))
os.makedirs(f'{W}/pairs',exist_ok=True)
im.save(f'{W}/pairs/{n}.jpg',quality=70); print(im.size)
