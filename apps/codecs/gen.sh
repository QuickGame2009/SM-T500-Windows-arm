# fuente con movimiento, detalle, degradados y ruido
S(){ echo "testsrc2=s=$1:r=30:d=$2,format=yuv420p,noise=alls=6:allf=t"; }
M(){ echo "mandelbrot=s=$1:r=30,format=yuv420p,trim=duration=$2,hue=h=t*20"; }
F="ffmpeg -loglevel error -y -f lavfi"
$F -i "$(S 1920x1080 5)" -c:v libx265 -preset medium -crf 24 -x265-params log-level=error:bframes=4:keyint=60 -tag:v hvc1 h1080.mp4
$F -i "$(M 1280x720 5)" -c:v libx265 -preset slow -crf 20 -x265-params log-level=error:bframes=8:b-pyramid=1:wpp=1 -tag:v hvc1 h720.mp4
$F -i "$(S 854x480 4)" -c:v libx265 -preset medium -crf 26 -x265-params log-level=error:bframes=0 -tag:v hvc1 h480.mp4
$F -i "$(S 1920x1080 5)" -c:v libvpx-vp9 -b:v 6M -row-mt 1 -cpu-used 4 -auto-alt-ref 1 -lag-in-frames 16 v1080.webm
$F -i "$(M 1280x720 5)" -c:v libvpx-vp9 -b:v 3M -row-mt 1 -cpu-used 2 -auto-alt-ref 1 -lag-in-frames 25 v720.webm
$F -i "$(S 854x480 4)" -c:v libvpx-vp9 -b:v 1M -cpu-used 4 v480.webm
$F -i "$(M 1280x720 4)" -c:v libx264 -preset medium -crf 20 a720.mp4
