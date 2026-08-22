using System.Text.RegularExpressions;

namespace CodexBridgeHost;

public static partial class BridgeLogParser
{
    public static ParsedLogLine Parse(string line, BridgeFacts current)
    {
        var facts = current;
        var severity = IsOperationalError(line)
            ? BridgeLogSeverity.Error
            : line.Contains("warn", StringComparison.OrdinalIgnoreCase)
                ? BridgeLogSeverity.Warning
                : BridgeLogSeverity.Info;

        var listening = ListeningPattern().Match(line);
        if (listening.Success)
        {
            facts = facts with { ListeningUrl = listening.Groups[1].Value.TrimEnd('.') };
        }

        var pairing = PairingPattern().Match(line);
        if (pairing.Success)
        {
            facts = facts with
            {
                PairingCode = pairing.Groups[1].Value,
                PairingExpiry = pairing.Groups[2].Value.Trim()
            };
        }

        var task = TaskPattern().Match(line);
        if (task.Success)
        {
            facts = facts with { TaskId = task.Groups[1].Value.TrimEnd('.') };
        }

        return new ParsedLogLine(facts, severity);
    }

    public static bool IsOperationalError(string line) =>
        line.Contains("error", StringComparison.OrdinalIgnoreCase) ||
        line.Contains("failed", StringComparison.OrdinalIgnoreCase) ||
        line.Contains("exited with code", StringComparison.OrdinalIgnoreCase);

    [GeneratedRegex(@"listening on\s+(https?://\S+)", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex ListeningPattern();

    [GeneratedRegex(@"Pairing code:\s*(\d{6})\s*\(([^)]*)\)", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex PairingPattern();

    [GeneratedRegex(@"Task id:\s*([^\s]+)", RegexOptions.IgnoreCase | RegexOptions.CultureInvariant)]
    private static partial Regex TaskPattern();
}
