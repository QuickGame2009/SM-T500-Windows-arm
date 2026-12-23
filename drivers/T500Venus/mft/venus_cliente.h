// venus_cliente.h - hablar con el driver T500Venus desde un programa.  Las ordenes: ../../common/t500venus.h
#pragma once
#include <windows.h>
#include <winioctl.h>
#include <cstring>
#include "../../common/t500venus.h"
#include "../../common/t500video.h"

class Venus {
    HANDLE m_h = INVALID_HANDLE_VALUE;
    DWORD Pide(DWORD cod, const void *e, DWORD te, void *s, DWORD ts)
    {
        DWORD n = 0;
        return DeviceIoControl(m_h, cod, const_cast<void *>(e), te, s, ts, &n, nullptr) ? 0 : GetLastError();
    }
    DWORD Conectar()
    {
        if (m_h == INVALID_HANDLE_VALUE) {
            m_h = CreateFileW(L"\\\\.\\T500Venus", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
            if (m_h == INVALID_HANDLE_VALUE) return GetLastError();
        }
        return 0;
    }
public:
    ~Venus() { if (m_h != INVALID_HANDLE_VALUE) CloseHandle(m_h); }
    // Todas devuelven 0 si va bien o el error de Windows (ERROR_BUSY: reintentar)
    DWORD Abrir(ULONG codec, ULONG ancho, ULONG alto)
    {
        VENUS_ABRIR a = { T500VENUS_VERSION, codec, ancho, alto };
        if (DWORD e = Conectar()) return e;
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
    // Texto para el registro del driver; error si no se esta midiendo
    DWORD Nota(const char *t) { DWORD e = Conectar(); return e ? e : Pide(IOCTL_VENUS_NOTA, t, (DWORD)strlen(t) + 1, nullptr, 0); }
    // El video en su capa de la pantalla (t500video.h).  datos: la NV12 si no es una imagen de Venus
    DWORD Mostrar(const VIDEO_MOSTRAR &m, void *datos = nullptr, ULONG tam = 0) { DWORD e = Conectar(); return e ? e : Pide(IOCTL_VIDEO_MOSTRAR, &m, sizeof(m), datos, tam); }
    DWORD Sitio(const VIDEO_MOSTRAR &m) { return Pide(IOCTL_VIDEO_SITIO, &m, sizeof(m), nullptr, 0); }
    DWORD Quitar() { return m_h == INVALID_HANDLE_VALUE ? 0 : Pide(IOCTL_VIDEO_QUITAR, nullptr, 0, nullptr, 0); }
    DWORD Estado(VIDEO_ESTADO *v) { DWORD e = Conectar(); return e ? e : Pide(IOCTL_VIDEO_ESTADO, nullptr, 0, v, sizeof(*v)); }
    void Cerrar() { if (m_h != INVALID_HANDLE_VALUE) Pide(IOCTL_VENUS_CERRAR, nullptr, 0, nullptr, 0); }
};
