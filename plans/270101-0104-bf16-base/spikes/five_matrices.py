import json,struct,os,subprocess,numpy as np
from concurrent.futures import ThreadPoolExecutor as T
U='https://huggingface.co/Qwen/Qwen2.5-3B/resolve/main/'
L='models/Qwen2.5-3B-Instruct/'
K=['model.layers.5.self_attn.q_proj.weight','model.layers.5.self_attn.o_proj.weight','model.layers.12.mlp.up_proj.weight','model.layers.20.mlp.down_proj.weight','model.layers.12.mlp.gate_proj.weight']
def get(name,a,b):
  o=subprocess.run(['curl','-sSfL','--retry','3','-m','400','--max-filesize','60000000','-r',f'{a}-{b-1}',U+name],capture_output=True)
  assert o.returncode==0 and len(o.stdout)==b-a,(o.returncode,len(o.stdout),o.stderr[-300:]); return o.stdout
S=['model-00001-of-00002.safetensors','model-00002-of-00002.safetensors']
where={}
for s in S:
  n=struct.unpack('<Q',get(s,0,8))[0]; assert n<5e6
  h=json.loads(get(s,8,8+n))
  for k in K:
    if k in h: where[k]=(s,8+n,h[k])
def fetch(k):
  s,o,m=where[k]; a,b=m['data_offsets']; p='base/'+k
  if not os.path.exists(p): open(p,'wb').write(get(s,o+a,o+b))
  return np.fromfile(p,'<u2')
loc={}
for s in S:
  f=open(L+s,'rb'); n=struct.unpack('<Q',f.read(8))[0]; h=json.loads(f.read(n))
  for k in K:
    if k in h: a,b=h[k]['data_offsets']; f.seek(8+n+a); loc[k]=(np.frombuffer(f.read(b-a),'<u2'),h[k])
with T(5) as t: B=dict(zip(K,t.map(fetch,K)))
def H(c): c=c[c>0]; p=c/c.sum(); return float(-(p*np.log2(p)).sum()),len(c)
def ordr(u): u=u.astype('i4'); m=u&32767; return np.where(u>>15,-m,m)
F=lambda z:(z.astype('<u4')<<16).view('<f4').astype('f8')
tot=w=al=0
for k in K:
  b=B[k]; i,m=loc[k]; assert where[k][2]['shape']==m['shape'] and where[k][2]['dtype']==m['dtype']=='BF16'
  n=len(i); d=ordr(i)-ordr(b); alone=H(np.bincount(i,minlength=65536))[0]
  ctx=(b&32767)>>5               # size of the base weight, quarter octaves
  bits=0
  order=np.argsort(ctx,kind='stable'); cs=ctx[order]; ds=d[order]; cut=np.flatnonzero(np.diff(cs))+1
  for g in np.split(ds,cut):
    e,q=H(np.unique(g,return_counts=True)[1]); bits+=len(g)*e+q*(4+.5*np.log2(len(g)))   # plus a table
  x,y=F(b),F(i); r=1-((y-x)**2).sum()/(y**2).sum()
  print(f'{k[13:]:28s} same {100*(d==0).mean():5.1f}%  rel diff {100*((y-x)**2).sum()**.5/(y**2).sum()**.5:5.2f}%  R2 {r:.4f}  alone {alone:.2f}  given base {bits/n:.2f} bit')
  tot+=bits; w+=n; al+=alone*n
print(f'TOTAL {w} weights: alone {al/w:.2f}, given base {tot/w:.2f} bit = {100*(1-tot/w/16):.1f}% smaller')
