namespace CodexBridgeHost;

public sealed record HostSettings(
    string BridgeDirectory,
    int Port,
    string Adapter,
    string CodexWorkspace,
    string MonitorPath)
{
    public static string DefaultCodexWorkspace
    {
        get
        {
            var candidates = new[]
            {
                @"D:\game\OpenXG2-Recomp",
                @"C:\Users\pi\game\OpenXG2-Recomp"
            };
            return candidates.FirstOrDefault(Directory.Exists) ?? candidates[0];
        }
    }

    public static HostSettings Defaults => new(
        @"C:\Users\pi\game\CodexPhoneBridge",
        8787,
        "fake",
        DefaultCodexWorkspace,
        "");
}

public sealed record BridgeFacts(
    string ListeningUrl,
    string PairingCode,
    string PairingExpiry,
    string TaskId,
    string Adapter)
{
    public static BridgeFacts Empty(string adapter) => new("", "", "", "", adapter);
}

public enum BridgeLogSeverity
{
    Info,
    Warning,
    Error
}

public sealed record ParsedLogLine(BridgeFacts Facts, BridgeLogSeverity Severity);
