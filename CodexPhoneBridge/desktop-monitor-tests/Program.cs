using System.Text;
using System.Net;
using CodexBridgeMonitor;

var tests = new (string Name, Func<Task> Run)[]
{
    ("ExtractsThreadIdFromNestedSdkPayload", ExtractsThreadIdFromNestedSdkPayload),
    ("JoinsMultilineDataUntilBlankLine", JoinsMultilineDataUntilBlankLine),
    ("IgnoresCommentsAndFlushesFinalRecord", IgnoresCommentsAndFlushesFinalRecord),
    ("ClientPairsAndListsTasks", ClientPairsAndListsTasks)
};

foreach (var test in tests)
{
    try
    {
        await test.Run();
        Console.WriteLine($"PASS {test.Name}");
    }
    catch (Exception error)
    {
        Console.Error.WriteLine($"FAIL {test.Name}: {error.Message}");
        Environment.ExitCode = 1;
    }
}

static Task ExtractsThreadIdFromNestedSdkPayload()
{
    var bridgeEvent = BridgeEvent.FromJson("{\"sequence\":7,\"taskId\":\"t\",\"type\":\"sdk_event\",\"payload\":{\"type\":\"thread.started\",\"thread_id\":\"thread-123\"}}");
    Assert(SseParser.TryGetThreadId(bridgeEvent, out var id), "thread ID should be found");
    Assert(id == "thread-123", $"expected thread-123, got {id}");
    return Task.CompletedTask;
}

static async Task JoinsMultilineDataUntilBlankLine()
{
    using var stream = new MemoryStream(Encoding.UTF8.GetBytes("id: 4\nevent: task_event\ndata: {\"a\":\ndata: 1}\n\n"));
    var records = new List<SseRecord>();
    await SseParser.ParseAsync(stream, records.Add, CancellationToken.None);
    var record = records.Count == 1 ? records[0] : throw new InvalidOperationException("expected one record");
    Assert(record.Id == "4", "SSE ID should be preserved");
    Assert(record.Event == "task_event", "SSE event should be preserved");
    Assert(record.Data == "{\"a\":\n1}", "SSE data lines should be joined");
}

static async Task IgnoresCommentsAndFlushesFinalRecord()
{
    using var stream = new MemoryStream(Encoding.UTF8.GetBytes(": heartbeat\ndata: final"));
    var records = new List<SseRecord>();
    await SseParser.ParseAsync(stream, records.Add, CancellationToken.None);
    Assert(records.Count == 1 && records[0].Data == "final", "final SSE record should be flushed");
}

static async Task ClientPairsAndListsTasks()
{
    var handler = new ContractHandler();
    using var client = new BridgeClient(new MonitorSettings("http://bridge.test", null), handler);
    var health = await client.CheckHealthAsync();
    Assert(health.Ok && health.Version == "0.1.0", "health response should deserialize");
    var pair = await client.PairAsync("123456");
    Assert(pair.Token == "token-1", "pair token should be retained");
    var tasks = await client.ListTasksAsync();
    Assert(tasks.Count == 1 && tasks[0].Id == "task-1", "authenticated task listing should deserialize");
    Assert(handler.PairRequestSeen && handler.AuthenticatedTaskRequestSeen, "expected pair and bearer requests");
}

static void Assert(bool condition, string message)
{
    if (!condition)
    {
        throw new InvalidOperationException(message);
    }
}

sealed class ContractHandler : HttpMessageHandler
{
    public bool PairRequestSeen { get; private set; }
    public bool AuthenticatedTaskRequestSeen { get; private set; }

    protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
    {
        if (request.RequestUri?.AbsolutePath == "/api/v1/health")
        {
            return Json("{\"ok\":true,\"service\":\"codex-phone-bridge\",\"version\":\"0.1.0\"}");
        }

        if (request.RequestUri?.AbsolutePath == "/api/v1/pair")
        {
            PairRequestSeen = (await request.Content!.ReadAsStringAsync(cancellationToken)).Contains("123456", StringComparison.Ordinal);
            return Json("{\"deviceId\":\"desktop-1\",\"token\":\"token-1\"}");
        }

        if (request.RequestUri?.AbsolutePath == "/api/v1/tasks")
        {
            AuthenticatedTaskRequestSeen = request.Headers.Authorization?.Scheme == "Bearer" && request.Headers.Authorization.Parameter == "token-1";
            return Json("{\"tasks\":[{\"id\":\"task-1\",\"status\":\"running\",\"createdAt\":1,\"updatedAt\":2,\"latestResponse\":null}]}");
        }

        return new HttpResponseMessage(HttpStatusCode.NotFound);
    }

    private static HttpResponseMessage Json(string body) => new(HttpStatusCode.OK)
    {
        Content = new StringContent(body, Encoding.UTF8, "application/json")
    };
}
