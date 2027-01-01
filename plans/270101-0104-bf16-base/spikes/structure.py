import json,struct,math,numpy as np
def H(c): p=c[c>0]/c.sum(); return float(-(p*np.log2(p)).sum())
r=np.random.default_rng(1)
def bf(x): return (x.astype('<f4').view('<u4')>>16).astype(np.int64)
print('Gauss known scale, bits/weight', [round(H(np.bincount(bf(r.normal(0,s,20_000_000)),minlength=65536)),3) for s in (.015,.02,.028)])
p='models/Qwen2.5-3B-Instruct/model-00001-of-00002.safetensors'
f=open(p,'rb'); n=struct.unpack('<Q',f.read(8))[0]; h=json.loads(f.read(n))
for k in ['model.layers.5.self_attn.q_proj.weight','model.layers.5.self_attn.o_proj.weight','model.layers.12.mlp.up_proj.weight','model.layers.20.mlp.down_proj.weight','model.layers.12.mlp.gate_proj.weight']:
  if k not in h: print('no',k); continue
  a,b=h[k]['data_offsets']; f.seek(8+n+a); u=np.frombuffer(f.read(b-a),'<u2')
  print(k,h[k]['shape'],'sign+7 fraction entropy',round(H(np.bincount((u&127)|((u>>8)&128),minlength=256)),3))
  X=(u.astype('<u4')<<16).view('<f4').reshape(h[k]['shape']).astype('f8')
  for _ in range(3): X/=np.sqrt((X**2).mean(1,keepdims=True)); X/=np.sqrt((X**2).mean(0,keepdims=True))
  m,c=X.shape; s=np.linalg.eigvalsh(X@X.T if m<=c else X.T@X)[::-1]; e=np.cumsum(s)/s.sum(); N=len(s)
  best=max((-.5*math.log2(max(1-e[q-1],1e-12))-q*(m+c)/(m*c)*b_,q,b_) for q in range(1,N//2) for b_ in (4,6,8))
  print('  corr row-neighbour %.4f col %.4f'%((X[:,1:]*X[:,:-1]).mean(),(X[1:]*X[:-1]).mean()),'R2 at rank 1/16: %.3f 1/4: %.3f'%(e[N//16],e[N//4]),'optimistic net gain bits %.3f rank %d at %d bits'%best)
# drop k low fraction bits (rounded): entropy per weight and noise relative to the weights
f.seek(8+n+h['model.layers.12.mlp.up_proj.weight']['data_offsets'][0]); a,b=h['model.layers.12.mlp.up_proj.weight']['data_offsets']
u=np.frombuffer(f.read(b-a),'<u2').astype('u4'); F=lambda z:(z.astype('<u4')<<16).view('<f4')
for k in range(4):
  v=u if k==0 else ((u+(1<<(k-1)))>>k)<<k
  print('drop',k,'bits: %.2f bit'%H(np.bincount(v,minlength=65537)),'rms error %.3f%%'%(100*np.sqrt(((F(v)-F(u))**2).mean()/(F(u)**2).mean())))
