#include <windows.h>
#include <stdio.h>
int main(void){ char b[200]; DWORD n=sizeof b; FILE*f=fopen("x86.txt","w");
 LSTATUS s=RegGetValueA(HKEY_LOCAL_MACHINE,"SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}\\0099","UserModeDriverNameWow",RRF_RT_ANY,0,b,&n);
 fputs(s?"NO SE PUEDE: crear el dispositivo Direct3D en la Adreno (887A0004)\n":"DIRECT3D EN LA ADRENO: nivel B000\n",f); fclose(f); return s!=0; }
