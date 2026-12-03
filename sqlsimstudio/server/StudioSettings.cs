using System.Text;
using System.Text.Json;

namespace SqlsimStudio;

// Per-user app preferences that must outlive one Studio session. Studio listens
// on a new loopback port at every launch and browsers scope local storage to
// the port, so the browser alone forgets them on restart.
internal sealed class StudioSettingsStore
{
    public const string DirectoryVariable = "SQLSIMSTUDIO_SETTINGS_DIR";

    public static readonly IReadOnlySet<string> Themes = new HashSet<string>(StringComparer.Ordinal)
    {
        "system", "light", "dark", "blue", "red-blue", "royal-blue", "green", "green-black", "green-gold"
    };

    private readonly string directory;
    private readonly string path;
    private readonly Lock gate = new();
    private static readonly JsonSerializerOptions JsonOptions = new(JsonSerializerDefaults.Web);
    private const int RecentConnectionLimit = 50;

    public StudioSettingsStore(string directory)
    {
        this.directory = directory;
        path = Path.Combine(directory, "settings.json");
    }

    // Tests set SQLSIMSTUDIO_SETTINGS_DIR so they never overwrite the user's
    // real preferences.
    public static string DefaultDirectory()
    {
        var overrideDirectory = Environment.GetEnvironmentVariable(DirectoryVariable);
        if (!string.IsNullOrWhiteSpace(overrideDirectory))
        {
            return Path.GetFullPath(overrideDirectory);
        }

        return Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData, Environment.SpecialFolderOption.Create),
            "sqlsimstudio");
    }

    // A missing, unreadable, or hand-edited file yields no saved theme rather
    // than an error: a preference must never stop Studio from starting.
    public string? ReadTheme()
    {
        lock (gate)
        {
            return ReadPreferences().Theme;
        }
    }

    public IReadOnlyList<RecentConnection> ReadRecentConnections()
    {
        lock (gate) return ReadPreferences().RecentConnections;
    }

    private AppPreferences ReadPreferences()
    {
        try
        {
            if (!File.Exists(path)) return new(null, []);
            using var document = JsonDocument.Parse(File.ReadAllText(path));
            if (document.RootElement.ValueKind != JsonValueKind.Object) return new(null, []);
            string? savedTheme = null;
            if (document.RootElement.TryGetProperty("theme", out var theme) &&
                theme.ValueKind == JsonValueKind.String && Themes.Contains(theme.GetString()!))
                savedTheme = theme.GetString();
            var recent = new List<RecentConnection>();
            if (document.RootElement.TryGetProperty("recentConnections", out var entries) &&
                entries.ValueKind == JsonValueKind.Array)
            {
                foreach (var entry in entries.EnumerateArray())
                {
                    if (entry.ValueKind != JsonValueKind.Object ||
                        !entry.TryGetProperty("server", out var server) || server.ValueKind != JsonValueKind.String ||
                        !entry.TryGetProperty("database", out var database) || database.ValueKind != JsonValueKind.String)
                        continue;
                    var target = new RecentConnection(server.GetString()!.Trim(), database.GetString()!.Trim());
                    if (!ValidTarget(target) || recent.Any(item => SameTarget(item, target))) continue;
                    recent.Add(target);
                    if (recent.Count == RecentConnectionLimit) break;
                }
            }
            return new(savedTheme, recent);
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException)
        {
            Console.Error.WriteLine("Warning: Studio could not read its preferences; using unsaved defaults.");
            return new(null, []);
        }
    }

    private static bool ValidTarget(RecentConnection target) =>
        target.Server.Length is > 0 and <= 253 && target.Database.Length is > 0 and <= 128 &&
        target.Server.IndexOfAny([';', '{', '}']) < 0 && target.Database.IndexOfAny([';', '{', '}']) < 0;

    private static bool SameTarget(RecentConnection a, RecentConnection b) =>
        string.Equals(a.Server, b.Server, StringComparison.OrdinalIgnoreCase) &&
        string.Equals(a.Database, b.Database, StringComparison.Ordinal);

    public bool RememberConnection(string server, string database)
    {
        var target = new RecentConnection(server.Trim(), database.Trim());
        if (!ValidTarget(target)) throw new ArgumentException("Invalid recent connection target.");
        lock (gate)
        {
            var preferences = ReadPreferences();
            var recent = new[] { target }.Concat(preferences.RecentConnections.Where(item => !SameTarget(item, target)))
                .Take(RecentConnectionLimit).ToArray();
            return WritePreferences(preferences with { RecentConnections = recent });
        }
    }

    public bool ClearRecentConnections()
    {
        lock (gate) return WritePreferences(ReadPreferences() with { RecentConnections = [] });
    }

    public bool WriteTheme(string theme)
    {
        if (!Themes.Contains(theme))
        {
            throw new ArgumentOutOfRangeException(nameof(theme), theme, "Unknown theme.");
        }

        lock (gate)
        {
            return WritePreferences(ReadPreferences() with { Theme = theme });
        }
    }

    private bool WritePreferences(AppPreferences preferences)
    {
        var temporaryPath = $"{path}.tmp";
        try
        {
            Directory.CreateDirectory(directory);
            File.WriteAllText(temporaryPath, JsonSerializer.Serialize(preferences, JsonOptions), new UTF8Encoding(false));
            if (!OperatingSystem.IsWindows())
            {
                File.SetUnixFileMode(temporaryPath, UnixFileMode.UserRead | UnixFileMode.UserWrite);
            }
            File.Move(temporaryPath, path, overwrite: true);
            return true;
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException)
        {
            try
            {
                File.Delete(temporaryPath);
            }
            catch (Exception cleanupError) when (cleanupError is IOException or UnauthorizedAccessException)
            {
            }
            return false;
        }
    }

    private sealed record AppPreferences(string? Theme, IReadOnlyList<RecentConnection> RecentConnections);
}

internal sealed record AppSettingsRequest(string? Theme);
internal sealed record RecentConnection(string Server, string Database);
