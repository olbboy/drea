import json,subprocess as sp,struct
def api(r):
  j=json.loads(sp.run(['curl','-sSfL','-m','20',f'https://huggingface.co/api/models/{r}?blobs=true'],capture_output=True).stdout);return {s['rfilename']:s['size'] for s in j['siblings'] if s['rfilename'].endswith('.safetensors')}
def hd(r,f):
  g=lambda a,b:sp.run(['curl','-sSfL','-m','30','-r',f'{a}-{b}',f'https://huggingface.co/{r}/resolve/main/{f}'],capture_output=True).stdout
  n=struct.unpack('<Q',g(0,7))[0];return json.loads(g(8,7+n)) if n<9e6 else {}
for b,i in [('Qwen/Qwen2.5-3B','Qwen/Qwen2.5-3B-Instruct'),('Qwen/Qwen2.5-7B','Qwen/Qwen2.5-7B-Instruct'),('Qwen/Qwen2.5-7B','Qwen/Qwen2.5-Coder-7B-Instruct'),('HuggingFaceTB/SmolLM2-360M','HuggingFaceTB/SmolLM2-360M-Instruct')]:
  x,y=api(b),api(i);print(b,'|',i,len(x),len(y),'files same names and sizes:',x==y)
  same=tot=0
  for f in y:
    if f in x:
      p,q=hd(b,f),hd(i,f);tot+=len(q);same+=sum(p.get(k,{}).get('shape')==v.get('shape') and p.get(k)==v for k,v in q.items())
  print('   header entries identical incl. position',same,'of',tot)
