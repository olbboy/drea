"""whole_file_rows.py base.safetensors tuned.safetensors dir: compress and restore a whole file; rows the base lacks go to drea -k lz"""
import json,struct,sys,zlib,os,subprocess as sp,numpy as np
bp,ip,D=sys.argv[1:4]
def rd(p):
  d=open(p,'rb').read();n=struct.unpack('<Q',d[:8])[0];h=json.loads(d[8:8+n]);h.pop('__metadata__',0);return d,8+n,h
B,bo,bh=rd(bp)
def spans(h):               # (start in data, length, start in base or None), in the order they lie
  o=[]
  for k,x in h.items():
    a,e=x['data_offsets'];y=bh.get(k);m=0
    if y and y['dtype']==x['dtype']=='BF16' and y['shape'][1:]==x['shape'][1:]:
      m=min(y['shape'][0],x['shape'][0])*(e-a)//x['shape'][0]; o.append((a,m,y['data_offsets'][0]))
    if m<e-a: o.append((a+m,e-a-m,None))
  o.sort(); assert sum(s[1] for s in o)==max(s[0]+s[1] for s in o); return o
def run(*a):
  r=sp.run(a,capture_output=True,text=True);assert r.returncode==0,(a,r.stdout,r.stderr);return r.stderr.strip()
def w(n,d): open(f'{D}/{n}','wb').write(d)
def rf(n): return open(f'{D}/{n}','rb').read()
def basebytes(s): return b''.join(B[bo+q:bo+q+n] for a,n,q in s if q is not None)
I,io,ih=rd(ip); s=spans(ih); assert io+sum(x[1] for x in s)==len(I)
w('b',basebytes(s));w('i',b''.join(I[io+a:io+a+n] for a,n,q in s if q is not None));rest=b''.join(I[io+a:io+a+n] for a,n,q in s if q is None)
print('not in base:',len(rest),'bytes')
for _ in range(3): print(run('./delta','e',f'{D}/b',f'{D}/i',f'{D}/z').split('\n'))
w('r',rest);run('./dr','c','-q','-k','lz',f'{D}/r',f'{D}/rz')
H=zlib.compress(I[:io],9);z,r=rf('z'),rf('rz');w('arc',struct.pack('<3I',len(H),len(z),len(r))+H+z+r)
A=rf('arc');x,y,q=struct.unpack('<3I',A[:12]);hd=zlib.decompress(A[12:12+x]);h=json.loads(hd[8:]);h.pop('__metadata__',0);s2=spans(h)
w('b2',basebytes(s2));w('z2',A[12+x:12+x+y]);w('rz2',A[12+x+y:])
for _ in range(3): print(run('./delta','d',f'{D}/b2',f'{D}/z2',f'{D}/o'))
run('./dr','d','-q',f'{D}/rz2',f'{D}/r2');o=rf('o');rr=rf('r2');out=bytearray();p=t=0
for a,n,c in s2:
  if c is None: out+=rr[t:t+n];t+=n
  else: out+=o[p:p+n];p+=n
print('SAME' if hd+out==I else 'DIFFERENT',len(I),'->',len(A),'%.2f%% smaller; rest %d of it'%(100-100*len(A)/len(I),q))
b,i=np.frombuffer(rf('b'),'<u2'),np.frombuffer(rf('i'),'<u2');F=lambda z:(z.astype('<u4')<<16).view('<f4').astype('f8')
print('same weights %.1f%%, all differ by %.2f%%, %.3f bit'%(100*(b==i).mean(),100*(((F(b)-F(i))**2).sum()/(F(b)**2).sum())**.5,len(z)*8/len(b)))
g={};p=0
for a,n,c in s:
  if c is None: continue
  k=[k for k,v in ih.items() if v['data_offsets'][0]==a][0].split('.')[-2];u,v=F(b[p//2:(p+n)//2]),F(i[p//2:(p+n)//2]);t=g.setdefault(k,[0,0]);t[0]+=((u-v)**2).sum();t[1]+=(u**2).sum();p+=n
print({k:'%.2f%%'%(100*(t[0]/t[1])**.5) for k,t in g.items()})
