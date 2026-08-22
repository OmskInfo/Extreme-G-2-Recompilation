using System.ComponentModel;
using System.Diagnostics;
using System.Text;

namespace CodexBridgeHost;

public sealed class MainForm : Form
{
    private readonly HostSettingsStore settingsStore = new();
    private readonly BridgeProcessRunner runner = new();
    private readonly CancellationTokenSource lifetime = new();
    private readonly TextBox bridgeDirectoryTextBox = new() { Dock = DockStyle.Fill };
    private readonly TextBox workspaceTextBox = new() { Dock = DockStyle.Fill };
    private readonly TextBox monitorPathTextBox = new() { Dock = DockStyle.Fill };
    private readonly ComboBox adapterComboBox = new() { DropDownStyle = ComboBoxStyle.DropDownList, Width = 100 };
    private readonly NumericUpDown portSpinner = new() { Minimum = 1, Maximum = 65535, Value = 8787, Width = 90 };
    private readonly Button startButton = new() { Text = "Start", AutoSize = true };
    private readonly Button stopButton = new() { Text = "Stop", AutoSize = true, Enabled = false };
    private readonly Button restartButton = new() { Text = "Restart", AutoSize = true, Enabled = false };
    private readonly Button browseBridgeButton = new() { Text = "Browse", AutoSize = true };
    private readonly Button browseMonitorButton = new() { Text = "Browse", AutoSize = true };
    private readonly Button copyPairingButton = new() { Text = "Copy", AutoSize = true, Enabled = false };
    private readonly Button openMonitorButton = new() { Text = "Open monitor", AutoSize = true };
    private readonly Button tailscaleButton = new() { Text = "Tailscale Serve", AutoSize = true };
    private readonly TextBox pairingCodeTextBox = new() { ReadOnly = true, Width = 130, Font = new Font(FontFamily.GenericSansSerif, 16f, FontStyle.Bold) };
    private readonly Label pairingExpiryLabel = new() { AutoSize = true, Text = "Waiting for bridge" };
    private readonly Label processStatusLabel = new() { AutoSize = true, Text = "Stopped" };
    private readonly Label listeningLabel = new() { AutoSize = true, Text = "Not listening" };
    private readonly Label taskLabel = new() { AutoSize = true, Text = "No task" };
    private readonly Label adapterLabel = new() { AutoSize = true, Text = "Adapter: fake" };
    private readonly RichTextBox logTextBox = new()
    {
        Dock = DockStyle.Fill,
        ReadOnly = true,
        BackColor = Color.FromArgb(24, 27, 32),
        ForeColor = Color.Gainsboro,
        DetectUrls = false,
        Font = new Font(FontFamily.GenericMonospace, 9f)
    };
    private BridgeFacts facts = BridgeFacts.Empty("fake");
    private bool attachedToExternalBridge;
    private bool closing;

    public MainForm()
    {
        Text = "Codex Bridge Host";
        StartPosition = FormStartPosition.CenterScreen;
        MinimumSize = new Size(780, 600);
        Size = new Size(1000, 760);
        Icon = SystemIcons.Application;

        LoadSettings();
        BuildLayout();
        WireEvents();
        tailscaleButton.Enabled = FindTailscale() is not null;
        UpdateButtons(false);
    }

    protected override async void OnFormClosing(FormClosingEventArgs e)
    {
        closing = true;
        lifetime.Cancel();
        await runner.StopAsync();
        runner.Dispose();
        base.OnFormClosing(e);
    }

    private void LoadSettings()
    {
        var settings = settingsStore.Load();
        bridgeDirectoryTextBox.Text = settings.BridgeDirectory;
        workspaceTextBox.Text = settings.CodexWorkspace;
        monitorPathTextBox.Text = settings.MonitorPath;
        portSpinner.Value = settings.Port;
        adapterComboBox.Items.AddRange(new object[] { "fake", "codex" });
        adapterComboBox.SelectedItem = settings.Adapter is "codex" ? "codex" : "fake";
    }

    private void BuildLayout()
    {
        var root = new TableLayoutPanel
        {
            Dock = DockStyle.Fill,
            Padding = new Padding(10),
            ColumnCount = 1,
            RowCount = 5
        };
        root.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        root.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        root.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        root.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        root.RowStyles.Add(new RowStyle(SizeType.Percent, 100));

        root.Controls.Add(BuildSettingsPanel(), 0, 0);
        root.Controls.Add(BuildActionPanel(), 0, 1);
        root.Controls.Add(BuildStatusPanel(), 0, 2);
        root.Controls.Add(BuildPairingPanel(), 0, 3);
        root.Controls.Add(BuildLogPanel(), 0, 4);
        Controls.Add(root);
    }

    private Control BuildSettingsPanel()
    {
        var panel = new TableLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, ColumnCount = 4, RowCount = 3 };
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));

        panel.Controls.Add(new Label { Text = "Bridge directory", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 0);
        panel.Controls.Add(bridgeDirectoryTextBox, 1, 0);
        panel.Controls.Add(browseBridgeButton, 2, 0);
        panel.Controls.Add(new Label { Text = "Port", AutoSize = true, Anchor = AnchorStyles.Left }, 3, 0);
        panel.Controls.Add(new Label { Text = "Adapter", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 1);
        panel.Controls.Add(adapterComboBox, 1, 1);
        panel.Controls.Add(new Label { Text = "Codex workspace", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 2);
        panel.Controls.Add(workspaceTextBox, 1, 2);
        panel.SetColumnSpan(workspaceTextBox, 3);
        return panel;
    }

    private Control BuildActionPanel()
    {
        var panel = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, WrapContents = false };
        panel.Controls.Add(startButton);
        panel.Controls.Add(stopButton);
        panel.Controls.Add(restartButton);
        panel.Controls.Add(openMonitorButton);
        panel.Controls.Add(tailscaleButton);
        return panel;
    }

    private Control BuildStatusPanel()
    {
        var panel = new FlowLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, WrapContents = false };
        panel.Controls.Add(new Label { Text = "Process:", AutoSize = true, Padding = new Padding(0, 5, 3, 0) });
        panel.Controls.Add(processStatusLabel);
        panel.Controls.Add(new Label { Text = "Listening:", AutoSize = true, Padding = new Padding(15, 5, 3, 0) });
        panel.Controls.Add(listeningLabel);
        panel.Controls.Add(new Label { Text = "Task:", AutoSize = true, Padding = new Padding(15, 5, 3, 0) });
        panel.Controls.Add(taskLabel);
        panel.Controls.Add(adapterLabel);
        return panel;
    }

    private Control BuildPairingPanel()
    {
        var panel = new TableLayoutPanel { Dock = DockStyle.Fill, AutoSize = true, ColumnCount = 5 };
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        panel.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        panel.Controls.Add(new Label { Text = "Pairing code", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 0);
        panel.Controls.Add(pairingCodeTextBox, 1, 0);
        panel.Controls.Add(copyPairingButton, 2, 0);
        panel.Controls.Add(pairingExpiryLabel, 3, 0);
        panel.Controls.Add(new Label { Text = "Monitor path", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 1);
        panel.Controls.Add(monitorPathTextBox, 1, 1);
        panel.SetColumnSpan(monitorPathTextBox, 3);
        panel.Controls.Add(browseMonitorButton, 4, 1);
        return panel;
    }

    private Control BuildLogPanel()
    {
        var group = new GroupBox { Text = "Bridge output", Dock = DockStyle.Fill, Padding = new Padding(8) };
        group.Controls.Add(logTextBox);
        return group;
    }

    private void WireEvents()
    {
        startButton.Click += async (_, _) => await StartBridgeAsync();
        stopButton.Click += async (_, _) => await StopBridgeAsync();
        restartButton.Click += async (_, _) => await RestartBridgeAsync();
        browseBridgeButton.Click += (_, _) => BrowseBridgeDirectory();
        browseMonitorButton.Click += (_, _) => BrowseMonitorPath();
        copyPairingButton.Click += (_, _) => CopyPairingCode();
        openMonitorButton.Click += (_, _) => OpenMonitor();
        tailscaleButton.Click += async (_, _) => await StartTailscaleServeAsync();
    }

    private async Task StartBridgeAsync()
    {
        var settings = ReadSettings();
        var validation = BridgeProcessRunner.Validate(settings);
        if (validation is not null)
        {
            AppendLog(validation, BridgeLogSeverity.Error);
            return;
        }

        try
        {
            settingsStore.Save(settings);

            if (await BridgeProcessRunner.IsHealthyAsync(settings.Port, lifetime.Token))
            {
                attachedToExternalBridge = true;
                facts = BridgeFacts.Empty(settings.Adapter) with
                {
                    ListeningUrl = $"http://127.0.0.1:{settings.Port}"
                };
                AppendLog($"A healthy bridge is already running on port {settings.Port}; attached without starting a duplicate.", BridgeLogSeverity.Info);
                processStatusLabel.Text = "Attached";
                UpdateFacts();
                UpdateButtons(true);
                return;
            }

            attachedToExternalBridge = false;
            facts = BridgeFacts.Empty(settings.Adapter);
            UpdateFacts();
            AppendLog("Starting bridge child process.", BridgeLogSeverity.Info);
            await runner.StartAsync(settings, line => HandleProcessLine(line, false), line => HandleProcessLine(line, true), HandleProcessExit, lifetime.Token);
            UpdateButtons(true);
        }
        catch (Exception error)
        {
            AppendLog(error.Message, BridgeLogSeverity.Error);
            UpdateButtons(false);
        }
    }

    private async Task StopBridgeAsync()
    {
        if (attachedToExternalBridge)
        {
            AppendLog("Stopping the existing bridge process.", BridgeLogSeverity.Info);
            var stopped = await BridgeProcessRunner.StopExternalAsync(ReadSettings(), lifetime.Token);
            attachedToExternalBridge = false;
            processStatusLabel.Text = stopped ? "Stopped" : "Still running";
            AppendLog(
                stopped ? "Existing bridge stopped and its port can be reused." : "Could not identify the bridge process; it was left running.",
                stopped ? BridgeLogSeverity.Info : BridgeLogSeverity.Error);
            UpdateFacts();
            UpdateButtons(false);
            return;
        }

        AppendLog("Stopping bridge child process.", BridgeLogSeverity.Info);
        await runner.StopAsync();
        UpdateButtons(false);
    }

    private async Task RestartBridgeAsync()
    {
        await StopBridgeAsync();
        await Task.Delay(250);
        await StartBridgeAsync();
    }

    private void HandleProcessLine(string line, bool isError)
    {
        if (IsDisposed || closing)
        {
            return;
        }

        BeginInvoke(() =>
        {
            var parsed = BridgeLogParser.Parse(line, facts);
            facts = parsed.Facts;
            AppendLog(line, isError ? BridgeLogSeverity.Error : parsed.Severity);
            UpdateFacts();
        });
    }

    private void HandleProcessExit(int? exitCode)
    {
        if (IsDisposed || closing)
        {
            return;
        }

        BeginInvoke(() =>
        {
            AppendLog($"Bridge process exited with code {exitCode?.ToString() ?? "unknown"}.", exitCode is 0 or null ? BridgeLogSeverity.Info : BridgeLogSeverity.Error);
            attachedToExternalBridge = false;
            processStatusLabel.Text = exitCode is 0 ? "Stopped" : $"Exited ({exitCode})";
            UpdateButtons(false);
        });
    }

    private HostSettings ReadSettings() => new(
        bridgeDirectoryTextBox.Text,
        (int)portSpinner.Value,
        adapterComboBox.SelectedItem?.ToString() ?? "fake",
        workspaceTextBox.Text,
        monitorPathTextBox.Text);

    private void UpdateFacts()
    {
        listeningLabel.Text = string.IsNullOrWhiteSpace(facts.ListeningUrl) ? "Not listening" : facts.ListeningUrl;
        pairingCodeTextBox.Text = facts.PairingCode;
        pairingExpiryLabel.Text = string.IsNullOrWhiteSpace(facts.PairingExpiry) ? "Waiting for bridge" : facts.PairingExpiry;
        taskLabel.Text = string.IsNullOrWhiteSpace(facts.TaskId) ? "No task" : facts.TaskId;
        adapterLabel.Text = $"Adapter: {facts.Adapter}";
        copyPairingButton.Enabled = facts.PairingCode.Length == 6;
    }

    private void UpdateButtons(bool running)
    {
        startButton.Enabled = !running;
        stopButton.Enabled = running;
        stopButton.Text = attachedToExternalBridge ? "Detach" : "Stop";
        restartButton.Enabled = running && !attachedToExternalBridge;
        adapterComboBox.Enabled = !running;
        portSpinner.Enabled = !running;
        bridgeDirectoryTextBox.Enabled = !running;
        browseBridgeButton.Enabled = !running;
    }

    private void BrowseBridgeDirectory()
    {
        using var dialog = new FolderBrowserDialog { SelectedPath = bridgeDirectoryTextBox.Text, Description = "Select the CodexPhoneBridge directory" };
        if (dialog.ShowDialog(this) == DialogResult.OK)
        {
            bridgeDirectoryTextBox.Text = dialog.SelectedPath;
        }
    }

    private void BrowseMonitorPath()
    {
        using var dialog = new OpenFileDialog { Filter = "Executable (*.exe)|*.exe|All files (*.*)|*.*", FileName = monitorPathTextBox.Text };
        if (dialog.ShowDialog(this) == DialogResult.OK)
        {
            monitorPathTextBox.Text = dialog.FileName;
            settingsStore.Save(ReadSettings());
        }
    }

    private void CopyPairingCode()
    {
        if (pairingCodeTextBox.Text.Length == 6)
        {
            Clipboard.SetText(pairingCodeTextBox.Text);
            AppendLog("Pairing code copied to clipboard.", BridgeLogSeverity.Info);
        }
    }

    private void OpenMonitor()
    {
        var path = monitorPathTextBox.Text;
        if (string.IsNullOrWhiteSpace(path))
        {
            path = Path.Combine(bridgeDirectoryTextBox.Text, "desktop-monitor", "bin", "Release", "net8.0-windows", "CodexBridgeMonitor.exe");
        }

        if (!File.Exists(path))
        {
            AppendLog($"Monitor executable was not found: {path}", BridgeLogSeverity.Error);
            return;
        }

        var url = string.IsNullOrWhiteSpace(facts.ListeningUrl) ? $"http://127.0.0.1:{portSpinner.Value}" : facts.ListeningUrl;
        Process.Start(new ProcessStartInfo { FileName = path, Arguments = $"\"{url}\"", UseShellExecute = true });
        monitorPathTextBox.Text = path;
        settingsStore.Save(ReadSettings());
    }

    private async Task StartTailscaleServeAsync()
    {
        var tailscale = FindTailscale();
        if (tailscale is null)
        {
            AppendLog("tailscale.exe was not found on PATH.", BridgeLogSeverity.Error);
            return;
        }

        var startInfo = new ProcessStartInfo
        {
            FileName = tailscale,
            Arguments = $"serve --bg http://127.0.0.1:{portSpinner.Value}",
            UseShellExecute = false,
            RedirectStandardOutput = true,
            RedirectStandardError = true,
            CreateNoWindow = true
        };
        using var process = Process.Start(startInfo);
        if (process is null)
        {
            AppendLog("Unable to start tailscale.exe.", BridgeLogSeverity.Error);
            return;
        }

        var output = await process.StandardOutput.ReadToEndAsync();
        var error = await process.StandardError.ReadToEndAsync();
        await process.WaitForExitAsync();
        foreach (var line in output.SplitLines()) AppendLog(line, BridgeLogSeverity.Info);
        foreach (var line in error.SplitLines()) AppendLog(line, BridgeLogSeverity.Error);
    }

    private static string? FindTailscale()
    {
        try
        {
            var startInfo = new ProcessStartInfo { FileName = "where.exe", Arguments = "tailscale.exe", UseShellExecute = false, RedirectStandardOutput = true, CreateNoWindow = true };
            using var process = Process.Start(startInfo);
            if (process is null) return null;
            var path = process.StandardOutput.ReadLine();
            process.WaitForExit(1000);
            return string.IsNullOrWhiteSpace(path) ? null : path.Trim();
        }
        catch (Win32Exception)
        {
            return null;
        }
    }

    private void AppendLog(string message, BridgeLogSeverity severity)
    {
        if (InvokeRequired)
        {
            BeginInvoke(() => AppendLog(message, severity));
            return;
        }

        var prefix = severity switch
        {
            BridgeLogSeverity.Error => "ERROR",
            BridgeLogSeverity.Warning => "WARN",
            _ => "INFO"
        };
        logTextBox.AppendText($"[{DateTime.Now:HH:mm:ss}] {prefix} {message}{Environment.NewLine}");
        if (logTextBox.Lines.Length > 2000)
        {
            logTextBox.Lines = logTextBox.Lines.Skip(logTextBox.Lines.Length - 2000).ToArray();
        }
        logTextBox.SelectionStart = logTextBox.TextLength;
        logTextBox.ScrollToCaret();
    }
}

file static class StringExtensions
{
    public static IEnumerable<string> SplitLines(this string value) =>
        value.Split(new[] { "\r\n", "\n", "\r" }, StringSplitOptions.RemoveEmptyEntries | StringSplitOptions.TrimEntries);
}
