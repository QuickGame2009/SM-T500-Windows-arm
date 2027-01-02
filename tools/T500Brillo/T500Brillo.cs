// T500Brillo — regulador de brillo en la bandeja del sistema para el Galaxy Tab A7 (SM-T500) con Windows.
// Escribe HKLM\SOFTWARE\T500Brillo\Brillo (0-100); el driver HimaxSpiTouch lo lee cada 200 ms y manda
// el brillo al panel.  No depende del driver de pantalla.
//   Clic en el icono: barra de brillo.   Clic derecho: niveles, iniciar con Windows, salir.
//   Ctrl+Alt+Flecha arriba / abajo: +10 / -10.
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Runtime.InteropServices;
using System.Windows.Forms;
using Microsoft.Win32;

static class Programa
{
    const string Clave = @"SOFTWARE\T500Brillo";
    const string Inicio = @"Software\Microsoft\Windows\CurrentVersion\Run";

    static NotifyIcon icono;
    static Ventana ventana;
    static int brillo = 50;

    [STAThread]
    static void Main()
    {
        bool nuevo;
        using (var m = new System.Threading.Mutex(true, "T500Brillo-unico", out nuevo))
        {
            if (!nuevo) return;
            Application.EnableVisualStyles();
            brillo = Leer();
            icono = new NotifyIcon { Icon = Sol(), Visible = true };
            ActualizarTexto();
            ventana = new Ventana();
            icono.MouseClick += (s, e) => { if (e.Button == MouseButtons.Left) ventana.Mostrar(); };

            var menu = new ContextMenuStrip();
            foreach (int n in new[] { 10, 25, 50, 75, 100 })
            {
                int v = n;
                menu.Items.Add(v + " %", null, (s, e) => Poner(v));
            }
            menu.Items.Add(new ToolStripSeparator());
            var auto = new ToolStripMenuItem("Iniciar con Windows") { Checked = ArrancaSolo() };
            auto.Click += (s, e) => { ArrancaSolo(!auto.Checked); auto.Checked = ArrancaSolo(); };
            menu.Items.Add(auto);
            menu.Items.Add("Salir", null, (s, e) => { icono.Visible = false; Application.Exit(); });
            icono.ContextMenuStrip = menu;

            var teclas = new Teclas();
            Application.Run();
            GC.KeepAlive(teclas);
        }
    }

    // Se relee siempre: el gobernador de T500Plataforma lo cambia al cambiar de modo (21-dic).
    public static int Actual { get { brillo = Leer(); ActualizarTexto(); return brillo; } }

    public static void Poner(int v)
    {
        if (v < 0) v = 0;
        if (v > 100) v = 100;
        brillo = v;
        try
        {
            // Solo se pide permiso para escribir valores (es lo que da instalar-brillo.cmd a Usuarios).
            using (var k = Registry.LocalMachine.OpenSubKey(Clave, RegistryKeyPermissionCheck.ReadWriteSubTree,
                                                            System.Security.AccessControl.RegistryRights.SetValue |
                                                            System.Security.AccessControl.RegistryRights.QueryValues))
            {
                if (k == null) throw new InvalidOperationException("no existe HKLM\\" + Clave);
                k.SetValue("Brillo", v, RegistryValueKind.DWord);
            }
        }
        catch (Exception ex)
        {
            icono.ShowBalloonTip(4000, "Brillo", "No se pudo guardar el brillo (" + ex.Message +
                "). Ejecuta instalar-brillo.cmd como administrador.", ToolTipIcon.Warning);
        }
        ActualizarTexto();
    }

    static int Leer()
    {
        try
        {
            using (var k = Registry.LocalMachine.OpenSubKey(Clave))
            {
                object o = k == null ? null : k.GetValue("Brillo");
                if (o is int) return Math.Max(0, Math.Min(100, (int)o));
            }
        }
        catch { }
        return 50;
    }

    static void ActualizarTexto() { icono.Text = "Brillo: " + brillo + " %"; }

    static bool ArrancaSolo()
    {
        using (var k = Registry.CurrentUser.OpenSubKey(Inicio))
            if (k != null && k.GetValue("T500Brillo") != null) return true;
        using (var k = Registry.LocalMachine.OpenSubKey(Inicio))     // lo pone primer-inicio para todos
            return k != null && k.GetValue("T500Brillo") != null;
    }

    static void ArrancaSolo(bool si)
    {
        using (var k = Registry.CurrentUser.CreateSubKey(Inicio))
        {
            if (si) k.SetValue("T500Brillo", "\"" + Application.ExecutablePath + "\"");
            else k.DeleteValue("T500Brillo", false);
        }
    }

    static Icon Sol()
    {
        var b = new Bitmap(32, 32);
        using (var g = Graphics.FromImage(b))
        {
            g.SmoothingMode = SmoothingMode.AntiAlias;
            g.Clear(Color.Transparent);
            using (var p = new Pen(Color.White, 3))
                for (int i = 0; i < 8; i++)
                {
                    double a = i * Math.PI / 4;
                    g.DrawLine(p, 16 + (float)(Math.Cos(a) * 10), 16 + (float)(Math.Sin(a) * 10),
                                  16 + (float)(Math.Cos(a) * 15), 16 + (float)(Math.Sin(a) * 15));
                }
            g.FillEllipse(Brushes.Gold, 9, 9, 14, 14);
            g.DrawEllipse(Pens.White, 9, 9, 14, 14);
        }
        return Icon.FromHandle(b.GetHicon());
    }

    // Barra de brillo que aparece encima de la barra de tareas.
    class Ventana : Form
    {
        readonly TrackBar barra;
        readonly Label texto;

        public Ventana()
        {
            FormBorderStyle = FormBorderStyle.None;
            ShowInTaskbar = false;
            TopMost = true;
            StartPosition = FormStartPosition.Manual;
            BackColor = Color.FromArgb(32, 32, 32);
            Size = new Size(380, 90);
            texto = new Label { ForeColor = Color.White, Font = new Font("Segoe UI", 12f), AutoSize = false,
                                Bounds = new Rectangle(16, 8, 348, 28), Text = "Brillo" };
            barra = new TrackBar { Minimum = 0, Maximum = 100, TickFrequency = 10, SmallChange = 1, LargeChange = 10,
                                   Bounds = new Rectangle(12, 40, 356, 45), BackColor = BackColor };
            barra.ValueChanged += (s, e) => { Programa.Poner(barra.Value); texto.Text = "Brillo: " + barra.Value + " %"; };
            Controls.Add(texto);
            Controls.Add(barra);
            Deactivate += (s, e) => Hide();
        }

        public void Mostrar()
        {
            barra.Value = Programa.Actual;
            texto.Text = "Brillo: " + barra.Value + " %";
            Rectangle w = Screen.PrimaryScreen.WorkingArea;
            Location = new Point(w.Right - Width - 12, w.Bottom - Height - 12);
            Show();
            Activate();
            barra.Focus();
        }
    }

    // Ctrl+Alt+Flecha arriba / abajo.
    class Teclas : NativeWindow
    {
        [DllImport("user32.dll")] static extern bool RegisterHotKey(IntPtr h, int id, uint mod, uint vk);
        const uint MOD_ALT = 1, MOD_CONTROL = 2, VK_UP = 0x26, VK_DOWN = 0x28;

        public Teclas()
        {
            CreateHandle(new CreateParams());
            RegisterHotKey(Handle, 1, MOD_CONTROL | MOD_ALT, VK_UP);
            RegisterHotKey(Handle, 2, MOD_CONTROL | MOD_ALT, VK_DOWN);
        }

        protected override void WndProc(ref Message m)
        {
            if (m.Msg == 0x0312)   // WM_HOTKEY
            {
                int id = m.WParam.ToInt32();
                Programa.Poner(Programa.Actual + (id == 1 ? 10 : -10));
            }
            base.WndProc(ref m);
        }
    }
}
