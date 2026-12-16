import struct
import numpy as np

class Reader:
    def __init__(self,b):self.b=b;self.o=0
    def read(self,fmt):
        size=struct.calcsize('<'+fmt);v=struct.unpack_from('<'+fmt,self.b,self.o);self.o+=size
        return v[0] if len(v)==1 else v
    def raw(self,n):b=self.b[self.o:self.o+n];self.o+=n;return b
    def string(self):return self.raw(self.read('I')).decode('ascii').rstrip('\0')


def parts(data):
 r=Reader(data);header=r.read('5I');r.read('B');gs=[[{} for _ in range(r.read('I'))] for _ in range(r.read('I'))];at=[r.read('4H') for _ in range(r.read('I'))];r.read('I');stride,n=r.read('II');vb=r.raw(stride*n);ib=np.frombuffer(r.raw(r.read('I')*2),dtype='<u2');r.read('I')
 for g in gs:
  for l in g:r.read('9f' if header[1]==6 else '6f');r.read('I')
 for gi,g in enumerate(gs):
  for li,l in enumerate(g):
   for mi in range(r.read('I')):
    mode=r.read('I');fx=r.string();tech=r.string();maps=[r.string() for _ in range(r.read('I'))];vs,idx,ni,nv,_,_=r.read('6I')
    
    a={u:(o,t) for f,o,t,u in at if not f}
    v=np.array([struct.unpack_from('<3f',vb,i*stride+a[0][0]) for i in range(vs,vs+nv)])
    uv=np.array([struct.unpack_from('<2f',vb,i*stride+a[5][0]) for i in range(vs,vs+nv)])
    grp=None
    yield gi,li,mi,v,uv,grp,ib[idx:idx+ni].reshape(-1,3),maps
