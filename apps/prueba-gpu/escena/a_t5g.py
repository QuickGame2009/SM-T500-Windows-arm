#!/usr/bin/env python3
"""a_t5g.py envio salida.t5g ancho alto : pasa lo grabado por el Mesa de prueba al formato que lee T500Gpu (tresd.h).  Tambien deja salida.rd para cffdump."""
import struct,sys
d=open(sys.argv[1],'rb').read();W,H=int(sys.argv[3]),int(sys.argv[4])
nc,nb=struct.unpack_from('<2I',d);o=8;cm=[];bo=[]
for i in range(nc): cm.append(struct.unpack_from('<2I',d,o));o+=8
for i in range(nb):
    a,s=struct.unpack_from('<2I',d,o);o+=8;bo.append((a,d[o:o+s]));o+=s
BASE=0x40000000;fin=max(a+len(b) for a,b in bo);mem=bytearray(fin-BASE)
for a,b in bo: mem[a-BASE:a-BASE+len(b)]=b
def u(a): return struct.unpack_from('<I',mem,a-BASE)[0]
# buscar donde pinta: registro RB_MRT0 (0x8822: BUF_INFO, PITCH, ARRAY_PITCH, BASE lo hi), siguiendo las ordenes
rt=[];vistos=set()
def anda(a,n):
    if (a,n) in vistos: return
    vistos.add((a,n));i=0
    while i<n:
        h=u(a+i*4);t=h>>28
        if t==4:
            c=h&0x7f;r=(h>>8)&0x3ffff
            for k in range(c):
                if r+k==0x8825: rt.append((u(a+(i+1+k)*4),(u(a+(i+1+k-2)*4) if k>=2 else 0)<<6))
        elif t==7:
            c=h&0x3fff;op=(h>>16)&0x7f
            if op in(0x3f,0x57): anda(u(a+(i+1)*4),u(a+(i+3)*4)&0xfffff)
            if op==0x5c:
                q={u(a+(i+1+k)*4):u(a+(i+2+k)*4) for k in range(0,c,2)}
                if 0x8825 in q: rt.append((q[0x8825],q.get(0x8823,0)<<6))
            if op==0x43:
                for k in range(0,c,3):
                    x=u(a+(i+1+k)*4)
                    if x&0xffff: anda(u(a+(i+2+k)*4),x&0xffff)
        else: raise SystemExit('cabecera rara %08x en %x+%x'%(h,a,i))
        i+=1+c
for a,s in cm: anda(a,s//4)
print('ordenes',[(hex(a),s) for a,s in cm],'memoria %d KB, %d trozos'%(len(mem)>>10,nb),'pinta en',{(hex(a),p) for a,p in rt})
with open(sys.argv[2][:-4]+'.rd','wb') as f:
    s=lambda t,b:f.write(struct.pack('<2I',t,len(b))+b)
    s(2,b'x\0\0\0');s(13,struct.pack('<I',610));s(14,struct.pack('<Q',0x06010000))
    for a,b in bo: s(3,struct.pack('<3I',a,len(b),0));s(12,b)
    for a,n in cm: s(6,struct.pack('<3I',a,n//4,0))
rt=[r for r in set(rt) if r[0]];assert len(rt)==1;(img,pitch),=rt
mem[img-BASE:img-BASE+pitch*H]=bytes(pitch*H)      # la imagen, vacia: tiene que hacerla la GPU
pg=[i for i in range(0,len(mem),4096) if any(mem[i:i+4096])]
ib=[x for a,s in cm for x in(a,s)]+[0]*(32-2*nc)
h=struct.pack('<4I32I5I',0x31473554,BASE,len(mem),nc,*ib,img-BASE,W,H,pitch,len(pg));h+=bytes(256-len(h))
with open(sys.argv[2],'wb') as f:
    f.write(h)
    for i in pg: f.write(struct.pack('<I',i>>12)+mem[i:i+4096])
print(sys.argv[2],256+len(pg)*4100,'bytes, paso',pitch)
