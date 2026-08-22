using System.Net;
using System.Net.Http.Headers;
using System.Net.Http.Json;
using System.Text;
using System.Text.Json;

namespace CodexBridgeMonitor;

public sealed class BridgeClient : IDisposable
{
    private static readonly JsonSerializerOptions JsonOptions = new() { PropertyNameCaseInsensitive = true };
    private static readonly TimeSpan[] RetryDelays =
    {
        TimeSpan.FromSeconds(1), TimeSpan.FromSeconds(2), TimeSpan.FromSeconds(4),
        TimeSpan.FromSeconds(8), TimeSpan.FromSeconds(16), TimeSpan.FromSeconds(30)
    };

    private readonly HttpClient httpClient;
    private string baseUrl;
    private string? token;

    public BridgeClient(MonitorSettings settings, HttpMessageHandler? handler = null)
    {
        baseUrl = NormalizeBaseUrl(settings.BridgeUrl);
        token = settings.Token;
        httpClient = handler is null
            ? new HttpClient { Timeout = TimeSpan.FromSeconds(20) }
            : new HttpClient(handler) { Timeout = TimeSpan.FromSeconds(20) };
    }

    public string BaseUrl => baseUrl;
    public bool IsAuthenticated => !string.IsNullOrWhiteSpace(token);

    public void SetBaseUrl(string value) => baseUrl = NormalizeBaseUrl(value);

    public void SetToken(string? value) => token = value;

    public async Task<BridgeHealth> CheckHealthAsync(CancellationToken cancellationToken = default)
    {
        using var response = await SendAsync(HttpMethod.Get, "/api/v1/health", authenticated: false, cancellationToken).ConfigureAwait(false);
        return await ReadJsonAsync<BridgeHealth>(response, cancellationToken).ConfigureAwait(false);
    }

    public async Task<PairResult> PairAsync(string code, CancellationToken cancellationToken = default)
    {
        using var response = await SendJsonAsync(HttpMethod.Post, "/api/v1/pair", new { code, deviceName = Environment.MachineName + " desktop" }, authenticated: false, cancellationToken).ConfigureAwait(false);
        var result = await ReadJsonAsync<PairResult>(response, cancellationToken).ConfigureAwait(false);
        token = result.Token;
        return result;
    }

    public async Task<IReadOnlyList<BridgeTask>> ListTasksAsync(CancellationToken cancellationToken = default)
    {
        using var response = await SendAsync(HttpMethod.Get, "/api/v1/tasks", authenticated: true, cancellationToken).ConfigureAwait(false);
        var result = await ReadJsonAsync<TaskListResponse>(response, cancellationToken).ConfigureAwait(false);
        return result.Tasks;
    }

    public async Task<BridgeTaskDetails> GetTaskAsync(string taskId, CancellationToken cancellationToken = default)
    {
        using var response = await SendAsync(HttpMethod.Get, $"/api/v1/tasks/{Uri.EscapeDataString(taskId)}", authenticated: true, cancellationToken).ConfigureAwait(false);
        return await ReadJsonAsync<BridgeTaskDetails>(response, cancellationToken).ConfigureAwait(false);
    }

    public async Task StreamEventsAsync(
        string taskId,
        long after,
        Action<BridgeEvent> onEvent,
        CancellationToken cancellationToken)
    {
        var retryIndex = 0;
        var cursor = after;
        while (!cancellationToken.IsCancellationRequested)
        {
            try
            {
                using var request = new HttpRequestMessage(HttpMethod.Get, $"{baseUrl}/api/v1/tasks/{Uri.EscapeDataString(taskId)}/events?after={cursor}");
                AddAuthentication(request);
                request.Headers.Accept.Add(new MediaTypeWithQualityHeaderValue("text/event-stream"));
                if (cursor > 0)
                {
                    request.Headers.TryAddWithoutValidation("Last-Event-ID", cursor.ToString());
                }

                using var response = await httpClient.SendAsync(request, HttpCompletionOption.ResponseHeadersRead, cancellationToken).ConfigureAwait(false);
                await EnsureSuccessAsync(response, cancellationToken).ConfigureAwait(false);
                retryIndex = 0;
                await SseParser.ParseAsync(response.Content.ReadAsStream(cancellationToken), record =>
                {
                    if (long.TryParse(record.Id, out var sequence))
                    {
                        cursor = Math.Max(cursor, sequence);
                    }

                    if (string.IsNullOrWhiteSpace(record.Data))
                    {
                        return;
                    }

                    try
                    {
                        onEvent(BridgeEvent.FromJson(record.Data));
                    }
                    catch (JsonException)
                    {
                        // Ignore malformed individual records so the stream can continue.
                    }
                }, cancellationToken).ConfigureAwait(false);

                if (!cancellationToken.IsCancellationRequested)
                {
                    await Task.Delay(RetryDelays[retryIndex], cancellationToken).ConfigureAwait(false);
                    retryIndex = Math.Min(retryIndex + 1, RetryDelays.Length - 1);
                }
            }
            catch (OperationCanceledException) when (cancellationToken.IsCancellationRequested)
            {
                return;
            }
            catch (BridgeRequestException error) when (error.StatusCode is >= 500)
            {
                await Task.Delay(RetryDelays[retryIndex], cancellationToken).ConfigureAwait(false);
                retryIndex = Math.Min(retryIndex + 1, RetryDelays.Length - 1);
            }
            catch (HttpRequestException)
            {
                await Task.Delay(RetryDelays[retryIndex], cancellationToken).ConfigureAwait(false);
                retryIndex = Math.Min(retryIndex + 1, RetryDelays.Length - 1);
            }
        }
    }

    public Task SendMessageAsync(string taskId, string message, CancellationToken cancellationToken = default) =>
        SendActionAsync(taskId, "messages", new { requestId = Guid.NewGuid().ToString(), message }, cancellationToken);

    public Task SendCommandAsync(string taskId, string command, CancellationToken cancellationToken = default) =>
        SendActionAsync(taskId, "commands", new { requestId = Guid.NewGuid().ToString(), command }, cancellationToken);

    public void ClearToken() => token = null;

    public void Dispose() => httpClient.Dispose();

    private async Task SendActionAsync(string taskId, string endpoint, object body, CancellationToken cancellationToken)
    {
        using var response = await SendJsonAsync(HttpMethod.Post, $"/api/v1/tasks/{Uri.EscapeDataString(taskId)}/{endpoint}", body, authenticated: true, cancellationToken).ConfigureAwait(false);
        await EnsureSuccessAsync(response, cancellationToken).ConfigureAwait(false);
    }

    private async Task<HttpResponseMessage> SendAsync(HttpMethod method, string path, bool authenticated, CancellationToken cancellationToken)
    {
        var request = new HttpRequestMessage(method, baseUrl + path);
        if (authenticated)
        {
            AddAuthentication(request);
        }
        var response = await httpClient.SendAsync(request, cancellationToken).ConfigureAwait(false);
        await EnsureSuccessAsync(response, cancellationToken).ConfigureAwait(false);
        return response;
    }

    private async Task<HttpResponseMessage> SendJsonAsync(HttpMethod method, string path, object body, bool authenticated, CancellationToken cancellationToken)
    {
        var request = new HttpRequestMessage(method, baseUrl + path)
        {
            Content = new StringContent(JsonSerializer.Serialize(body), Encoding.UTF8, "application/json")
        };
        if (authenticated)
        {
            AddAuthentication(request);
        }
        var response = await httpClient.SendAsync(request, cancellationToken).ConfigureAwait(false);
        await EnsureSuccessAsync(response, cancellationToken).ConfigureAwait(false);
        return response;
    }

    private void AddAuthentication(HttpRequestMessage request)
    {
        if (!string.IsNullOrWhiteSpace(token))
        {
            request.Headers.Authorization = new AuthenticationHeaderValue("Bearer", token);
        }
    }

    private async Task<T> ReadJsonAsync<T>(HttpResponseMessage response, CancellationToken cancellationToken)
    {
        var value = await response.Content.ReadFromJsonAsync<T>(JsonOptions, cancellationToken).ConfigureAwait(false);
        return value ?? throw new InvalidOperationException("Bridge returned an empty JSON response.");
    }

    private async Task EnsureSuccessAsync(HttpResponseMessage response, CancellationToken cancellationToken)
    {
        if (response.IsSuccessStatusCode)
        {
            return;
        }

        var body = await response.Content.ReadAsStringAsync(cancellationToken).ConfigureAwait(false);
        if (response.StatusCode == HttpStatusCode.Unauthorized)
        {
            token = null;
        }
        throw new BridgeRequestException((int)response.StatusCode, string.IsNullOrWhiteSpace(body) ? response.ReasonPhrase ?? "Bridge request failed." : body);
    }

    private static string NormalizeBaseUrl(string value)
    {
        var trimmed = value.Trim().TrimEnd('/');
        return Uri.TryCreate(trimmed, UriKind.Absolute, out _) ? trimmed : "http://127.0.0.1:8787";
    }

    private sealed record TaskListResponse(IReadOnlyList<BridgeTask> Tasks);
}
