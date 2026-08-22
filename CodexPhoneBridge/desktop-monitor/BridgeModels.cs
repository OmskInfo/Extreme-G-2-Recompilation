using System.Text.Json;

namespace CodexBridgeMonitor;

public sealed record BridgeHealth(bool Ok, string Service, string Version, string Adapter = "unknown");

public sealed record PairResult(string DeviceId, string Token);

public sealed record BridgeTask(
    string Id,
    string Status,
    long CreatedAt,
    long UpdatedAt,
    string? LatestResponse);

public sealed record BridgeEvent(
    string TaskId,
    long Sequence,
    string Type,
    JsonElement Payload,
    string IdempotencyKey,
    long CreatedAt)
{
    public static BridgeEvent FromJson(string json)
    {
        using var document = JsonDocument.Parse(json);
        var root = document.RootElement;
        return new BridgeEvent(
            root.GetProperty("taskId").GetString() ?? "",
            root.GetProperty("sequence").GetInt64(),
            root.GetProperty("type").GetString() ?? "",
            root.TryGetProperty("payload", out var payload) ? payload.Clone() : JsonDocument.Parse("null").RootElement.Clone(),
            root.TryGetProperty("idempotencyKey", out var key) ? key.GetString() ?? "" : "",
            root.TryGetProperty("createdAt", out var createdAt) ? createdAt.GetInt64() : 0);
    }
}

public sealed record BridgeTaskDetails(BridgeTask Task, IReadOnlyList<BridgeEvent> Events);

public sealed record SseRecord(string? Id, string? Event, string Data);

public sealed class BridgeRequestException : Exception
{
    public BridgeRequestException(int statusCode, string message) : base(message)
    {
        StatusCode = statusCode;
    }

    public int StatusCode { get; }
}
