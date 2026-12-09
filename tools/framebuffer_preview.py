#!/usr/bin/env python3
"""Convert byte-swapped panel RGB565 framebuffer dumps, matching web/app.js."""
from pathlib import Path
import sys
from PIL import Image, ImageDraw

def decode(path):
    raw=Path(path).read_bytes()
    if len(raw)!=240*240*2: raise ValueError('Expected a 240x240 RGB565 framebuffer')
    rgb=bytearray()
    for i in range(0,len(raw),2):
        c=int.from_bytes(raw[i:i+2],'big')
        rgb.extend(((c>>11)*255//31,((c>>5)&63)*255//63,(c&31)*255//31))
    return Image.frombytes('RGB',(240,240),bytes(rgb))

if __name__=='__main__':
    paths=[Path(p) for p in sys.argv[2:]]
    cols=min(3,len(paths)); rows=(len(paths)+cols-1)//cols
    out=Image.new('RGB',(cols*248,rows*264),(24,24,24)); d=ImageDraw.Draw(out)
    for i,p in enumerate(paths):
        x=i%cols*248+4;y=i//cols*264+4
        out.paste(decode(p),(x,y));d.text((x,y+242),p.stem,fill='white')
    out.save(sys.argv[1])
