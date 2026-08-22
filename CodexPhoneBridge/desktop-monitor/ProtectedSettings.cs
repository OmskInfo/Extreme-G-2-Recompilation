using System.Runtime.InteropServices;
using System.Security;
using System.Text.Json;

namespace CodexBridgeMonitor;

public sealed record MonitorSettings(string BridgeUrl, string? Token);

public static class ProtectedSettings
{
    private static readonly string SettingsDirectory = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
        "OpenXG2",
        "CodexBridgeMonitor");

    private static readonly string SettingsPath = Path.Combine(SettingsDirectory, "settings.json");

    public static MonitorSettings Load()
    {
        try
        {
            if (!File.Exists(SettingsPath))
            {
                return new MonitorSettings("http://127.0.0.1:8787", null);
            }

            using var document = JsonDocument.Parse(File.ReadAllText(SettingsPath));
            var root = document.RootElement;
            var url = root.TryGetProperty("bridgeUrl", out var urlValue)
                ? urlValue.GetString()
                : null;
            var protectedToken = root.TryGetProperty("protectedToken", out var tokenValue)
                ? tokenValue.GetString()
                : null;
            return new MonitorSettings(
                string.IsNullOrWhiteSpace(url) ? "http://127.0.0.1:8787" : url,
                Unprotect(protectedToken));
        }
        catch (Exception) when (File.Exists(SettingsPath))
        {
            return new MonitorSettings("http://127.0.0.1:8787", null);
        }
    }

    public static void Save(string bridgeUrl, string? token)
    {
        Directory.CreateDirectory(SettingsDirectory);
        var tempPath = SettingsPath + ".tmp";
        var content = JsonSerializer.Serialize(new
        {
            bridgeUrl,
            protectedToken = token is null ? null : Convert.ToBase64String(Protect(token))
        }, new JsonSerializerOptions { WriteIndented = true });
        File.WriteAllText(tempPath, content);
        File.Move(tempPath, SettingsPath, overwrite: true);
    }

    private static byte[] Protect(string value)
    {
        return Crypt(value, protect: true);
    }

    private static string? Unprotect(string? encoded)
    {
        if (string.IsNullOrWhiteSpace(encoded))
        {
            return null;
        }

        try
        {
            return System.Text.Encoding.UTF8.GetString(Crypt(Convert.FromBase64String(encoded), protect: false));
        }
        catch (Exception)
        {
            return null;
        }
    }

    private static byte[] Crypt(string value, bool protect)
    {
        return Crypt(System.Text.Encoding.UTF8.GetBytes(value), protect);
    }

    private static byte[] Crypt(byte[] input, bool protect)
    {
        var inputBlob = new DataBlob(input, nativeAllocated: false);
        var outputBlob = new DataBlob(null, nativeAllocated: true);
        try
        {
            var ok = protect
                ? CryptProtectData(ref inputBlob.Blob, "Codex Bridge Monitor", IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, 0, ref outputBlob.Blob)
                : CryptUnprotectData(ref inputBlob.Blob, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, 0, ref outputBlob.Blob);
            if (!ok)
            {
                throw new SecurityException($"Windows data protection failed with error {Marshal.GetLastWin32Error()}.");
            }

            return outputBlob.ToArray();
        }
        finally
        {
            inputBlob.Dispose();
            outputBlob.Dispose();
        }
    }

    [StructLayout(LayoutKind.Sequential)]
    private struct NativeDataBlob
    {
        public int Size;
        public IntPtr Data;
    }

    private sealed class DataBlob : IDisposable
    {
        public DataBlob(byte[]? input, bool nativeAllocated)
        {
            NativeAllocated = nativeAllocated;
            if (input is null || input.Length == 0)
            {
                return;
            }

            Blob.Size = input.Length;
            Blob.Data = Marshal.AllocHGlobal(input.Length);
            Marshal.Copy(input, 0, Blob.Data, input.Length);
        }

        public NativeDataBlob Blob;
        private bool NativeAllocated { get; }

        public byte[] ToArray()
        {
            if (Blob.Data == IntPtr.Zero || Blob.Size <= 0)
            {
                return Array.Empty<byte>();
            }

            var output = new byte[Blob.Size];
            Marshal.Copy(Blob.Data, output, 0, output.Length);
            return output;
        }

        public void Dispose()
        {
            if (Blob.Data != IntPtr.Zero)
            {
                if (NativeAllocated)
                {
                    LocalFree(Blob.Data);
                }
                else
                {
                    Marshal.FreeHGlobal(Blob.Data);
                }
                Blob.Data = IntPtr.Zero;
            }
        }
    }

    [DllImport("crypt32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    private static extern bool CryptProtectData(
        ref NativeDataBlob dataIn,
        string description,
        IntPtr optionalEntropy,
        IntPtr reserved,
        IntPtr promptStruct,
        int flags,
        ref NativeDataBlob dataOut);

    [DllImport("crypt32.dll", SetLastError = true)]
    private static extern bool CryptUnprotectData(
        ref NativeDataBlob dataIn,
        IntPtr description,
        IntPtr optionalEntropy,
        IntPtr reserved,
        IntPtr promptStruct,
        int flags,
        ref NativeDataBlob dataOut);

    [DllImport("kernel32.dll")]
    private static extern IntPtr LocalFree(IntPtr handle);
}
