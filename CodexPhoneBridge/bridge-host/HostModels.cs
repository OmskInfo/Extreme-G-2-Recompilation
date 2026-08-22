namespace CodexBridgeHost;

public sealed record HostSettings(
    string BridgeDirectory,
    int Port,
    string Adapter,
    string CodexWorkspace,
    string MonitorPath)
{
    public static HostSettings Defaults => new(
        @"C:\Users\pi\game\CodexPhoneBridge",
        8787,
        "fake",
        @"C:\Users\pi\game\OpenXG2-Recomp",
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
