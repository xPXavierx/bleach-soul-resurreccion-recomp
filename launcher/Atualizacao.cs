using System;
using System.Diagnostics;
using System.IO;
using System.Net;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using System.Web.Script.Serialization;
using Microsoft.Win32.SafeHandles;

// The public release asset is the same interactive setup used for manual updates.
static class Atualizacao
{
    const string Repositorio = "xPXavierx/bleach-soul-resurreccion-recomp";
    internal const string NomeSetup = "Bleach.Soul.Resurreccion.-.Setup.exe";

    public sealed class Arquivo
    {
        public string name { get; set; }
        public string state { get; set; }
        public long size { get; set; }
        public string digest { get; set; }
    }
    public sealed class Release
    {
        public string tag_name { get; set; }
        public bool draft { get; set; }
        public bool prerelease { get; set; }
        public Arquivo[] assets { get; set; }
    }
    internal sealed class Pacote
    {
        public string Tag, Hash;
        public long Tamanho;
        public string Url { get { return "https://github.com/" + Repositorio + "/releases/download/" + Tag + "/" + NomeSetup; } }
    }

    static Version Numero(string texto)
    {
        Version v;
        if (!Version.TryParse(texto, out v)) throw new InvalidDataException(L.T("release_invalida"));
        return new Version(v.Major, v.Minor, Math.Max(0, v.Build), Math.Max(0, v.Revision));
    }
    internal static Pacote Selecionar(string json, string instalada)
    {
        var r = new JavaScriptSerializer().Deserialize<Release>(json);
        if (r == null || r.draft || r.prerelease || r.tag_name == null ||
            !Regex.IsMatch(r.tag_name, @"\Av[0-9]+(?:\.[0-9]+){1,3}\z"))
            throw new InvalidDataException(L.T("release_invalida"));
        if (Numero(r.tag_name.Substring(1)) <= Numero(instalada)) return null;
        foreach (var a in r.assets ?? new Arquivo[0])
            if (a != null && a.name == NomeSetup && a.state == "uploaded" && a.size > 0 &&
                a.digest != null && Regex.IsMatch(a.digest, @"\Asha256:[0-9a-fA-F]{64}\z"))
                return new Pacote { Tag = r.tag_name, Hash = a.digest.Substring(7), Tamanho = a.size };
        throw new InvalidDataException(L.T("release_invalida"));
    }

    static HttpWebResponse Abrir(string url, string tipo)
    {
        ServicePointManager.SecurityProtocol |= SecurityProtocolType.Tls12;
        var req = (HttpWebRequest)WebRequest.Create(url);
        req.UserAgent = "Bleach-Recomp-Launcher/" + Instalacao.Versao;
        req.Accept = tipo;
        req.Timeout = req.ReadWriteTimeout = 30000;
        req.CachePolicy = new System.Net.Cache.RequestCachePolicy(System.Net.Cache.RequestCacheLevel.NoCacheNoStore);
        return (HttpWebResponse)req.GetResponse();
    }
    public static Pacote Verificar()
    {
        using (var resposta = Abrir("https://api.github.com/repos/" + Repositorio + "/releases/latest", "application/vnd.github+json"))
        using (var leitor = new StreamReader(resposta.GetResponseStream()))
            return Selecionar(leitor.ReadToEnd(), Instalacao.Versao);
    }

    // Keep a read lock through ShellExecute, including the Windows elevation prompt.
    internal static FileStream Verificado(string caminho, Pacote pacote)
    {
        var f = File.Open(caminho, FileMode.Open, FileAccess.Read, FileShare.Read);
        try {
            using (var sha = SHA256.Create())
                if (f.Length != pacote.Tamanho || !String.Equals(BitConverter.ToString(sha.ComputeHash(f)).Replace("-", ""),
                    pacote.Hash, StringComparison.OrdinalIgnoreCase)) throw new InvalidDataException(L.T("update_integridade"));
            return f;
        } catch { f.Dispose(); throw; }
    }
    internal static void Receber(Stream origem, Stream destino, long tamanho, Action<int> progresso)
    {
        int n, ultimo = -1;
        long total = 0;
        var buf = new byte[128 * 1024];
        while ((n = origem.Read(buf, 0, buf.Length)) > 0) {
            total += n;
            if (total > tamanho) throw new InvalidDataException(L.T("update_integridade"));
            destino.Write(buf, 0, n);
            int pct = (int)(100.0 * total / tamanho);
            if (pct != ultimo) { progresso(pct); ultimo = pct; }
        }
        if (total != tamanho) throw new InvalidDataException(L.T("update_integridade"));
    }
    public static FileStream Baixar(Pacote pacote, Action<int> progresso)
    {
        string cache = Path.Combine(Instalacao.Dados, "downloads", "launcher");
        Directory.CreateDirectory(cache);
        string setup = Path.Combine(cache, NomeSetup);
        if (File.Exists(setup)) {
            try { return Verificado(setup, pacote); }
            catch (InvalidDataException) { /* A previous release or an incomplete file. */ }
        }
        string parcial = Path.Combine(cache, Guid.NewGuid().ToString("N") + ".part");
        try {
            using (var resposta = Abrir(pacote.Url, "application/octet-stream"))
            using (var origem = resposta.GetResponseStream())
            using (var destino = new FileStream(parcial, FileMode.CreateNew, FileAccess.Write, FileShare.None))
                Receber(origem, destino, pacote.Tamanho, progresso);
            MarcarOrigemInternet(parcial, pacote.Url);
            using (Verificado(parcial, pacote)) { }
            if (File.Exists(setup)) File.Replace(parcial, setup, null);
            else File.Move(parcial, setup);
            return Verificado(setup, pacote);
        } finally { if (File.Exists(parcial)) File.Delete(parcial); }
    }

    [DllImport("kernel32.dll", ExactSpelling = true, CharSet = CharSet.Unicode, SetLastError = true)]
    static extern SafeFileHandle CreateFileW(string nome, uint acesso, uint compartilhamento, IntPtr seguranca,
        uint criacao, uint atributos, IntPtr modelo);

    internal static void MarcarOrigemInternet(string arquivo, string url)
    {
        // The launcher's .NET Framework rejects the ADS colon before opening the file.
        // Open the NTFS Internet Zone stream using Windows and finish writing it before promoting the download.
        const uint GenericWrite = 0x40000000, CreateAlways = 2, FileAttributeNormal = 0x80;
        using (var handle = CreateFileW(arquivo + ":Zone.Identifier", GenericWrite, 0, IntPtr.Zero, CreateAlways,
            FileAttributeNormal, IntPtr.Zero)) {
            if (handle.IsInvalid) throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
            byte[] zona = Encoding.ASCII.GetBytes("[ZoneTransfer]\r\nZoneId=3\r\nHostUrl=" + url + "\r\n");
            using (var stream = new FileStream(handle, FileAccess.Write)) stream.Write(zona, 0, zona.Length);
        }
    }

    internal static string DetalheFalha(Exception ex)
    {
        var win32 = ex as System.ComponentModel.Win32Exception;
        int codigo = win32 != null ? win32.NativeErrorCode : ex.HResult & 0xffff;
        return codigo == 225 || codigo == 226 ? L.T("update_protecao") : ex.Message;
    }

    internal static ProcessStartInfo Comando(string setup, string pasta, string dados, string idioma, IntPtr janela)
    {
        // Appending "." also quotes a drive root without a trailing backslash before the closing quote.
        return new ProcessStartInfo(setup, "/pasta \"" + Path.Combine(pasta, ".") + "\" /dados \"" +
            Path.Combine(dados, ".") + "\" /idioma " + idioma) {
                UseShellExecute = true, ErrorDialog = true, ErrorDialogParentHandle = janela
            };
    }
}
