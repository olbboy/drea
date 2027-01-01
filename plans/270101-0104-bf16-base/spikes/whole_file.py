import json,struct,sys,zlib,subprocess as sp,os,numpy as np
from collections import Counter
bp,ip=sys.argv[1:3]
def rd(p):
  d=open(p,'rb').read();n=struct.unpack('<Q',d[:8])[0];h=json.loads(d[8:8+n]);h.pop('__metadata__',0);return d,8+n,h
B,bo,bh=rd(bp);I,io,ih=rd(ip)
print('tensors',len(bh),len(ih),Counter(x['dtype'] for x in ih.values()),Counter(x['dtype'] for x in bh.values()))
def base_for(ih,size):      # base bytes laid out as the target's
  o=bytearray(size)
  for k,x in ih.items():
    y=bh.get(k)
    if y and (y['dtype'],y['shape'])==(x['dtype'],x['shape']): a,e=x['data_offsets'];c,_=y['data_offsets'];o[a:e]=B[bo+c:bo+c+e-a]
    else: print('no match',k)
  return bytes(o)
open('sB','wb').write(base_for(ih,len(I)-io));open('sI','wb').write(I[io:])
for _ in range(3): print(sp.run(['./delta','e','sB','sI','sZ'],capture_output=True,text=True).stderr.strip())
hz=zlib.compress(I[:io],9);arc=struct.pack('<I',len(hz))+hz+open('sZ','rb').read();open('s.arc','wb').write(arc)
del I
arc=open('s.arc','rb').read();n=struct.unpack('<I',arc[:4])[0];hd=zlib.decompress(arc[4:4+n]);h=json.loads(hd[8:]);h.pop('__metadata__',0)
open('sB2','wb').write(base_for(h,max(x['data_offsets'][1] for x in h.values())));open('sZ2','wb').write(arc[4+n:])
for _ in range(3): r=sp.run(['./delta','d','sB2','sZ2','sO'],capture_output=True,text=True);print(r.stdout,r.stderr.strip())
open('s.out','wb').write(hd+open('sO','rb').read())
T=os.path.getsize(ip);print('FILE',T,'->',len(arc),'%.2f%% smaller'%(100-100*len(arc)/T))
b=np.fromfile('sB','<u2');i=np.fromfile('sI','<u2');F=lambda z:(z.astype('<u4')<<16).view('<f4').astype('f8')
print('same %.1f%%'%(100*(b==i).mean()));g={}
for k,x in ih.items():
  a,e=(v//2 for v in x['data_offsets']);p,q=F(b[a:e]),F(i[a:e]);s=g.setdefault(k.split('.')[-2],[0,0,0,0]);s[0]+=((p-q)**2).sum();s[1]+=(p**2).sum();s[2]+=e-a;s[3]+=(b[a:e]==i[a:e]).sum()
for k,s in g.items():print('%-26s %10d weights, diff %.2f%%, same %.1f%%'%(k,s[2],100*(s[0]/s[1])**.5,100*s[3]/s[2]))
