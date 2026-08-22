using System.Text.Json;

namespace CodexBridgeHost;

public sealed class HostSettingsStore
{
    private readonly string path;

    public HostSettingsStore(string? settingsPath = null)
    {
        path = settingsPath ?? Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
            "OpenXG2",
            "CodexBridgeHost",
            "settings.json");
    }

    public HostSettings Load()
    {
        try
        {
            if (!File.Exists(path))
            {
                return HostSettings.Defaults;
            }

            var settings = JsonSerializer.Deserialize<HostSettings>(File.ReadAllText(path));
            return settings is null ? HostSettings.Defaults : Normalize(settings);
        }
        catch (JsonException)
        {
            return HostSettings.Defaults;
        }
        catch (IOException)
        {
            return HostSettings.Defaults;
        }
    }

    public void Save(HostSettings settings)
    {
        var directory = Path.GetDirectoryName(path);
        if (!string.IsNullOrWhiteSpace(directory))
        {
            Directory.CreateDirectory(directory);
        }

        var temporary = path + ".tmp";
        File.WriteAllText(temporary, JsonSerializer.Serialize(Normalize(settings), new JsonSerializerOptions { WriteIndented = true }));
        File.Move(temporary, path, overwrite: true);
    }

    private static HostSettings Normalize(HostSettings settings)
    {
        var workspace = settings.CodexWorkspace.Trim();
        if (!Directory.Exists(workspace) && Directory.Exists(HostSettings.DefaultCodexWorkspace))
        {
            workspace = HostSettings.DefaultCodexWorkspace;
        }

        return settings with
        {
            BridgeDirectory = settings.BridgeDirectory.Trim(),
            Adapter = settings.Adapter.Trim().ToLowerInvariant(),
            CodexWorkspace = workspace,
            MonitorPath = settings.MonitorPath.Trim()
        };
    }
}
