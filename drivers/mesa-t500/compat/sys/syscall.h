#pragma once
#ifdef __cplusplus
extern "C"
#endif
__declspec(dllimport) unsigned long __stdcall GetCurrentThreadId(void);
#define SYS_gettid 0
#define syscall(x) ((int)GetCurrentThreadId())
