#pragma once
/* numeros de ioctl como en Linux: aqui solo sirven para reconocerlos */
#define _IOC(d,t,n,s) (((d)<<30)|((s)<<16)|((t)<<8)|(n))
#define _IO(t,n) _IOC(0u,(t),(n),0u)
#define _IOW(t,n,s) _IOC(1u,(t),(n),(unsigned)sizeof(s))
#define _IOR(t,n,s) _IOC(2u,(t),(n),(unsigned)sizeof(s))
#define _IOWR(t,n,s) _IOC(3u,(t),(n),(unsigned)sizeof(s))
#define _IOC_NR(x) ((x)&0xff)
#ifndef T500_IOCTL
#define T500_IOCTL
static inline int ioctl(int fd, unsigned long r, ...) { (void)fd; (void)r; return -1; }
#endif
