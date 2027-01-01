import random,subprocess as sp
from concurrent.futures import ThreadPoolExecutor as T
n=600000; r=random.Random(1)
# odd values: every 16-bit pattern, NaN, zeros, unrelated base
import struct
allv=struct.pack('<65536H',*range(65536)); rnd=r.randbytes(n)
b=open('B','rb').read(n);i=open('I','rb').read(n)
cases=[(allv,allv[::-1]),(rnd,i),(b,rnd),(b,b),(bytes(n),i),(b,bytes(n)),(b[:2],i[:2]),(rnd,r.randbytes(n))]
for q,(x,y) in enumerate(cases):
  open('cb','wb').write(x);open('ci','wb').write(y)
  a=sp.run(['./delta-san','e','cb','ci','cz','2'],capture_output=True,text=True);d=sp.run(['./delta-san','d','cb','cz','co','2'],capture_output=True,text=True)
  assert a.returncode==d.returncode==0 and open('co','rb').read()==y,(q,a.stderr[-600:],d.stderr[-600:])
print(len(cases),'odd cases exact')
open('cb','wb').write(b);open('ci','wb').write(i);sp.run(['./delta-san','e','cb','ci','cz','2'],capture_output=True);z=open('cz','rb').read()
def one(s):
  q=random.Random(s);g=bytearray(z)
  if s%4==0:g=g[:q.randrange(len(g))]
  else:
    for _ in range(q.choice((1,1,5))):g[q.randrange(16,3000 if s%2 else len(g))]=q.randrange(256)
  open(f'x{s}','wb').write(g);p=sp.run(['./delta-san','d','cb',f'x{s}',f'y{s}','2'],capture_output=True,text=True)
  if p.returncode==0:return 'exact' if open(f'y{s}','rb').read()==i else 'WRONG'
  return 'refused' if p.returncode==1 and 'ERROR' not in p.stderr and 'runtime' not in p.stderr else 'CRASH '+p.stderr[:600]
from collections import Counter
with T(8) as t:print(Counter(t.map(one,range(300))))
