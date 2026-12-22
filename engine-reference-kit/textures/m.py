import subprocess,time,re,os,numpy as np
from PIL import Image
import sys
if len(sys.argv)<2: sys.exit("usage: python3 m.py <path to the bc7enc executable>")
E=sys.argv[1]
def z(b,l=19): return len(subprocess.run(["zstd",f"-{l}","-c"],input=b,capture_output=True).stdout)
def psnr(a,b): 
    e=((a.astype(float)-b.astype(float))**2).mean(); return 99 if e==0 else 10*np.log10(255**2/e)
print(f"{'image':18}{'mode':22}{'enc_s':>7}{'GPU KiB':>9}{'zstd19 KiB':>11}{'PSNR':>7}{'max err':>8}{'exact px%':>10}")
for n in ["pixelart","sprite_straight","sprite_premul","msdf_like","sdf"]:
    src=np.array(Image.open(n+".png").convert("RGBA")); raw=src.tobytes()
    print(f"{n:18}{'raw RGBA8':22}{0:7.2f}{len(raw)/1024:9.0f}{z(raw)/1024:11.1f}{99:7.1f}{0:8d}{100:10.1f}")
    for m,args in [("BC7",["-C"]),("BC7 RDO z0.5 -e",["-C","-e","-z0.5"]),("BC7 RDO z1 -e",["-C","-e","-z1.0"]),("BC7 RDO z4 -e",["-C","-e","-z4.0"]),("BC1",["-1"])]:
        if m=="BC1" and n.startswith("sprite"): continue
        for f in("o.dds","o.png"): 
            if os.path.exists(f): os.remove(f)
        t=time.time(); r=subprocess.run([E,n+".png","o.dds","o.png"]+args,capture_output=True,text=True); dt=time.time()-t
        if not os.path.exists("o.png"): print(m,(r.stdout+r.stderr)[-500:]); break
        full=open("o.dds","rb").read(); off=len(full)-(131072 if m=="BC1" else 262144); b=full[off:]; dec=np.frombuffer(subprocess.run(["./dec","1" if m=="BC1" else "7",str(off)],input=full,capture_output=True).stdout,np.uint8).reshape(512,512,4)
        c=3 if n in("msdf_like","sdf") else 4
        e=np.abs(src[...,:c].astype(int)-dec[...,:c].astype(int))
        print(f"{'':18}{m:22}{dt:7.2f}{len(b)/1024:9.0f}{z(b)/1024:11.1f}{psnr(src[...,:c],dec[...,:c]):7.1f}{e.max():8d}{100*(e.max(-1)==0).mean():10.1f}")
