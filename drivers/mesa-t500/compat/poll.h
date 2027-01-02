#pragma once
struct pollfd { int fd; short events, revents; };
#define POLLIN 1
#define POLLERR 8
#define POLLNVAL 32
static inline int poll(struct pollfd *p, unsigned long n, int t) { (void)p; (void)n; (void)t; return -1; }
