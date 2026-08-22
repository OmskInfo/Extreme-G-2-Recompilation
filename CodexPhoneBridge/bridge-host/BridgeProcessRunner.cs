using System.Diagnostics;

namespace CodexBridgeHost;

public sealed class BridgeProcessRunner : IDisposable
{
    private Process? process;
    private readonly object gate = new();

    public bool IsRunning
    {
        get
        {
            lock (gate)
            {
                return process is { HasExited: false };
            }
        }
    }

    public Process? OwnedProcess
    {
        get
        {
            lock (gate)
            {
                return process;
            }
        }
    }

    public static string? Validate(HostSettings settings)
    {
        if (!Directory.Exists(settings.BridgeDirectory))
        {
            return $"Bridge directory does not exist: {settings.BridgeDirectory}";
        }

        if (!File.Exists(Path.Combine(settings.BridgeDirectory, "package.json")) ||
            !Directory.Exists(Path.Combine(settings.BridgeDirectory, "src")))
        {
            return "Bridge directory must contain package.json and src.";
        }

        if (settings.Port is < 1 or > 65535)
        {
            return "Port must be between 1 and 65535.";
        }

        if (!string.Equals(settings.Adapter, "fake", StringComparison.OrdinalIgnoreCase) &&
            !string.Equals(settings.Adapter, "codex", StringComparison.OrdinalIgnoreCase))
        {
            return "Adapter must be fake or codex.";
        }

        if (string.Equals(settings.Adapter, "codex", StringComparison.OrdinalIgnoreCase) &&
            !Directory.Exists(settings.CodexWorkspace))
        {
            return $"Codex workspace does not exist: {settings.CodexWorkspace}";
        }

        return null;
    }

    public static async Task<bool> IsHealthyAsync(int port, CancellationToken cancellationToken)
    {
        using var client = new HttpClient { Timeout = TimeSpan.FromSeconds(1.5) };
        try
        {
            using var response = await client.GetAsync($"http://127.0.0.1:{port}/api/v1/health", cancellationToken).ConfigureAwait(false);
            if (!response.IsSuccessStatusCode)
            {
                return false;
            }

            var body = await response.Content.ReadAsStringAsync(cancellationToken).ConfigureAwait(false);
            return body.Contains("codex-phone-bridge", StringComparison.OrdinalIgnoreCase);
        }
        catch (HttpRequestException)
        {
            return false;
        }
        catch (TaskCanceledException)
        {
            return false;
        }
    }

    public static async Task<int?> FindBridgeProcessIdAsync(HostSettings settings, CancellationToken cancellationToken)
    {
        var pidPath = Path.Combine(settings.BridgeDirectory, "data", "bridge.pid");
        if (int.TryParse(ReadTextFile(pidPath), out var pid) && IsNodeProcess(pid))
        {
            return pid;
        }

        var processId = await FindListeningProcessIdAsync(settings.Port, cancellationToken).ConfigureAwait(false);
        return processId is not null && IsNodeProcess(processId.Value) ? processId : null;
    }

    public static async Task<bool> StopExternalAsync(HostSettings settings, CancellationToken cancellationToken)
    {
        var processId = await FindBridgeProcessIdAsync(settings, cancellationToken).ConfigureAwait(false);
        if (processId is null || processId.Value == Environment.ProcessId)
        {
            return false;
        }

        try
        {
            using var bridge = Process.GetProcessById(processId.Value);
            bridge.Kill(entireProcessTree: true);
            await bridge.WaitForExitAsync(cancellationToken).ConfigureAwait(false);
            return true;
        }
        catch (ArgumentException)
        {
            return true;
        }
        catch (InvalidOperationException)
        {
            return false;
        }
    }

    private static string ReadTextFile(string path)
    {
        try
        {
            return File.Exists(path) ? File.ReadAllText(path).Trim() : string.Empty;
        }
        catch (IOException)
        {
            return string.Empty;
        }
    }

    private static bool IsNodeProcess(int processId)
    {
        try
        {
            using var process = Process.GetProcessById(processId);
            return process.ProcessName.Equals("node", StringComparison.OrdinalIgnoreCase);
        }
        catch (ArgumentException)
        {
            return false;
        }
    }

    private static async Task<int?> FindListeningProcessIdAsync(int port, CancellationToken cancellationToken)
    {
        var startInfo = new ProcessStartInfo
        {
            FileName = "netstat.exe",
            Arguments = "-ano -p tcp",
            UseShellExecute = false,
            RedirectStandardOutput = true,
            CreateNoWindow = true
        };
        using var process = Process.Start(startInfo);
        if (process is null)
        {
            return null;
        }

        var output = await process.StandardOutput.ReadToEndAsync(cancellationToken).ConfigureAwait(false);
        await process.WaitForExitAsync(cancellationToken).ConfigureAwait(false);
        var suffix = $":{port}";
        foreach (var line in output.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
        {
            var columns = line.Split(' ', StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
            if (columns.Length >= 5 &&
                columns[0].Equals("TCP", StringComparison.OrdinalIgnoreCase) &&
                columns[1].EndsWith(suffix, StringComparison.OrdinalIgnoreCase) &&
                columns[3].Equals("LISTENING", StringComparison.OrdinalIgnoreCase) &&
                int.TryParse(columns[4], out var processId))
            {
                return processId;
            }
        }

        return null;
    }

    public static Dictionary<string, string> BuildEnvironment(HostSettings settings)
    {
        var values = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase)
        {
            ["OPENXG2_BRIDGE_HOST"] = "127.0.0.1",
            ["OPENXG2_BRIDGE_PORT"] = settings.Port.ToString(),
            ["OPENXG2_BRIDGE_DB"] = Path.Combine(settings.BridgeDirectory, "data", "bridge.sqlite"),
            ["OPENXG2_BRIDGE_PID"] = Path.Combine(settings.BridgeDirectory, "data", "bridge.pid"),
            ["OPENXG2_BRIDGE_ADAPTER"] = settings.Adapter.ToLowerInvariant()
        };

        if (values["OPENXG2_BRIDGE_ADAPTER"] == "codex" && !string.IsNullOrWhiteSpace(settings.CodexWorkspace))
        {
            values["OPENXG2_CODEX_WORKSPACE"] = settings.CodexWorkspace;
        }

        if (values["OPENXG2_BRIDGE_ADAPTER"] == "codex")
        {
            var codexPath = FindCodexExecutable();
            if (codexPath is not null)
            {
                values["OPENXG2_CODEX_PATH"] = codexPath;
                var codexDirectory = Path.GetDirectoryName(codexPath);
                if (!string.IsNullOrWhiteSpace(codexDirectory))
                {
                    var inheritedPath = Environment.GetEnvironmentVariable("PATH") ?? string.Empty;
                    values["PATH"] = string.Join(Path.PathSeparator, codexDirectory, inheritedPath);
                }
            }
        }

        return values;
    }

    private static string? FindCodexExecutable()
    {
        var configured = Environment.GetEnvironmentVariable("OPENXG2_CODEX_PATH");
        if (!string.IsNullOrWhiteSpace(configured) && File.Exists(configured))
        {
            return configured;
        }

        var userProfile = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        var preferredPaths = new[]
        {
            Path.Combine(userProfile, ".codex", "plugins", ".plugin-appserver", "codex.exe"),
            Path.Combine(userProfile, ".codex", ".sandbox-bin", "codex.exe")
        };
        foreach (var candidate in preferredPaths)
        {
            if (File.Exists(candidate))
            {
                return candidate;
            }
        }

        var path = Environment.GetEnvironmentVariable("PATH") ?? string.Empty;
        foreach (var directory in path.Split(Path.PathSeparator, StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries))
        {
            var candidate = Path.Combine(directory, "codex.exe");
            if (File.Exists(candidate) && !candidate.Contains("\\WindowsApps\\", StringComparison.OrdinalIgnoreCase))
            {
                return candidate;
            }
        }

        return null;
    }

    public Task StartAsync(
        HostSettings settings,
        Action<string> onOutput,
        Action<string> onError,
        Action<int?> onExit,
        CancellationToken cancellationToken)
    {
        var validation = Validate(settings);
        if (validation is not null)
        {
            throw new InvalidOperationException(validation);
        }

        lock (gate)
        {
            if (process is { HasExited: false })
            {
                throw new InvalidOperationException("The bridge is already running under this host.");
            }

            var startInfo = new ProcessStartInfo
            {
                FileName = "node.exe",
                WorkingDirectory = settings.BridgeDirectory,
                UseShellExecute = false,
                CreateNoWindow = true,
                RedirectStandardOutput = true,
                RedirectStandardError = true
            };
            startInfo.ArgumentList.Add("--import");
            startInfo.ArgumentList.Add("tsx");
            startInfo.ArgumentList.Add("src/index.ts");
            foreach (var pair in BuildEnvironment(settings))
            {
                startInfo.Environment[pair.Key] = pair.Value;
            }

            var owned = new Process { StartInfo = startInfo, EnableRaisingEvents = true };
            owned.OutputDataReceived += (_, args) =>
            {
                if (args.Data is not null)
                {
                    onOutput(args.Data);
                }
            };
            owned.ErrorDataReceived += (_, args) =>
            {
                if (args.Data is not null)
                {
                    onError(args.Data);
                }
            };
            owned.Exited += (_, _) =>
            {
                int? exitCode = null;
                try
                {
                    exitCode = owned.ExitCode;
                }
                catch (InvalidOperationException)
                {
                }
                onExit(exitCode);
            };

            if (!owned.Start())
            {
                owned.Dispose();
                throw new InvalidOperationException("npm.cmd could not be started.");
            }

            owned.BeginOutputReadLine();
            owned.BeginErrorReadLine();
            process = owned;
            cancellationToken.Register(() => _ = StopAsync());
        }

        return Task.CompletedTask;
    }

    public async Task StopAsync()
    {
        Process? owned;
        lock (gate)
        {
            owned = process;
        }

        if (owned is null || owned.HasExited)
        {
            return;
        }

        try
        {
            if (!owned.WaitForExit(2500))
            {
                owned.Kill(entireProcessTree: true);
                await owned.WaitForExitAsync().ConfigureAwait(false);
            }
        }
        catch (InvalidOperationException)
        {
        }
    }

    public void Dispose()
    {
        Process? owned;
        lock (gate)
        {
            owned = process;
            process = null;
        }

        if (owned is { HasExited: false })
        {
            try
            {
                owned.Kill(entireProcessTree: true);
                owned.WaitForExit(1500);
            }
            catch (InvalidOperationException)
            {
            }
        }
        owned?.Dispose();
    }
}
