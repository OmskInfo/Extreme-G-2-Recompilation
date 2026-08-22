using System.Text;
using System.Text.Json;

namespace CodexBridgeMonitor;

public static class SseParser
{
    public static async Task ParseAsync(
        Stream stream,
        Action<SseRecord> onRecord,
        CancellationToken cancellationToken)
    {
        using var reader = new StreamReader(stream, Encoding.UTF8, detectEncodingFromByteOrderMarks: true, leaveOpen: true);
        string? id = null;
        string? eventName = null;
        var data = new StringBuilder();

        while (await reader.ReadLineAsync(cancellationToken).ConfigureAwait(false) is { } line)
        {
            if (line.Length == 0)
            {
                Dispatch(ref id, ref eventName, data, onRecord);
                continue;
            }

            if (line.StartsWith(':'))
            {
                continue;
            }

            var separator = line.IndexOf(':');
            var field = separator >= 0 ? line[..separator] : line;
            var value = separator >= 0 ? line[(separator + 1)..].TrimStart(' ') : "";
            switch (field)
            {
                case "id":
                    id = value;
                    break;
                case "event":
                    eventName = value;
                    break;
                case "data":
                    if (data.Length > 0)
                    {
                        data.Append('\n');
                    }
                    data.Append(value);
                    break;
            }
        }

        Dispatch(ref id, ref eventName, data, onRecord);
    }

    public static bool TryGetThreadId(BridgeEvent bridgeEvent, out string threadId)
    {
        threadId = "";
        if (TryGetThreadIdFromElement(bridgeEvent.Payload, out threadId))
        {
            return true;
        }

        if (string.Equals(bridgeEvent.Type, "thread.started", StringComparison.OrdinalIgnoreCase))
        {
            return TryGetThreadIdFromElement(bridgeEvent.Payload, out threadId);
        }

        return false;
    }

    public static string CompactPayload(JsonElement payload)
    {
        try
        {
            return JsonSerializer.Serialize(payload);
        }
        catch (JsonException)
        {
            return payload.ToString();
        }
    }

    private static bool TryGetThreadIdFromElement(JsonElement element, out string threadId)
    {
        threadId = "";
        if (element.ValueKind != JsonValueKind.Object)
        {
            return false;
        }

        if (element.TryGetProperty("thread_id", out var threadIdValue) && threadIdValue.ValueKind == JsonValueKind.String)
        {
            threadId = threadIdValue.GetString() ?? "";
            return threadId.Length > 0;
        }

        if (element.TryGetProperty("threadId", out var camelThreadId) && camelThreadId.ValueKind == JsonValueKind.String)
        {
            threadId = camelThreadId.GetString() ?? "";
            return threadId.Length > 0;
        }

        return false;
    }

    private static void Dispatch(
        ref string? id,
        ref string? eventName,
        StringBuilder data,
        Action<SseRecord> onRecord)
    {
        if (data.Length == 0)
        {
            id = null;
            eventName = null;
            return;
        }

        onRecord(new SseRecord(id, eventName, data.ToString()));
        data.Clear();
        id = null;
        eventName = null;
    }
}
