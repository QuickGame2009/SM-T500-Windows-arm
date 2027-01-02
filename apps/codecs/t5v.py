"""t5v.py video salida.t5v : paquetes tal cual, y CRC de las imagenes que da ffmpeg, para prueba.exe codec"""
import av,struct,subprocess,sys,zlib
from av.bitstream import BitStreamFilterContext as B
c=av.open(sys.argv[1]);s=c.streams.video[0];w,h=s.width,s.height;n=s.codec_context.name
cod={'h264':1,'hevc':2,'libdav1d':0,'vp9':3,'libvpx-vp9':3}[n]
f=B({1:'h264_mp4toannexb',2:'hevc_mp4toannexb',3:'null'}[cod],s)
p=[]
def pon(l):
    for k in l: p.append((round(float(k.pts*k.time_base)*1e6),bytes(k)))
for k in c.demux(s):
    if k.size: pon(f.filter(k))
pon(f.filter(None))
t0=min(t for t,_ in p);p=[(t-t0,d) for t,d in p]
q=subprocess.Popen(['ffmpeg','-loglevel','error','-i',sys.argv[1],'-pix_fmt','nv12','-fps_mode','passthrough','-f','rawvideo','-'],stdout=subprocess.PIPE);crc=0;tam=0
while b:=q.stdout.read(1<<20): crc=zlib.crc32(b,crc);tam+=len(b)
im=tam//(w*h*3//2);assert tam==im*w*h*3//2
open(sys.argv[2],'wb').write(b'T5V1'+struct.pack('<5I',cod,w,h,im,crc)+b''.join(struct.pack('<IQ',len(d),t)+d for t,d in p))
print(sys.argv[2],n,w,h,'imagenes',im,'paquetes',len(p),'%08X'%crc)
