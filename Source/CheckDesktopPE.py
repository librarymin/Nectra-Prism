"""Validate Windows resource directory and compare embedded examples byte for byte."""
import struct,hashlib
from pathlib import Path
root=Path(__file__).resolve().parent.parent
data=(root/'PrismEditor.exe').read_bytes()
u=lambda i:struct.unpack_from('<I',data,i)[0]
s=lambda i:struct.unpack_from('<H',data,i)[0]
p=u(60)
assert data[p:p+4]==b'PE\0\0' and s(p+4)==0x8664 and s(p+24)==523 and s(p+24+68)==2
start=p+24+s(p+20)
def off(addr):
 for i in range(start,start+40*s(p+6),40):
  if 0<=addr-u(i+12)<u(i+16):return u(i+20)+addr-u(i+12)
 raise ValueError('missing section')
base=off(u(p+24+112+16))
def table(t):
 n=s(t+12)+s(t+14)
 return {u(i):base+(u(i+4)&0x7fffffff) for i in range(t+16,t+16+8*n,8)}
resources=table(base)
assert {3,10,14,16}.issubset(resources)
print('Windows x64 GUI / icon and version resources present')
for k,name in [(101,'Desk.wav'),(102,'Interference.wav')]:
 l=next(iter(table(table(resources[10])[k]).values()))
 i=off(u(l))
 assert data[i:i+u(l+4)]==(root/'Samples'/name).read_bytes()
 print('RCDATA',k,name,u(l+4),'identical')
print('SHA256',hashlib.sha256(data).hexdigest())
