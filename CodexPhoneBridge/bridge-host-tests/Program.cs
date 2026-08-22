using CodexBridgeHost;

var tests = new (string Name, Action Run)[]
{
    ("Parses pairing code", ParsePairingCode),
    ("Parses listening URL and task ID", ParseListeningAndTask),
    ("Flags operational errors", FlagsErrors),
    ("Validates settings", ValidatesSettings),
    ("Builds fake environment", BuildsFakeEnvironment),
    ("Adds Codex path for Codex environment", AddsCodexPath),
    ("Round-trips settings", RoundTripsSettings)
};

foreach (var test in tests)
{
    try
    {
        test.Run();
        Console.WriteLine($"PASS {test.Name}");
    }
    catch (Exception error)
    {
        Console.Error.WriteLine($"FAIL {test.Name}: {error.Message}");
        Environment.ExitCode = 1;
    }
}

static void ParsePairingCode()
{
    var result = BridgeLogParser.Parse(
        "Pairing code: 267641 (expires in 10 minutes)",
        BridgeFacts.Empty("fake"));
    Assert(result.Facts.PairingCode == "267641", "pairing code should be parsed");
    Assert(result.Facts.PairingExpiry == "expires in 10 minutes", "pairing expiry should be parsed");
}

static void ParseListeningAndTask()
{
    var result = BridgeLogParser.Parse(
        "Task id: task-123.",
        BridgeLogParser.Parse("Codex Phone Bridge listening on http://127.0.0.1:8787", BridgeFacts.Empty("fake")).Facts);
    Assert(result.Facts.ListeningUrl == "http://127.0.0.1:8787", "listening URL should be parsed");
    Assert(result.Facts.TaskId == "task-123", "task ID should be parsed");
}

static void FlagsErrors()
{
    Assert(BridgeLogParser.IsOperationalError("Error: port already in use"), "error should be recognized");
    Assert(BridgeLogParser.Parse("warning: retrying", BridgeFacts.Empty("fake")).Severity == BridgeLogSeverity.Warning, "warning should be recognized");
}

static void ValidatesSettings()
{
    Assert(BridgeProcessRunner.Validate(new HostSettings(@"C:\missing", 8787, "fake", "", "")) != null, "missing directory should fail");
    Assert(BridgeProcessRunner.Validate(new HostSettings(@"C:\", 0, "fake", "", "")) != null, "invalid port should fail");
    Assert(BridgeProcessRunner.Validate(new HostSettings(@"C:\", 8787, "other", "", "")) != null, "invalid adapter should fail");
    Assert(BridgeProcessRunner.Validate(new HostSettings(@"C:\", 8787, "codex", @"C:\missing-workspace", "")) != null, "missing Codex workspace should fail");
}

static void BuildsFakeEnvironment()
{
    var settings = new HostSettings(@"C:\bridge", 9000, "fake", @"C:\workspace", "");
    var environment = BridgeProcessRunner.BuildEnvironment(settings);
    Assert(environment["OPENXG2_BRIDGE_HOST"] == "127.0.0.1", "host should be local");
    Assert(environment["OPENXG2_BRIDGE_PORT"] == "9000", "port should be passed");
    Assert(environment["OPENXG2_BRIDGE_ADAPTER"] == "fake", "fake adapter should be passed");
    Assert(environment["OPENXG2_BRIDGE_PID"] == Path.Combine(settings.BridgeDirectory, "data", "bridge.pid"), "pid path should be passed");
    Assert(!environment.ContainsKey("OPENXG2_CODEX_WORKSPACE"), "fake mode should omit Codex workspace");
}

static void AddsCodexPath()
{
    var settings = new HostSettings(@"C:\bridge", 9000, "codex", @"C:\workspace", "");
    var environment = BridgeProcessRunner.BuildEnvironment(settings);
    Assert(environment["OPENXG2_CODEX_WORKSPACE"] == @"C:\workspace", "Codex workspace should be passed");
    Assert(environment.ContainsKey("OPENXG2_CODEX_PATH"), "Codex executable should be detected from PATH");
    Assert(File.Exists(environment["OPENXG2_CODEX_PATH"]), "detected Codex executable should exist");
    Assert(environment["PATH"].StartsWith(Path.GetDirectoryName(environment["OPENXG2_CODEX_PATH"]) + Path.PathSeparator, StringComparison.OrdinalIgnoreCase), "Codex directory should be first on PATH");
}

static void RoundTripsSettings()
{
    var path = Path.Combine(Path.GetTempPath(), "codex-bridge-host-test-" + Guid.NewGuid() + ".json");
    var existingWorkspace = Directory.GetCurrentDirectory();
    try
    {
        var store = new HostSettingsStore(path);
        var expected = new HostSettings(existingWorkspace, 9010, "codex", existingWorkspace, "monitor.exe");
        store.Save(expected);
        var actual = store.Load();
        Assert(actual == expected, "settings should round-trip");
    }
    finally
    {
        File.Delete(path);
    }
}

static void Assert(bool condition, string message)
{
    if (!condition)
    {
        throw new InvalidOperationException(message);
    }
}
