import numpy as np
from PIL import Image, ImageDraw, ImageFont
rng=np.random.default_rng(7)
def pre(a):
    a=a.astype(np.float32); a[...,:3]=np.round(a[...,:3]*a[...,3:]/255); return a.astype(np.uint8)
# 1 pixel art: 32x32 symmetric sprites, 16-colour palette, per-pixel noise dithering, atlas 512
pal=np.array([[0,0,0,0],[20,12,28,255],[68,36,52,255],[48,52,109,255],[78,74,78,255],[133,76,48,255],[52,101,36,255],[208,70,72,255],[117,113,97,255],[89,125,206,255],[210,125,44,255],[133,149,161,255],[109,170,44,255],[210,170,153,255],[109,194,202,255],[222,238,214,255]],np.uint8)
at=np.zeros((512,512),int)
for y in range(16):
    for x in range(16):
        cols=rng.choice(np.arange(1,16),5,replace=False); g=rng.random((16,8)); m=g>0.42; s=np.where(m,cols[rng.integers(0,5,(16,8))],0); s=np.hstack([s,s[:,::-1]]); at[y*32+8:y*32+24,x*32+8:x*32+24]=s
Image.fromarray(pal[at]).save("pixelart.png")
# 2 painted sprite with soft alpha: kodak photo in soft blob, straight + premultiplied
import sys
if len(sys.argv)<2: sys.exit("usage: python3 gen.py <any RGB photo of at least 512x512 pixels>")
k=np.array(Image.open(sys.argv[1]).convert("RGB").crop((0,0,512,512)))
yy,xx=np.mgrid[0:512,0:512]; th=np.arctan2(yy-256,xx-256); r=np.hypot(yy-256,xx-256); R=190+25*np.sin(5*th)+10*np.sin(13*th); a=np.clip((R-r)/3+.5,0,1)
S=np.dstack([k,(a*255).round()]).astype(np.uint8); S2=S.copy(); S2[S2[...,3]==0,:3]=0
Image.fromarray(S2).save("sprite_straight.png"); Image.fromarray(pre(S)).save("sprite_premul.png")
# 3 pseudo-MSDF: true 3-channel field, different edges per channel from glyph SDFs
from PIL import ImageFilter
import glob
fp=[f for f in glob.glob("/usr/share/fonts/**/*.ttf",recursive=True)]
f=ImageFont.truetype(sorted(fp)[0],40*8); print("font",sorted(fp)[0])
def edt(m):
    pts=None; from math import inf
    # brute small-range distance via repeated dilation at 8x supersample
    return m
W=512; big=Image.new("L",(W*4,W*4)); d=ImageDraw.Draw(big); f=ImageFont.truetype(sorted(fp)[0],180)
t="ABCDEFGHKMNPQRSTWXYZabdefghkmnpqrstwxyz0123456789"
for i,c in enumerate(t[:64]): d.text(((i%8)*256+60,(i//8)*256+20),c,fill=255,font=f)
m=np.array(big)>127
def dist(m,rng_=16):  # chamfer-free exact distance limited to range via offsets
    out=np.full(m.shape,rng_+1.0,np.float32); 
    off=sorted([(np.hypot(i,j),i,j) for i in range(-rng_,rng_+1) for j in range(-rng_,rng_+1) if np.hypot(i,j)<=rng_],reverse=True)
    for q,i,j in off: out[np.roll(m,(i,j),(0,1))]=q
    return out
sd=dist(m)-dist(~m); sd=sd.reshape(W,4,W,4).mean((1,3))/4
gx=np.gradient(sd,axis=1); gy=np.gradient(sd,axis=0)
def enc(v): return np.clip(v/4*.5+.5,0,1)*255
# three single-channel variants offset along gradient components: decorrelated channels near corners as in MSDF
M=np.dstack([enc(-sd),enc(-(sd+0.9*np.abs(gx*gy)*2)),enc(-(sd-0.9*np.abs(gx*gy)*2)),np.full((W,W),255.)]).round().astype(np.uint8)
Image.fromarray(M).save("msdf_like.png"); s=np.repeat(enc(-sd)[...,None],3,2); Image.fromarray(np.dstack([s,np.full((W,W),255.)]).round().astype(np.uint8)).save("sdf.png")
