# prueba.t5v: 'T5V1', ancho, alto, n paquetes, n fotogramas, tamanos[n], crc32[f], datos
# Antes:
#   ffmpeg -f lavfi -i testsrc2=size=640x360:rate=30:duration=2 -pix_fmt yuv420p -c:v libx264 -profile:v high -bf 2 -g 30 -b:v 1500k -bsf:v h264_metadata=aud=insert p.h264
#   ffmpeg -i p.h264 -fps_mode passthrough -pix_fmt nv12 -f rawvideo p.nv12
import re,struct,zlib,sys
h=open('p.h264','rb').read(); w,a=640,360
pos=[m.start() for m in re.finditer(b'\0\0\0\1\x09',h)]; assert pos[0]==0
au=[h[x:y] for x,y in zip(pos,pos[1:]+[len(h)])]
y=open('p.nv12','rb').read(); t=w*a*3//2; assert len(y)%t==0
crc=[zlib.crc32(y[i:i+t]) for i in range(0,len(y),t)]
assert len(set(crc))==len(crc)
open('prueba.t5v','wb').write(struct.pack('<4s4I',b'T5V1',w,a,len(au),len(crc))+struct.pack('<%dI'%len(au),*map(len,au))+struct.pack('<%dI'%len(crc),*crc)+b''.join(au))
print(len(au),len(crc),max(map(len,au)))
