# Own measurement: rounded-box SDF coverage clamp(0.5-d) vs 32x32 supersampled truth. python3 -I rbox_sdf_test.py
import numpy as np
def sd(px,py,hw,hh,r):
    qx=np.abs(px)-hw+r; qy=np.abs(py)-hh+r
    return np.hypot(np.maximum(qx,0),np.maximum(qy,0))+np.minimum(np.maximum(qx,qy),0)-r
S=32; off=(np.arange(S)+.5)/S-.5
def run(hw,hh,r,deg,cx=.37,cy=.21,border=0):
    a=np.deg2rad(deg); c,s=np.cos(a),np.sin(a); R=int(np.hypot(hw,hh))+3
    y,x=np.mgrid[-R:R+1,-R:R+1].astype(float); L=lambda X,Y:((X-cx)*c+(Y-cy)*s,-(X-cx)*s+(Y-cy)*c)
    def d(X,Y):
        v=sd(*L(X,Y),hw,hh,r); return np.abs(v+border/2)-border/2 if border else v
    cov=np.clip(.5-d(x,y),0,1); T=np.zeros_like(x)
    for oy in off:
        for ox in off: T+=d(x+ox,y+oy)<0
    T/=S*S; e=np.abs(cov-T); m=(T>0)&(T<1)|(e>.01); return e[m].mean(),e.max(),(cov.sum()-T.sum())/T.sum()*100
print("half-size     r  rot border | mean err  max err  area err %")
for hw,hh,r,b in [(50,20,8,0),(50,20,0,0),(50,20,2,0),(50,20,8,1),(50,.5,0,0),(50,.25,0,0),(50,.1,0,0)]:
    for deg in (0,10,45):
        m=run(hw,hh,r,deg,border=b); print(f"{hw:4}x{hh:<6} {r:2} {deg:4} {b:5}  | {m[0]:.4f}   {m[1]:.4f}   {m[2]:+.2f}")
