// venus_cliente.h - hablar con el driver T500Venus desde un programa.  Las ordenes: ../../common/t500venus.h
#pragma once
#include <windows.h>
#include <winioctl.h>
#include "../../common/t500venus.h"

class Venus {
    HANDLE m_h = INVALID_HANDLE_VALUE;
    DWORD Pide(DWORD cod, const void *e, DWORD te, void *s, DWORD ts)
    {
        DWORD n = 0;
        return DeviceIoControl(m_h, cod, const_cast<void *>(e), te, s, ts, &n, nullptr) ? 0 : GetLastError();
    }
public:
    ~Venus() { if (m_h != INVALID_HANDLE_VALUE) CloseHandle(m_h); }
    // Todas devuelven 0 si va bien o el error de Windows (ERROR_BUSY: reintentar)
    DWORD Abrir(ULONG codec, ULONG ancho, ULONG alto)
    {
        VENUS_ABRIR a = { T500VENUS_VERSION, codec, ancho, alto };
        if (m_h == INVALID_HANDLE_VALUE) {
            m_h = CreateFileW(L"\\\\.\\T500Venus", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (m_h == INVALID_HANDLE_VALUE) return GetLastError();
        }
        return Pide(IOCTL_VENUS_ABRIR, &a, sizeof(a), nullptr, 0);
    }
    // p empieza por un VENUS_DATOS con Tam ya puesto
    DWORD Datos(const void *p, ULONG n) { return Pide(IOCTL_VENUS_DATOS, p, n, nullptr, 0); }
    DWORD Esperar(ULONG ms, VENUS_AVISO *a) { return Pide(IOCTL_VENUS_ESPERAR, &ms, sizeof(ms), a, sizeof(*a)); }
    DWORD Imagen(ULONG indice, ULONG paso, void *sal, ULONG tam)
    {
        VENUS_IMAGEN i = { indice, paso };
        return Pide(IOCTL_VENUS_IMAGEN, &i, sizeof(i), sal, tam);
    }
    void Cerrar() { if (m_h != INVALID_HANDLE_VALUE) Pide(IOCTL_VENUS_CERRAR, nullptr, 0, nullptr, 0); }
};
