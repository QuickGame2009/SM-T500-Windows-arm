// T500Instalar.exe — crea un dispositivo raíz y le instala su driver (lo que hacía "devcon install").
//   T500Instalar instalar <archivo.inf> <hwid>     p. ej.  instalar T500UsbC.inf ROOT\T500UsbC
//   T500Instalar quitar <hwid>                      quita los dispositivos con ese hwid
//   T500Instalar ver <hwid>                         dice si existe y su estado
// Hay que ejecutarlo como administrador.
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
using System.Text;

static class T500Instalar
{
    const int DIGCF_PRESENT = 0x2, DIGCF_ALLCLASSES = 0x4;
    const int DICD_GENERATE_ID = 0x1;
    const int SPDRP_HARDWAREID = 0x1;
    const int DIF_REGISTERDEVICE = 0x19, DIF_REMOVE = 0x5;
    const int INSTALLFLAG_FORCE = 0x1;

    [StructLayout(LayoutKind.Sequential)]
    struct SP_DEVINFO_DATA { public int cbSize; public Guid ClassGuid; public int DevInst; public IntPtr Reserved; }

    [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool SetupDiGetINFClass(string inf, out Guid guid, StringBuilder name, int size, out int req);
    [DllImport("setupapi.dll", SetLastError = true)]
    static extern IntPtr SetupDiCreateDeviceInfoList(ref Guid guid, IntPtr hwnd);
    [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern IntPtr SetupDiGetClassDevs(IntPtr guid, string enumerator, IntPtr hwnd, int flags);
    [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool SetupDiCreateDeviceInfo(IntPtr set, string name, ref Guid guid, string desc, IntPtr hwnd, int flags, ref SP_DEVINFO_DATA d);
    [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool SetupDiSetDeviceRegistryProperty(IntPtr set, ref SP_DEVINFO_DATA d, int prop, byte[] buf, int size);
    [DllImport("setupapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool SetupDiGetDeviceRegistryProperty(IntPtr set, ref SP_DEVINFO_DATA d, int prop, out int type, byte[] buf, int size, out int req);
    [DllImport("setupapi.dll", SetLastError = true)]
    static extern bool SetupDiCallClassInstaller(int dif, IntPtr set, ref SP_DEVINFO_DATA d);
    [DllImport("setupapi.dll", SetLastError = true)]
    static extern bool SetupDiEnumDeviceInfo(IntPtr set, int i, ref SP_DEVINFO_DATA d);
    [DllImport("setupapi.dll", SetLastError = true)]
    static extern bool SetupDiDestroyDeviceInfoList(IntPtr set);
    [DllImport("newdev.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool UpdateDriverForPlugAndPlayDevices(IntPtr hwnd, string hwid, string inf, int flags, out bool reboot);
    [DllImport("cfgmgr32.dll")]
    static extern int CM_Get_DevNode_Status(out int status, out int problem, int devInst, int flags);

    static void Fallo(string que) { throw new Exception(que + ": " + new Win32Exception(Marshal.GetLastWin32Error()).Message); }

    // Recorre los dispositivos (también los no presentes) cuyo hwid coincide.
    static int Buscar(string hwid, Func<IntPtr, SP_DEVINFO_DATA, bool> accion)
    {
        IntPtr set = SetupDiGetClassDevs(IntPtr.Zero, null, IntPtr.Zero, DIGCF_ALLCLASSES);
        if (set == new IntPtr(-1)) Fallo("SetupDiGetClassDevs");
        int n = 0;
        try {
            var d = new SP_DEVINFO_DATA { cbSize = Marshal.SizeOf(typeof(SP_DEVINFO_DATA)) };
            byte[] buf = new byte[4096];
            for (int i = 0; SetupDiEnumDeviceInfo(set, i, ref d); i++) {
                int type, req;
                if (!SetupDiGetDeviceRegistryProperty(set, ref d, SPDRP_HARDWAREID, out type, buf, buf.Length, out req)) continue;
                foreach (string id in Encoding.Unicode.GetString(buf, 0, req).Split('\0'))
                    if (string.Equals(id, hwid, StringComparison.OrdinalIgnoreCase)) { n++; if (!accion(set, d)) return n; break; }
            }
        } finally { SetupDiDestroyDeviceInfoList(set); }
        return n;
    }

    static void Instalar(string inf, string hwid)
    {
        inf = System.IO.Path.GetFullPath(inf);
        if (Buscar(hwid, (s, d) => false) == 0) {
            Guid g; var nombre = new StringBuilder(64); int req;
            if (!SetupDiGetINFClass(inf, out g, nombre, nombre.Capacity, out req)) Fallo("SetupDiGetINFClass");
            IntPtr set = SetupDiCreateDeviceInfoList(ref g, IntPtr.Zero);
            if (set == new IntPtr(-1)) Fallo("SetupDiCreateDeviceInfoList");
            try {
                var d = new SP_DEVINFO_DATA { cbSize = Marshal.SizeOf(typeof(SP_DEVINFO_DATA)) };
                if (!SetupDiCreateDeviceInfo(set, nombre.ToString(), ref g, null, IntPtr.Zero, DICD_GENERATE_ID, ref d)) Fallo("SetupDiCreateDeviceInfo");
                byte[] ids = Encoding.Unicode.GetBytes(hwid + "\0\0");
                if (!SetupDiSetDeviceRegistryProperty(set, ref d, SPDRP_HARDWAREID, ids, ids.Length)) Fallo("SetupDiSetDeviceRegistryProperty");
                if (!SetupDiCallClassInstaller(DIF_REGISTERDEVICE, set, ref d)) Fallo("DIF_REGISTERDEVICE");
                Console.WriteLine("Dispositivo raíz creado: " + hwid + " (clase " + nombre + ")");
            } finally { SetupDiDestroyDeviceInfoList(set); }
        } else Console.WriteLine("El dispositivo ya existe; se actualiza el driver.");
        bool reboot;
        if (!UpdateDriverForPlugAndPlayDevices(IntPtr.Zero, hwid, inf, INSTALLFLAG_FORCE, out reboot)) Fallo("UpdateDriverForPlugAndPlayDevices");
        Console.WriteLine("Driver instalado." + (reboot ? " Hay que reiniciar." : ""));
    }

    static void Quitar(string hwid)
    {
        int n = Buscar(hwid, (s, d) => {
            if (!SetupDiCallClassInstaller(DIF_REMOVE, s, ref d)) Console.WriteLine("  no se pudo quitar uno: " + new Win32Exception(Marshal.GetLastWin32Error()).Message);
            return true;
        });
        Console.WriteLine(n == 0 ? "No hay ningún " + hwid : "Quitados: " + n);
    }

    static void Ver(string hwid)
    {
        int n = Buscar(hwid, (s, d) => {
            int st, pr;
            int r = CM_Get_DevNode_Status(out st, out pr, d.DevInst, 0);
            Console.WriteLine(r == 0 ? (pr == 0 ? "  presente, funcionando" : "  presente, problema " + pr) : "  no presente (desconectado o deshabilitado)");
            return true;
        });
        if (n == 0) Console.WriteLine("No existe " + hwid);
    }

    static int Main(string[] a)
    {
        try {
            if (a.Length == 3 && a[0] == "instalar") Instalar(a[1], a[2]);
            else if (a.Length == 2 && a[0] == "quitar") Quitar(a[1]);
            else if (a.Length == 2 && a[0] == "ver") Ver(a[1]);
            else { Console.WriteLine("Uso: T500Instalar instalar <inf> <hwid> | quitar <hwid> | ver <hwid>"); return 2; }
            return 0;
        } catch (Exception e) { Console.WriteLine("ERROR: " + e.Message); return 1; }
    }
}
