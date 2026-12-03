using System.Xml;
using System.Xml.Linq;

namespace SqlsimStudio;

internal sealed class StudioLiveComparison(StudioRunManager singleRun, StudioSettingsStore settings)
{
    private readonly object sync = new();
    private readonly StudioRunManager a = new(settings);
    private readonly StudioRunManager b = new(settings);
    private string? id;
    private string? targetA;
    private string? targetB;
    private string? mode;
    private string statisticsSource = "none";

    private static bool IsActive(RunSnapshot run) => run.State is "starting" or "running" or "stopping";

    public LiveComparisonSnapshot GetSnapshot()
    {
        lock (sync)
        {
            var left = a.GetSnapshot();
            var right = b.GetSnapshot();
            return new(id, IsActive(left) || IsActive(right), targetA, targetB, left, right, mode, statisticsSource);
        }
    }

    public StartRunResult StartSingle(QueryRunRequest request)
    {
        lock (sync)
        {
            return GetSnapshot().Active
                ? StartRunResult.Failed("A Live A/B comparison is already running. Stop both sources first.")
                : singleRun.Start(request);
        }
    }

    public StartRunResult Start(LiveComparisonRequest request)
    {
        if (request.A is null || request.B is null)
            return StartRunResult.Failed("Both Source A and Source B connections are required.");

        var left = BuildRequest(request, request.A);
        var right = BuildRequest(request, request.B);
        foreach (var (label, run) in new[] { ("A", left), ("B", right) })
        {
            if (StudioRunManager.Validate(run) is { } error)
                return StartRunResult.Failed($"Source {label}: {error}");
        }

        if (request.Mode == "replay")
        {
            try
            {
                left = left with { InputContent = RetargetReplayDatabase(left.InputContent!, left.Database!) };
                right = right with { InputContent = RetargetReplayDatabase(right.InputContent!, right.Database!) };
            }
            catch (XmlException)
            {
                return StartRunResult.Failed("Replay routing metadata or a target database name contains invalid XML.");
            }
            catch (ArgumentException error)
            {
                return StartRunResult.Failed(error.Message);
            }
            foreach (var (label, run) in new[] { ("A", left), ("B", right) })
            {
                if (StudioRunManager.Validate(run) is { } error)
                    return StartRunResult.Failed($"Source {label}: {error}");
            }
        }

        lock (sync)
        {
            if (GetSnapshot().Active || IsActive(singleRun.GetSnapshot()))
                return StartRunResult.Failed("A workload is already running. Stop it before starting Live A/B.");
            if (RuntimeLocator.Find(request.Engine) is null)
                return StartRunResult.Failed($"{request.Engine} is not installed where Studio can find it.");

            var startedA = a.Start(left);
            if (!startedA.Success) return StartRunResult.Failed($"Source A: {startedA.Error}");

            id = Guid.NewGuid().ToString("N");
            targetA = $"{request.A.Server} / {request.A.Database}";
            targetB = $"{request.B.Server} / {request.B.Database}";
            mode = request.Mode;
            statisticsSource = request.StatisticsSource;
            var startedB = b.Start(right);
            if (!startedB.Success)
            {
                a.Stop();
                return StartRunResult.Failed($"Source B: {startedB.Error} Source A was asked to stop.");
            }
            return StartRunResult.Started(id);
        }
    }

    private static QueryRunRequest BuildRequest(LiveComparisonRequest shared, LiveComparisonTarget target) => new(
        shared.Engine, shared.Mode, target.Server, target.Database, target.Authentication,
        target.Username, target.Secret, shared.Query, shared.InputFileName, shared.InputContent,
        shared.ReplayMode, shared.WorkloadGroups,
        shared.Threads, shared.Iterations, true, target.TrustServerCertificate, shared.StopOnError, "live", shared.StatisticsSource,
        LoginTimeoutSeconds: target.LoginTimeoutSeconds ?? shared.LoginTimeoutSeconds, Encryption: target.Encryption,
        QueryTimeoutSeconds: shared.QueryTimeoutSeconds, MaxRuntimeSeconds: shared.MaxRuntimeSeconds,
        PreparedStatements: shared.PreparedStatements, Reconnect: shared.Reconnect,
        ConnectionPooling: shared.ConnectionPooling, ApplicationName: target.ApplicationName ?? shared.ApplicationName,
        RetryCount: target.RetryCount ?? shared.RetryCount, CertificateHostname: target.CertificateHostname ?? shared.CertificateHostname,
        ReadOnlyIntent: target.ReadOnlyIntent ?? shared.ReadOnlyIntent,
        MultiSubnetFailover: target.MultiSubnetFailover ?? shared.MultiSubnetFailover);

    private static string RetargetReplayDatabase(string content, string database)
    {
        XmlConvert.VerifyXmlChars(database);
        using var text = new StringReader(content);
        using var reader = XmlReader.Create(text, new XmlReaderSettings
        {
            DtdProcessing = DtdProcessing.Prohibit,
            XmlResolver = null,
            MaxCharactersInDocument = 100_000_000
        });
        var document = XDocument.Load(reader, LoadOptions.PreserveWhitespace);
        var values = document.Descendants()
            .Where(element => element.Name.LocalName == "action" &&
                (string?)element.Attribute("name") == "database_name")
            .SelectMany(action => action.Elements().Where(element => element.Name.LocalName == "value"))
            .ToArray();
        if (values.Select(value => value.Value.Trim()).Where(value => value.Length > 0)
            .Distinct(StringComparer.Ordinal).Take(2).Count() > 1)
            throw new ArgumentException("Live A/B supports one captured database per replay file.");

        // Match Configure's routing: change capture metadata, never captured SQL text.
        foreach (var value in values) value.Value = database;
        document.Root!.Attribute("target_database")?.Remove();
        return document.ToString(SaveOptions.DisableFormatting);
    }

    public bool Stop(string? side = null)
    {
        lock (sync)
        {
            var stoppedA = side is null or "a" && a.Stop();
            var stoppedB = side is null or "b" && b.Stop();
            return stoppedA || stoppedB;
        }
    }

    public void Cleanup()
    {
        lock (sync)
        {
            a.Cleanup();
            b.Cleanup();
        }
    }
}

internal sealed record LiveComparisonRequest(
    string Engine, string? Query, int Threads, int Iterations,
    LiveComparisonTarget? A, LiveComparisonTarget? B,
    int? QueryTimeoutSeconds = 30, int? MaxRuntimeSeconds = null,
    string Mode = "query", string? InputFileName = null, string? InputContent = null,
    string? ReplayMode = null, IReadOnlyList<WorkloadGroupRequest>? WorkloadGroups = null,
    string StatisticsSource = "none", bool PreparedStatements = false, bool Reconnect = false,
    bool ConnectionPooling = false, bool StopOnError = true, int? LoginTimeoutSeconds = 15,
    int? RetryCount = 0, string? ApplicationName = null, string? CertificateHostname = null,
    bool ReadOnlyIntent = false, bool MultiSubnetFailover = false);

internal sealed record LiveComparisonTarget(
    string Server, string Database, string Authentication,
    string? Username = null, string? Secret = null,
    bool TrustServerCertificate = false, string Encryption = "mandatory",
    int? LoginTimeoutSeconds = null, int? RetryCount = null, string? ApplicationName = null,
    string? CertificateHostname = null, bool? ReadOnlyIntent = null, bool? MultiSubnetFailover = null);

internal sealed record LiveComparisonSnapshot(
    string? Id, bool Active, string? TargetA, string? TargetB, RunSnapshot A, RunSnapshot B, string? Mode,
    string StatisticsSource);
