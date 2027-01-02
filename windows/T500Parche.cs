using System;
using System.IO;
using System.Text;
using System.Collections.Generic;
using System.Security.Cryptography;

// Parchea partmgr.sys / volmgr.sys de Windows 11 ARM64 para el SM-T500 y los firma con un certificado
// de prueba creado en el momento (hace falta "testsigning on" en el BCD).  Solo toca versiones conocidas
// (por SHA256 del fichero original de Microsoft).
public static class T500Parche
{
    class Parche { public string Nombre, Version, Sha; public int Offset; public byte[] Antes, Despues; }

    static readonly byte[] RetCero = { 0x7F,0x00,0x00,0xB9, 0x5F,0x00,0x00,0x39, 0x00,0x00,0x80,0x52, 0xC0,0x03,0x5F,0xD6 };
    // GUID de particion de recuperacion (de94bba4-06d1-4d40-a16a-bfd50179d6ac) -> tipo userdata de Samsung (1b81e7e6-f50d-419b-a739-2aeef8da3335)
    static readonly byte[] GuidRecup = { 0xA4,0xBB,0x94,0xDE,0xD1,0x06,0x40,0x4D,0xA1,0x6A,0xBF,0xD5,0x01,0x79,0xD6,0xAC };
    static readonly byte[] GuidUserdata = { 0xE6,0xE7,0x81,0x1B,0x0D,0xF5,0x9B,0x41,0xA7,0x39,0x2A,0xEE,0xF8,0xDA,0x33,0x35 };

    static readonly Parche[] Parches = {
        new Parche { Nombre = "partmgr.sys", Version = "22631.7714", Sha = "D4098BBE5914763238A8548F3E72407840BEFA19F54DA5BF4AE21D0AAA930179",
                     Offset = 0x19308, Antes = new byte[] { 0x7F,0x23,0x03,0xD5, 0xF3,0x53,0xBB,0xA9, 0xF5,0x5B,0x01,0xA9, 0xF7,0x63,0x02,0xA9 }, Despues = RetCero },
        new Parche { Nombre = "partmgr.sys", Version = "22621.7709 (WinRE de 22631.7714)", Sha = "26CC4AF5C1F3194A7B2D70AB3DAF3DF0B3AE4041A7749F7FF11A7CA2E4DD7D11",
                     Offset = 0x19308, Antes = new byte[] { 0x7F,0x23,0x03,0xD5, 0xF3,0x53,0xBB,0xA9, 0xF5,0x5B,0x01,0xA9, 0xF7,0x63,0x02,0xA9 }, Despues = RetCero },
        new Parche { Nombre = "partmgr.sys", Version = "22621.1", Sha = "6B9F427CA3ED805E00EA9596D7DF337D440C6E455175E3121D15C8F119AB8D37",
                     Offset = 0x17C28, Antes = new byte[] { 0x7F,0x23,0x03,0xD5, 0xF3,0x53,0xBB,0xA9, 0xF5,0x5B,0x01,0xA9, 0xF7,0x63,0x02,0xA9 }, Despues = RetCero },
        new Parche { Nombre = "volmgr.sys", Version = "22631.7714", Sha = "EF6F1126EEAEC98C91943BCB78E4E36B981CEF264B8688E5A4040D8CB4712AB5",
                     Offset = 0x4DB0, Antes = GuidRecup, Despues = GuidUserdata },
        new Parche { Nombre = "volmgr.sys", Version = "22621.1", Sha = "0769135F1C9E8A3020E23DCAB52D69F590B0716916BD627117F48F9633B1A8AB",
                     Offset = 0x4DB0, Antes = GuidRecup, Despues = GuidUserdata },
    };

    public static string Sha256(byte[] b)
    {
        using (SHA256 h = SHA256.Create()) return BitConverter.ToString(h.ComputeHash(b)).Replace("-", "");
    }

    // entrada = fichero original de Microsoft; salida = fichero parcheado y firmado.  Devuelve un texto para el usuario.
    public static string Parchear(string entrada, string salida)
    {
        byte[] b = File.ReadAllBytes(entrada);
        string sha = Sha256(b);
        string nombre = Path.GetFileName(entrada).ToLowerInvariant();
        Parche p = null;
        foreach (Parche x in Parches) if (x.Sha == sha) p = x;
        if (p == null)
            throw new Exception(nombre + ": version desconocida (SHA256 " + sha + "). Solo se admiten partmgr.sys y volmgr.sys de 22631.7714 y 22621.1 sin modificar.");
        PeInfo pe = new PeInfo(b);
        b = pe.QuitarFirma(b);
        for (int i = 0; i < 16; i++)
            if (b[p.Offset + i] != p.Antes[i]) throw new Exception(nombre + ": los bytes en 0x" + p.Offset.ToString("X") + " no son los esperados.");
        Array.Copy(p.Despues, 0, b, p.Offset, 16);
        b = Firmar(b);
        EscribirChecksum(b);
        File.WriteAllBytes(salida, b);
        return p.Nombre + " " + p.Version + " parcheado y firmado (SHA256 " + Sha256(b).Substring(0, 16) + "...)";
    }

    // ---------------- PE ----------------
    class PeInfo
    {
        public int Nt, Opt, SecDir, Checksum;
        public PeInfo(byte[] b)
        {
            Nt = BitConverter.ToInt32(b, 0x3C);
            if (b[Nt] != 'P' || b[Nt + 1] != 'E' || b[Nt + 2] != 0 || b[Nt + 3] != 0) throw new Exception("no es un PE");
            Opt = Nt + 24;
            if (BitConverter.ToUInt16(b, Opt) != 0x20B) throw new Exception("solo PE32+ (ARM64)");
            Checksum = Opt + 64;
            SecDir = Opt + 112 + 4 * 8;
        }
        public byte[] QuitarFirma(byte[] b)
        {
            int off = BitConverter.ToInt32(b, SecDir), len = BitConverter.ToInt32(b, SecDir + 4);
            byte[] r;
            if (off == 0) r = (byte[])b.Clone();
            else {
                if (off + len != b.Length) throw new Exception("la tabla de certificados no esta al final del fichero");
                r = new byte[off]; Array.Copy(b, r, off);
            }
            Array.Clear(r, SecDir, 8);
            Array.Clear(r, Checksum, 4);
            return r;
        }
    }

    static void EscribirChecksum(byte[] b)
    {
        int co = BitConverter.ToInt32(b, 0x3C) + 24 + 64;
        ulong total = 0;
        for (int i = 0; i < b.Length; i += 2) {
            if (i >= co && i < co + 4) continue;
            uint w = (uint)(b[i] | ((i + 1 < b.Length ? b[i + 1] : 0) << 8));
            total += w; total = (total & 0xFFFF) + (total >> 16);
        }
        total = (total & 0xFFFF) + (total >> 16);
        uint cs = (uint)total + (uint)b.Length;
        BitConverter.GetBytes(cs).CopyTo(b, co);
    }

    static byte[] HashAuthenticode(byte[] b, PeInfo pe)
    {
        int sizeHeaders = BitConverter.ToInt32(b, pe.Opt + 60);
        int nsec = BitConverter.ToUInt16(b, pe.Nt + 6);
        int secOff = pe.Opt + BitConverter.ToUInt16(b, pe.Nt + 20);
        using (SHA256 h = SHA256.Create()) {
            h.TransformBlock(b, 0, pe.Checksum, null, 0);
            h.TransformBlock(b, pe.Checksum + 4, pe.SecDir - (pe.Checksum + 4), null, 0);
            h.TransformBlock(b, pe.SecDir + 8, sizeHeaders - (pe.SecDir + 8), null, 0);
            long total = sizeHeaders;
            List<long[]> secs = new List<long[]>();
            for (int i = 0; i < nsec; i++) {
                int o = secOff + 40 * i;
                uint rawSize = BitConverter.ToUInt32(b, o + 16), rawPtr = BitConverter.ToUInt32(b, o + 20);
                if (rawSize != 0) secs.Add(new long[] { rawPtr, rawSize });
            }
            secs.Sort(delegate(long[] x, long[] y) { return x[0].CompareTo(y[0]); });
            foreach (long[] s in secs) { h.TransformBlock(b, (int)s[0], (int)s[1], null, 0); total += s[1]; }
            if (b.Length > total) h.TransformBlock(b, (int)total, (int)(b.Length - total), null, 0);
            h.TransformFinalBlock(new byte[0], 0, 0);
            return h.Hash;
        }
    }

    // ---------------- DER ----------------
    static byte[] Cat(params byte[][] p) { MemoryStream m = new MemoryStream(); foreach (byte[] x in p) m.Write(x, 0, x.Length); return m.ToArray(); }
    static byte[] T(int tag, byte[] body)
    {
        int n = body.Length; byte[] len;
        if (n < 0x80) len = new byte[] { (byte)n };
        else if (n < 0x100) len = new byte[] { 0x81, (byte)n };
        else if (n < 0x10000) len = new byte[] { 0x82, (byte)(n >> 8), (byte)n };
        else len = new byte[] { 0x83, (byte)(n >> 16), (byte)(n >> 8), (byte)n };
        return Cat(new byte[] { (byte)tag }, len, body);
    }
    static byte[] Seq(params byte[][] p) { return T(0x30, Cat(p)); }
    static byte[] SetOf(params byte[][] p) { return T(0x31, Cat(p)); }
    static byte[] Oct(byte[] b) { return T(0x04, b); }
    static byte[] Null() { return new byte[] { 0x05, 0x00 }; }
    static byte[] IntU(byte[] bigEndian)
    {
        int i = 0; while (i < bigEndian.Length - 1 && bigEndian[i] == 0) i++;
        byte[] v = new byte[bigEndian.Length - i]; Array.Copy(bigEndian, i, v, 0, v.Length);
        if ((v[0] & 0x80) != 0) v = Cat(new byte[] { 0 }, v);
        return T(0x02, v);
    }
    static byte[] Int(int n) { return IntU(new byte[] { (byte)(n >> 24), (byte)(n >> 16), (byte)(n >> 8), (byte)n }); }
    static byte[] Oid(string s)
    {
        string[] a = s.Split('.'); List<byte> o = new List<byte>();
        o.Add((byte)(40 * int.Parse(a[0]) + int.Parse(a[1])));
        for (int i = 2; i < a.Length; i++) {
            long v = long.Parse(a[i]); List<byte> e = new List<byte>(); e.Add((byte)(v & 0x7F)); v >>= 7;
            while (v != 0) { e.Add((byte)(0x80 | (v & 0x7F))); v >>= 7; }
            e.Reverse(); o.AddRange(e);
        }
        return T(0x06, o.ToArray());
    }
    static int CompararDer(byte[] x, byte[] y)
    {
        for (int i = 0; i < Math.Min(x.Length, y.Length); i++) if (x[i] != y[i]) return x[i].CompareTo(y[i]);
        return x.Length.CompareTo(y.Length);
    }

    const string OID_SHA256 = "2.16.840.1.101.3.4.2.1", OID_RSA = "1.2.840.113549.1.1.1", OID_SHA256RSA = "1.2.840.113549.1.1.11",
                 OID_SIGNED = "1.2.840.113549.1.7.2", OID_SPC_IND = "1.3.6.1.4.1.311.2.1.4", OID_SPC_PEIMG = "1.3.6.1.4.1.311.2.1.15",
                 OID_SPC_OPUS = "1.3.6.1.4.1.311.2.1.12", OID_CT = "1.2.840.113549.1.9.3", OID_MD = "1.2.840.113549.1.9.4";

    static RSACryptoServiceProvider clave; static byte[] certDer, nombreDer, serie;

    static void CrearCertificado()
    {
        if (clave != null) return;
        CspParameters cp = new CspParameters(24);
        clave = new RSACryptoServiceProvider(2048, cp);
        clave.PersistKeyInCsp = false;
        RSAParameters k = clave.ExportParameters(false);
        serie = new byte[16]; using (RandomNumberGenerator r = RandomNumberGenerator.Create()) r.GetBytes(serie); serie[0] &= 0x7F; serie[0] |= 0x01;
        nombreDer = Seq(SetOf(Seq(Oid("2.5.4.3"), T(0x0C, Encoding.UTF8.GetBytes("SM-T500 Test Signing")))));
        byte[] algFirma = Seq(Oid(OID_SHA256RSA), Null());
        byte[] spki = Seq(Seq(Oid(OID_RSA), Null()), T(0x03, Cat(new byte[] { 0 }, Seq(IntU(k.Modulus), IntU(k.Exponent)))));
        byte[] ext = T(0xA3, Seq(
            Seq(Oid("2.5.29.19"), new byte[] { 0x01, 0x01, 0xFF }, Oct(Seq())),
            Seq(Oid("2.5.29.15"), new byte[] { 0x01, 0x01, 0xFF }, Oct(new byte[] { 0x03, 0x02, 0x07, 0x80 })),
            Seq(Oid("2.5.29.37"), Oct(Seq(Oid("1.3.6.1.5.5.7.3.3"))))));
        byte[] tbs = Seq(T(0xA0, Int(2)), IntU(serie), algFirma, nombreDer,
                         Seq(T(0x17, Encoding.ASCII.GetBytes("200101000000Z")), T(0x17, Encoding.ASCII.GetBytes("450101000000Z"))),
                         nombreDer, spki, ext);
        byte[] firma = clave.SignData(tbs, "SHA256");
        certDer = Seq(tbs, algFirma, T(0x03, Cat(new byte[] { 0 }, firma)));
    }

    static byte[] Firmar(byte[] b)
    {
        CrearCertificado();
        while (b.Length % 8 != 0) { byte[] n = new byte[b.Length + 1]; Array.Copy(b, n, b.Length); b = n; }
        PeInfo pe = new PeInfo(b);
        byte[] digest = HashAuthenticode(b, pe);
        byte[] alg = Seq(Oid(OID_SHA256), Null());
        byte[] obsoleto = Encoding.BigEndianUnicode.GetBytes("<<<Obsolete>>>");
        byte[] peimg = Seq(new byte[] { 0x03, 0x01, 0x00 }, T(0xA0, T(0xA2, T(0x80, obsoleto))));
        byte[] cuerpo = Cat(Seq(Oid(OID_SPC_PEIMG), peimg), Seq(alg, Oct(digest)));
        byte[] contenido = T(0x30, cuerpo);
        byte[] md; using (SHA256 h = SHA256.Create()) md = h.ComputeHash(cuerpo);
        List<byte[]> attrs = new List<byte[]> {
            Seq(Oid(OID_CT), SetOf(Oid(OID_SPC_IND))),
            Seq(Oid(OID_MD), SetOf(Oct(md))),
            Seq(Oid(OID_SPC_OPUS), SetOf(Seq())) };
        attrs.Sort(CompararDer);
        byte[] firma = clave.SignData(SetOf(attrs.ToArray()), "SHA256");
        byte[] firmante = Seq(Int(1), Seq(nombreDer, IntU(serie)), alg, T(0xA0, Cat(attrs.ToArray())), Seq(Oid(OID_RSA), Null()), Oct(firma));
        byte[] firmado = Seq(Int(1), SetOf(alg), Seq(Oid(OID_SPC_IND), T(0xA0, contenido)), T(0xA0, certDer), SetOf(firmante));
        byte[] pkcs7 = Seq(Oid(OID_SIGNED), T(0xA0, firmado));
        int lenWin = 8 + pkcs7.Length; int pad = (8 - lenWin % 8) % 8;
        byte[] win = new byte[lenWin + pad];
        BitConverter.GetBytes(lenWin + pad).CopyTo(win, 0);
        BitConverter.GetBytes((ushort)0x0200).CopyTo(win, 4);
        BitConverter.GetBytes((ushort)0x0002).CopyTo(win, 6);
        Array.Copy(pkcs7, 0, win, 8, pkcs7.Length);
        BitConverter.GetBytes(b.Length).CopyTo(b, pe.SecDir);
        BitConverter.GetBytes(win.Length).CopyTo(b, pe.SecDir + 4);
        return Cat(b, win);
    }
}
