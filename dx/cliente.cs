using System; using System.Runtime.InteropServices; using System.Threading; using Microsoft.Win32.SafeHandles;
public static class Cliente {
 [DllImport("kernel32",CharSet=CharSet.Unicode,SetLastError=true)] static extern SafeFileHandle CreateFile(string n,uint a,uint s,IntPtr p,uint d,uint f,IntPtr t);
 [DllImport("kernel32",SetLastError=true)] static extern bool DeviceIoControl(SafeFileHandle h,uint c,byte[] i,int ni,IntPtr o,int no,IntPtr n,ref NativeOverlapped ov);
 [DllImport("kernel32",SetLastError=true)] static extern bool GetOverlappedResultEx(SafeFileHandle h,ref NativeOverlapped ov,out int n,int ms,bool al);
 [DllImport("kernel32")] static extern bool CancelIoEx(SafeFileHandle h,IntPtr o);
 [DllImport("cfgmgr32",CharSet=CharSet.Unicode)] static extern int CM_Get_Device_Interface_List_Size(out int n,ref Guid g,string d,int f);
 [DllImport("cfgmgr32",CharSet=CharSet.Unicode)] static extern int CM_Get_Device_Interface_List(ref Guid g,string d,char[] b,int n,int f);
 static uint C(uint f){return (0x22u<<16)|(f<<2);} static SafeFileHandle h; const int EV=65536;
 static NativeOverlapped Nuevo(out ManualResetEvent e){e=new ManualResetEvent(false);var o=new NativeOverlapped();o.EventHandle=e.SafeWaitHandle.DangerousGetHandle();return o;}
 static string Pide(uint f,byte[] i,int cabe,int ms,out byte[] sale){ManualResetEvent e;var o=Nuevo(out e);IntPtr b=Marshal.AllocHGlobal(Math.Max(cabe,16));sale=null;int n=0;bool ok=DeviceIoControl(h,C(f),i,i==null?0:i.Length,b,cabe,IntPtr.Zero,ref o);int er=Marshal.GetLastWin32Error();
  if(!ok&&er!=997)return "error "+er;if(!GetOverlappedResultEx(h,ref o,out n,ms,false)){er=Marshal.GetLastWin32Error();if(er==258||er==996){CancelIoEx(h,IntPtr.Zero);GetOverlappedResultEx(h,ref o,out n,5000,false);return "espera";}return "error "+er;}
  sale=new byte[n];Marshal.Copy(b,sale,0,n);return "bien "+n;}
 static byte[] Ses(int id,int tipo,int exacta,int cada){var p=new byte[4*6+4*10+268+256];BitConverter.GetBytes(p.Length).CopyTo(p,0);BitConverter.GetBytes(5).CopyTo(p,4);BitConverter.GetBytes(id).CopyTo(p,8);BitConverter.GetBytes(tipo).CopyTo(p,12);BitConverter.GetBytes(exacta).CopyTo(p,16);BitConverter.GetBytes(cada).CopyTo(p,24+40+8);return p;}
 static void Fija(string q,int id){byte[] s;string r=Pide(0x13,BitConverter.GetBytes(id),EV,6000,out s);if(s==null||s.Length<600){Console.WriteLine("  "+q+": "+r);return;}
  int b=16+512;if(b%8!=0)b+=8-b%8;Console.WriteLine("  {0}: {1}, clase {2}, sesion {3}, final {4}, estado {5:X8}, lat {6} lon {7} alt {8} vel {9}, error {10}",q,r,BitConverter.ToInt32(s,8),BitConverter.ToInt32(s,b+8),BitConverter.ToInt32(s,b+20),BitConverter.ToInt32(s,b+24),BitConverter.ToDouble(s,b+40),BitConverter.ToDouble(s,b+48),BitConverter.ToDouble(s,b+56),BitConverter.ToDouble(s,b+64),BitConverter.ToInt32(s,b+88));}
 public static void Ya(){var g=new Guid("3336e5e4-018a-4669-84c5-bd05f3bd368b");int n;CM_Get_Device_Interface_List_Size(out n,ref g,null,0);var b=new char[n];CM_Get_Device_Interface_List(ref g,null,b,n,0);string r=new string(b).Split('\0')[0];Console.WriteLine("interfaz: "+(r.Length>0));
  h=CreateFile(r,0xC0000000,3,IntPtr.Zero,3,0x40000000,IntPtr.Zero);Console.WriteLine("abrir: "+(h.IsInvalid?"error "+Marshal.GetLastWin32Error():"bien"));if(h.IsInvalid)return;byte[] s;
  Console.WriteLine("capacidades: "+Pide(2,null,4096,3000,out s)+(s==null?"":" version "+BitConverter.ToInt32(s,4)));Console.WriteLine("chip: "+Pide(0x46,null,4096,3000,out s)+(s==null?"":" "+System.Text.Encoding.Unicode.GetString(s,8,16)));
  var c=new byte[20+512+4];BitConverter.GetBytes(c.Length).CopyTo(c,0);BitConverter.GetBytes(1).CopyTo(c,8);BitConverter.GetBytes(4).CopyTo(c,16);Console.WriteLine("apagada: "+Pide(3,c,0,3000,out s));Console.WriteLine("  empezar: "+Pide(0x10,Ses(1,1,20,0),0,3000,out s));BitConverter.GetBytes(1).CopyTo(c,532);Console.WriteLine("encendida: "+Pide(3,c,0,3000,out s));
  Console.WriteLine("una vez: "+Pide(0x10,Ses(1,1,20,0),0,3000,out s)+"; otra igual: "+Pide(0x10,Ses(2,1,20,0),0,3000,out s));for(int i=0;i<5;i++)Fija("fija "+i,1);
  Console.WriteLine("seguido, 2 s: "+Pide(0x10,Ses(7,3,0,2),0,3000,out s));DateTime t=DateTime.Now;for(int i=0;i<4;i++)Fija("sigue "+i+" ("+(int)(DateTime.Now-t).TotalMilliseconds+")",7);Console.WriteLine("cambiar: "+Pide(0x11,Ses(7,3,0,1),0,3000,out s));
  Console.WriteLine("avisos, se quedan esperando: "+Pide(0x30,null,4096,1000,out s));Fija("sesion que no existe",99);
  var p=new byte[12+512];BitConverter.GetBytes(1).CopyTo(p,8);{ManualResetEvent e;var o=Nuevo(out e);for(int i=0;i<1;i++)Fija("vaciar",1);IntPtr q=Marshal.AllocHGlobal(EV);DeviceIoControl(h,C(0x13),BitConverter.GetBytes(1),4,q,EV,IntPtr.Zero,ref o);Console.WriteLine("parar con una pendiente: "+Pide(0x12,p,0,3000,out s));int k;bool z=GetOverlappedResultEx(h,ref o,out k,3000,false);Console.WriteLine("  la pendiente: "+(z?"contestada":"error "+Marshal.GetLastWin32Error()));}
  Console.WriteLine("parar otra vez: "+Pide(0x12,p,0,3000,out s));Console.WriteLine("ultima conocida: "+Pide(0x10,Ses(20,4,0,0),0,3000,out s));Fija("ultima",20);Console.WriteLine("orden rara: "+Pide(0x70,null,0,3000,out s));h.Close();Console.WriteLine("cerrado sin parar la 7");}
}
