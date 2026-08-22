using System.Text;

namespace CodexBridgeMonitor;

public sealed class MainForm : Form
{
    private readonly BridgeClient client;
    private readonly TextBox bridgeUrlTextBox = new();
    private readonly Button connectButton = new() { Text = "Connect", AutoSize = true };
    private readonly Label connectionLabel = new() { AutoSize = true, Text = "Disconnected" };
    private readonly TextBox pairingCodeTextBox = new() { Width = 100 };
    private readonly Button pairButton = new() { Text = "Pair", AutoSize = true };
    private readonly Label adapterLabel = new() { AutoSize = true, Text = "Adapter: unknown" };
    private readonly ComboBox taskComboBox = new() { DropDownStyle = ComboBoxStyle.DropDownList, Dock = DockStyle.Fill };
    private readonly Button refreshTasksButton = new() { Text = "Refresh tasks", AutoSize = true };
    private readonly TextBox threadIdTextBox = new() { ReadOnly = true, Dock = DockStyle.Fill };
    private readonly Button copyThreadButton = new() { Text = "Copy", AutoSize = true };
    private readonly RichTextBox eventLog = new()
    {
        ReadOnly = true,
        Dock = DockStyle.Fill,
        BackColor = Color.FromArgb(24, 27, 32),
        ForeColor = Color.Gainsboro,
        DetectUrls = false,
        Font = new Font(FontFamily.GenericMonospace, 9f)
    };
    private readonly TextBox replyTextBox = new() { Dock = DockStyle.Fill };
    private readonly Button sendButton = new() { Text = "Send", AutoSize = true };
    private readonly Button continueButton = new() { Text = "Continue", AutoSize = true };
    private readonly Button statusButton = new() { Text = "Status", AutoSize = true };
    private readonly Button stopButton = new() { Text = "Stop", AutoSize = true };
    private readonly Button approveButton = new() { Text = "Approve", AutoSize = true };
    private readonly Label taskStatusLabel = new() { AutoSize = true, Text = "No task selected" };
    private readonly CancellationTokenSource lifetime = new();
    private CancellationTokenSource? streamCancellation;
    private IReadOnlyList<BridgeTask> tasks = Array.Empty<BridgeTask>();

    public MainForm(string? initialUrl = null)
    {
        var settings = ProtectedSettings.Load();
        client = new BridgeClient(settings);
        bridgeUrlTextBox.Text = string.IsNullOrWhiteSpace(initialUrl) ? settings.BridgeUrl : initialUrl;

        Text = "Codex Bridge Monitor";
        StartPosition = FormStartPosition.CenterScreen;
        MinimumSize = new Size(760, 520);
        Size = new Size(1040, 720);
        Icon = SystemIcons.Application;

        BuildLayout();
        WireEvents();
        UpdateAuthControls(false);
    }

    protected override void OnFormClosed(FormClosedEventArgs e)
    {
        streamCancellation?.Cancel();
        lifetime.Cancel();
        client.Dispose();
        base.OnFormClosed(e);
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

        root.Controls.Add(BuildConnectionRow(), 0, 0);
        root.Controls.Add(BuildPairRow(), 0, 1);
        root.Controls.Add(BuildTaskRow(), 0, 2);
        root.Controls.Add(BuildThreadRow(), 0, 3);
        root.Controls.Add(BuildEventPanel(), 0, 4);
        Controls.Add(root);
    }

    private Control BuildConnectionRow()
    {
        var row = new TableLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, ColumnCount = 5 };
        row.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        row.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        row.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        row.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        row.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        row.Controls.Add(new Label { Text = "Bridge URL", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 0);
        bridgeUrlTextBox.Dock = DockStyle.Fill;
        row.Controls.Add(bridgeUrlTextBox, 1, 0);
        row.Controls.Add(connectButton, 2, 0);
        row.Controls.Add(connectionLabel, 3, 0);
        row.Controls.Add(adapterLabel, 4, 0);
        return row;
    }

    private Control BuildPairRow()
    {
        var row = new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, WrapContents = false };
        row.Controls.Add(new Label { Text = "Pairing code", AutoSize = true, Padding = new Padding(0, 5, 5, 0) });
        row.Controls.Add(pairingCodeTextBox);
        row.Controls.Add(pairButton);
        return row;
    }

    private Control BuildTaskRow()
    {
        var row = new TableLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, ColumnCount = 4 };
        row.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        row.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        row.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        row.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        row.Controls.Add(new Label { Text = "Task", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 0);
        row.Controls.Add(taskComboBox, 1, 0);
        row.Controls.Add(refreshTasksButton, 2, 0);
        row.Controls.Add(taskStatusLabel, 3, 0);
        return row;
    }

    private Control BuildThreadRow()
    {
        var row = new TableLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, ColumnCount = 3 };
        row.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        row.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        row.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        row.Controls.Add(new Label { Text = "Codex thread ID", AutoSize = true, Anchor = AnchorStyles.Left }, 0, 0);
        row.Controls.Add(threadIdTextBox, 1, 0);
        row.Controls.Add(copyThreadButton, 2, 0);
        return row;
    }

    private Control BuildEventPanel()
    {
        var panel = new TableLayoutPanel { Dock = DockStyle.Fill, RowCount = 2, ColumnCount = 1 };
        panel.RowStyles.Add(new RowStyle(SizeType.Percent, 100));
        panel.RowStyles.Add(new RowStyle(SizeType.AutoSize));
        panel.Controls.Add(eventLog, 0, 0);

        var commandPanel = new TableLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, ColumnCount = 2, RowCount = 2 };
        commandPanel.ColumnStyles.Add(new ColumnStyle(SizeType.Percent, 100));
        commandPanel.ColumnStyles.Add(new ColumnStyle(SizeType.AutoSize));
        commandPanel.Controls.Add(replyTextBox, 0, 0);
        commandPanel.Controls.Add(sendButton, 1, 0);
        var buttons = new FlowLayoutPanel { AutoSize = true, Dock = DockStyle.Fill, WrapContents = false };
        buttons.Controls.Add(continueButton);
        buttons.Controls.Add(statusButton);
        buttons.Controls.Add(stopButton);
        buttons.Controls.Add(approveButton);
        commandPanel.Controls.Add(buttons, 0, 1);
        commandPanel.SetColumnSpan(buttons, 2);
        panel.Controls.Add(commandPanel, 0, 1);
        return panel;
    }

    private void WireEvents()
    {
        connectButton.Click += async (_, _) => await ConnectAsync();
        pairButton.Click += async (_, _) => await PairAsync();
        refreshTasksButton.Click += async (_, _) => await LoadTasksAsync();
        taskComboBox.SelectedIndexChanged += async (_, _) => await SelectTaskAsync();
        copyThreadButton.Click += (_, _) => CopyThreadId();
        sendButton.Click += async (_, _) => await SendMessageAsync();
        continueButton.Click += async (_, _) => await SendCommandAsync("CONTINUE");
        statusButton.Click += async (_, _) => await SendCommandAsync("STATUS");
        stopButton.Click += async (_, _) => await SendCommandAsync("STOP");
        approveButton.Click += async (_, _) => await SendCommandAsync("APPROVE");
    }

    private async Task ConnectAsync()
    {
        try
        {
            SetBusy(true);
            client.SetBaseUrl(bridgeUrlTextBox.Text);
            var health = await client.CheckHealthAsync(lifetime.Token);
            connectionLabel.Text = $"Connected ({health.Version})";
            adapterLabel.Text = $"Adapter: {health.Adapter}";
            ProtectedSettings.Save(client.BaseUrl, client.IsAuthenticated ? ProtectedSettings.Load().Token : null);
            UpdateAuthControls(client.IsAuthenticated);
            SetStatus(client.IsAuthenticated ? "Connected; loading tasks." : "Connected; enter the pairing code.");
            if (client.IsAuthenticated)
            {
                await LoadTasksAsync();
            }
        }
        catch (Exception error)
        {
            ShowError(error);
        }
        finally
        {
            SetBusy(false);
        }
    }

    private async Task PairAsync()
    {
        try
        {
            SetBusy(true);
            var result = await client.PairAsync(pairingCodeTextBox.Text, lifetime.Token);
            ProtectedSettings.Save(client.BaseUrl, result.Token);
            UpdateAuthControls(true);
            SetStatus($"Paired as {result.DeviceId}; loading tasks.");
            await LoadTasksAsync();
        }
        catch (Exception error)
        {
            ShowError(error);
        }
        finally
        {
            SetBusy(false);
        }
    }

    private async Task LoadTasksAsync()
    {
        try
        {
            SetBusy(true);
            tasks = await client.ListTasksAsync(lifetime.Token);
            taskComboBox.Items.Clear();
            foreach (var task in tasks)
            {
                taskComboBox.Items.Add(new TaskListItem(task));
            }
            if (taskComboBox.Items.Count > 0)
            {
                taskComboBox.SelectedIndex = 0;
            }
            else
            {
                taskStatusLabel.Text = "No tasks";
                CancelEventStream();
            }
        }
        catch (Exception error)
        {
            ShowError(error);
        }
        finally
        {
            SetBusy(false);
        }
    }

    private async Task SelectTaskAsync()
    {
        if (taskComboBox.SelectedItem is not TaskListItem item)
        {
            return;
        }

        try
        {
            CancelEventStream();
            var details = await client.GetTaskAsync(item.Task.Id, lifetime.Token);
            eventLog.Clear();
            threadIdTextBox.Clear();
            taskStatusLabel.Text = details.Task.Status;
            foreach (var bridgeEvent in details.Events)
            {
                AppendEvent(bridgeEvent);
            }

            var after = details.Events.Count == 0 ? 0 : details.Events.Max(value => value.Sequence);
            streamCancellation = CancellationTokenSource.CreateLinkedTokenSource(lifetime.Token);
            var cancellationToken = streamCancellation.Token;
            SetStatus($"Watching {item.Task.Id} from event {after}.");
            _ = Task.Run(() => client.StreamEventsAsync(item.Task.Id, after, AppendEvent, cancellationToken), cancellationToken)
                .ContinueWith(task =>
                {
                    if (task.IsFaulted && task.Exception is not null)
                    {
                        BeginInvoke(() => ShowError(task.Exception.GetBaseException()));
                    }
                }, CancellationToken.None, TaskContinuationOptions.OnlyOnFaulted, TaskScheduler.Default);
        }
        catch (Exception error)
        {
            ShowError(error);
        }
    }

    private async Task SendMessageAsync()
    {
        if (GetSelectedTaskId() is not { } taskId || string.IsNullOrWhiteSpace(replyTextBox.Text))
        {
            return;
        }

        try
        {
            SetBusy(true);
            var message = replyTextBox.Text.Trim();
            await client.SendMessageAsync(taskId, message, lifetime.Token);
            replyTextBox.Clear();
            SetStatus("Message sent.");
        }
        catch (Exception error)
        {
            ShowError(error);
        }
        finally
        {
            SetBusy(false);
        }
    }

    private async Task SendCommandAsync(string command)
    {
        if (GetSelectedTaskId() is not { } taskId)
        {
            return;
        }

        try
        {
            SetBusy(true);
            await client.SendCommandAsync(taskId, command, lifetime.Token);
            SetStatus($"{command} sent.");
        }
        catch (Exception error)
        {
            ShowError(error);
        }
        finally
        {
            SetBusy(false);
        }
    }

    private void AppendEvent(BridgeEvent bridgeEvent)
    {
        if (InvokeRequired)
        {
            BeginInvoke(() => AppendEvent(bridgeEvent));
            return;
        }

        if (SseParser.TryGetThreadId(bridgeEvent, out var threadId))
        {
            threadIdTextBox.Text = threadId;
        }

        if (bridgeEvent.Type.StartsWith("codex_", StringComparison.OrdinalIgnoreCase) ||
            bridgeEvent.Type.StartsWith("turn_", StringComparison.OrdinalIgnoreCase) ||
            bridgeEvent.Type.StartsWith("item.", StringComparison.OrdinalIgnoreCase))
        {
            adapterLabel.Text = "Adapter: codex";
        }
        else if (SseParser.CompactPayload(bridgeEvent.Payload).Contains("fake task", StringComparison.OrdinalIgnoreCase))
        {
            adapterLabel.Text = "Adapter: fake";
        }

        taskStatusLabel.Text = bridgeEvent.Type;
        var timestamp = DateTimeOffset.FromUnixTimeMilliseconds(bridgeEvent.CreatedAt).ToLocalTime().ToString("HH:mm:ss");
        eventLog.AppendText($"[{timestamp}] #{bridgeEvent.Sequence} {bridgeEvent.Type} {SseParser.CompactPayload(bridgeEvent.Payload)}{Environment.NewLine}");
        eventLog.SelectionStart = eventLog.TextLength;
        eventLog.ScrollToCaret();
    }

    private void CopyThreadId()
    {
        if (!string.IsNullOrWhiteSpace(threadIdTextBox.Text))
        {
            Clipboard.SetText(threadIdTextBox.Text);
            SetStatus("Thread ID copied.");
        }
    }

    private string? GetSelectedTaskId() => (taskComboBox.SelectedItem as TaskListItem)?.Task.Id;

    private void UpdateAuthControls(bool authenticated)
    {
        pairButton.Enabled = !authenticated;
        pairingCodeTextBox.Enabled = !authenticated;
        refreshTasksButton.Enabled = authenticated;
        taskComboBox.Enabled = authenticated;
        copyThreadButton.Enabled = authenticated;
        sendButton.Enabled = authenticated;
        continueButton.Enabled = authenticated;
        statusButton.Enabled = authenticated;
        stopButton.Enabled = authenticated;
        approveButton.Enabled = authenticated;
    }

    private void SetBusy(bool busy)
    {
        connectButton.Enabled = !busy;
        if (busy)
        {
            Cursor = Cursors.WaitCursor;
        }
        else
        {
            Cursor = Cursors.Default;
        }
    }

    private void CancelEventStream()
    {
        streamCancellation?.Cancel();
        streamCancellation?.Dispose();
        streamCancellation = null;
    }

    private void SetStatus(string message) => connectionLabel.Text = message;

    private void ShowError(Exception error)
    {
        if (InvokeRequired)
        {
            BeginInvoke(() => ShowError(error));
            return;
        }

        if (error is BridgeRequestException bridgeError && bridgeError.StatusCode == 401)
        {
            client.ClearToken();
            ProtectedSettings.Save(client.BaseUrl, null);
            UpdateAuthControls(false);
            SetStatus("Pairing expired; enter a fresh code.");
            return;
        }

        SetStatus(error.Message);
        eventLog.AppendText($"[error] {error.Message}{Environment.NewLine}");
    }

    private sealed class TaskListItem
    {
        public TaskListItem(BridgeTask task) => Task = task;
        public BridgeTask Task { get; }
        public override string ToString() => $"{Task.Status} | {Task.Id}";
    }
}
