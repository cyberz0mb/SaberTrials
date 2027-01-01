using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Security.Cryptography;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;

internal static class Update {
    internal const string AssetName = "SaberTrials-Windows-Update.exe";
    internal const string Repository = "cyberz0mb/SaberTrials";
    const string Title = "Saber Trials";
    static readonly JavaScriptSerializer Json = new JavaScriptSerializer();
    static readonly Regex Tag = new Regex(@"^(?:v|(?:v?beta-))?(\d+\.\d+(?:\.\d+){0,2})$", RegexOptions.IgnoreCase);
    static readonly HttpClient Http = new HttpClient(new HttpClientHandler { AllowAutoRedirect = false }) {
        Timeout = TimeSpan.FromMinutes(15)
    };

    public sealed class Asset {
        public string name { get; set; }
        public string label { get; set; }
        public string digest { get; set; }
        public string state { get; set; }
        public string browser_download_url { get; set; }
        public long size { get; set; }
    }
    public sealed class Release {
        public string tag_name { get; set; }
        public string body { get; set; }
        public bool draft { get; set; }
        public Asset[] assets { get; set; }
    }
    // A message written for the player. Anything else is described in general terms.
    sealed class Problem : IOException { public Problem(string text) : base(text) { } }
    public sealed class Receipt { public string version, notes; }

    internal static Version Installed(string game) {
        var engine = Path.Combine(game, @"SaberTrials\client\SaberTrials.x86_64.exe");
        var info = new FileInfo(engine);
        if (!info.Exists || info.Length > 64L * 1024 * 1024) return null;
        var match = Regex.Match(Encoding.ASCII.GetString(File.ReadAllBytes(engine)),
                                @"Saber Trials Windows beta-(\d+\.\d+(?:\.\d+){0,2})\n");
        Version version;
        return match.Success && Version.TryParse(match.Groups[1].Value, out version) ? version : null;
    }

    internal static Release Choose(IEnumerable<Release> releases, Version current) {
        Release best = null;
        var highest = current;
        foreach (var release in releases) {
            if (release == null || release.draft || release.assets == null) continue;
            var match = Tag.Match(release.tag_name ?? "");
            Version version;
            if (!match.Success || !Version.TryParse(match.Groups[1].Value, out version) || version <= highest) continue;
            var expected = "https://github.com/" + Repository + "/releases/download/" + release.tag_name + "/" + AssetName;
            var asset = release.assets.FirstOrDefault(a => a != null && a.name == AssetName);
            if (asset == null || asset.state != "uploaded" || asset.browser_download_url != expected ||
                asset.size <= 0 || asset.size >= (2L << 30) ||
                !Regex.IsMatch(asset.digest ?? "", @"\Asha256:[0-9a-fA-F]{64}\z")) continue;
            const string prefix = "Windows update from ";
            if (!(asset.label ?? "").StartsWith(prefix, StringComparison.Ordinal) ||
                !asset.label.Substring(prefix.Length).Split(',').Any(s => s.Trim() == current.ToString())) continue;
            best = release;
            highest = version;
        }
        return best;
    }

    static string Hash(byte[] data) { return BitConverter.ToString(data).Replace("-", "").ToLowerInvariant(); }

    // The menu draws plain text. Keep the readable part of the Markdown release body.
    internal static string ReleaseNotes(string body, string version) {
        body = body ?? "";
        var section = Regex.Match(body, @"(?im)^#{1,2}[ \t]+(?:what['’]s new|changes|release notes|changelog)\b[^\r\n]*\r?\n");
        if (section.Success) {
            var content = body.Substring(section.Index + section.Length);
            var next = Regex.Match(content, @"(?m)^#{1,2}[ \t]+");
            var notes = (next.Success ? content.Substring(0, next.Index) : content).Trim();
            if (notes.Length != 0) body = notes;
        }
        body = Regex.Replace(body, @"!?\[([^\]]*)\]\([^)]*\)", "$1");
        body = Regex.Replace(body, @"(?m)^[ \t]*#{1,6}[ \t]*|[`*_]{2,}|`", "");
        body = Regex.Replace(body, @"(?m)^[ \t]*[-*•][ \t]+", "- ");
        body = body.Replace('’', '\'').Replace('‘', '\'').Replace('“', '"').Replace('”', '"').Replace('–', '-').Replace('—', '-');
        var text = new StringBuilder();
        foreach (var line in body.Split('\n')) {
            // Color codes start with ^. Letters outside ASCII lose their accents.
            var plain = new string(line.Normalize(NormalizationForm.FormD).Where(c => c >= 32 && c < 127 && c != '^').ToArray()).Trim();
            if (plain.Length == 0) continue;
            if (text.Length + plain.Length > 2400) break;
            text.Append(text.Length == 0 ? "" : "\n").Append(plain);
        }
        return text.Length == 0 ? "- Saber Trials " + version + " is ready to install." : text.ToString();
    }

    static async Task Download(Asset asset, FileStream file, Action<long> progress, CancellationToken cancel) {
        var uri = new Uri(asset.browser_download_url);
        for (int redirects = 0; redirects <= 4; redirects++) {
            using (var response = await Http.GetAsync(uri, HttpCompletionOption.ResponseHeadersRead, cancel).ConfigureAwait(false)) {
                if ((int)response.StatusCode >= 300 && (int)response.StatusCode < 400 && response.Headers.Location != null) {
                    uri = new Uri(uri, response.Headers.Location);
                    if (uri.Scheme != "https" || (uri.Host != "github.com" && !uri.Host.EndsWith(".githubusercontent.com", StringComparison.OrdinalIgnoreCase)))
                        throw new Problem("Unexpected download location.");
                    continue;
                }
                response.EnsureSuccessStatusCode();
                // Closing the response is what ends a read that is waiting on a dead connection.
                using (var stalled = new CancellationTokenSource(TimeSpan.FromSeconds(30)))
                using (stalled.Token.Register(response.Dispose))
                using (cancel.Register(response.Dispose))
                using (var input = await response.Content.ReadAsStreamAsync().ConfigureAwait(false))
                using (var sha = SHA256.Create()) {
                    var buffer = new byte[131072];
                    long count = 0;
                    int n;
                    var beat = Stopwatch.StartNew();
                    while ((n = await input.ReadAsync(buffer, 0, buffer.Length, cancel).ConfigureAwait(false)) > 0) {
                        stalled.CancelAfter(TimeSpan.FromSeconds(30));
                        count += n;
                        if (count > asset.size) throw new Problem("The update could not be verified. Please try again.");
                        sha.TransformBlock(buffer, 0, n, buffer, 0);
                        await file.WriteAsync(buffer, 0, n, cancel).ConfigureAwait(false);
                        if (beat.ElapsedMilliseconds >= 100 || count == asset.size) { beat.Restart(); progress(count); }
                    }
                    sha.TransformFinalBlock(buffer, 0, 0);
                    if (count != asset.size || !String.Equals("sha256:" + Hash(sha.Hash), asset.digest, StringComparison.OrdinalIgnoreCase))
                        throw new Problem("The update could not be verified. Please try again.");
                    file.Flush(true);
                    return;
                }
            }
        }
        throw new Problem("Too many download redirects.");
    }

    static bool CanWrite(string folder) {
        try {
            using (new FileStream(Path.Combine(folder, Path.GetRandomFileName()), FileMode.CreateNew,
                       FileAccess.Write, FileShare.None, 1, FileOptions.DeleteOnClose)) { }
            return true;
        } catch (UnauthorizedAccessException) { return false; }
    }

    static bool Verified(string file, Asset asset) {
        var info = new FileInfo(file);
        if (!info.Exists || info.Length != asset.size) return false;
        using (var data = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.Read))
        using (var sha = SHA256.Create())
            return String.Equals("sha256:" + Hash(sha.ComputeHash(data)), asset.digest, StringComparison.OrdinalIgnoreCase);
    }

    static Release[] Feed(string state, Version current) {
        // Leaving a match reloads the menu. Reuse a recent answer instead of asking GitHub each time.
        var cache = Path.Combine(state, "releases.json");
        var age = DateTime.UtcNow - File.GetLastWriteTimeUtc(cache);
        if (age > TimeSpan.Zero && age < TimeSpan.FromMinutes(10))
            try { return Json.Deserialize<Release[]>(File.ReadAllText(cache)); } catch (Exception) { }
        ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12;
        Http.DefaultRequestHeaders.UserAgent.ParseAdd("SaberTrials-Launcher/" + current);
        using (var limit = new CancellationTokenSource(TimeSpan.FromSeconds(12)))
        using (var data = Http.GetAsync("https://api.github.com/repos/" + Repository + "/releases?per_page=100", limit.Token).GetAwaiter().GetResult()) {
            data.EnsureSuccessStatusCode();
            var text = data.Content.ReadAsStringAsync().GetAwaiter().GetResult();
            var releases = Json.Deserialize<Release[]>(text);
            File.WriteAllText(cache, text);
            return releases;
        }
    }

    // One message per line. Fields are separated by tabs, and lines inside a field by \x1f.
    static readonly object Output = new object();
    static void Tell(params string[] fields) {
        var line = String.Join("\t", fields.Select(f => f.Replace("\t", " ").Replace("\r", "").Replace('\n', '\x1f')));
        lock (Output) {
            // The game has closed its end once it is restarting.
            try { Console.Out.Write(line + "\n"); Console.Out.Flush(); } catch (IOException) { } catch (ObjectDisposedException) { }
        }
    }

    [StructLayout(LayoutKind.Sequential)] struct BasicInformation { public IntPtr a, b, c, d, id, parent; }
    [DllImport("ntdll.dll")] static extern int NtQueryInformationProcess(IntPtr process, int kind, ref BasicInformation info, int size, out int used);

    // The launcher waits for the game, so its file is in use until both have closed.
    static int LauncherOf(Process game, string launcher) {
        try {
            var info = new BasicInformation();
            int used;
            if (NtQueryInformationProcess(game.Handle, 0, ref info, Marshal.SizeOf(info), out used) != 0) return 0;
            using (var parent = Process.GetProcessById(info.parent.ToInt32()))
                return String.Equals(parent.MainModule.FileName, launcher, StringComparison.OrdinalIgnoreCase) ? parent.Id : 0;
        } catch (Exception) { return 0; }
    }

    static volatile bool installing;   // the game has been asked to close

    static void Install(string game, string state, string file, Asset asset, Process player, CancellationToken cancel) {
        var ready = Path.Combine(state, "installer-ready");
        File.Delete(ready);
        cancel.ThrowIfCancellationRequested();
        var launcher = Path.Combine(game, UpdateFiles.Launcher);
        var mode = CanWrite(game) && CanWrite(Path.Combine(game, "SaberTrials")) && CanWrite(Path.Combine(game, @"SaberTrials\client"))
            ? "/CURRENTUSER" : "/ALLUSERS";
        if (mode == "/ALLUSERS") Tell("permission");
        Process installer;
        // Hold the checked file open so that nothing can change it before Windows starts it.
        using (new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.Read)) {
            if (!Verified(file, asset)) throw new Problem("The update could not be verified. Please try again.");
            installer = Process.Start(new ProcessStartInfo(file, "/SILENT /SP- /NORESTART " + mode + " /DIR=\"" + game +
                "\" /STRELAUNCH=1 /STWAITPID=" + player.Id.ToString(CultureInfo.InvariantCulture) +
                " /STWAITLAUNCHER=" + LauncherOf(player, launcher).ToString(CultureInfo.InvariantCulture) +
                " /STREADY=\"" + ready + "\"") { UseShellExecute = true });
        }
        if (installer == null) throw new Problem("Windows did not start the installer.");
        using (installer) {
            while (!File.Exists(ready)) {
                if (installer.WaitForExit(100)) throw new Problem("Windows did not allow the update to install.");
                if (cancel.IsCancellationRequested) {
                    try { installer.Kill(); } catch (Exception) { }
                    throw new OperationCanceledException();
                }
            }
            installing = true;
            Tell("quit");
            installer.WaitForExit();
            // The installer reopens the game when it succeeds. Otherwise reopen the version that is still here.
            if (installer.ExitCode != 0 && player.WaitForExit(0)) {
                UpdateFiles.Recover(game);
                Process.Start(new ProcessStartInfo(launcher) { WorkingDirectory = game, UseShellExecute = true });
            }
        }
    }

    static void Menu(string game, string state, Process player) {
        var current = Installed(game);
        if (current == null) return;
        Mutex setup;
        if (Mutex.TryOpenExisting("SaberTrialsWindowsUpdateSetup", out setup)) setup.Close();
        else UpdateFiles.Clean(game);
        var record = Path.Combine(state, "pending.json");
        var file = Path.Combine(state, AssetName);
        if (File.Exists(record)) {
            Receipt receipt = null;
            Version target = null;
            try { receipt = Json.Deserialize<Receipt>(File.ReadAllText(record)); } catch (Exception) { }
            File.Delete(record);
            if (receipt != null && Version.TryParse(receipt.version ?? "", out target)) {
                if (target == current) {
                    try { File.Delete(file); } catch (IOException) { }
                    Tell("installed", receipt.version, ReleaseNotes(receipt.notes, receipt.version));
                } else if (target > current) Tell("failed", receipt.version, current.ToString());
            }
        }
        var release = Choose(Feed(state, current), current);
        if (release == null) { Tell("none"); return; }
        var version = Tag.Match(release.tag_name).Groups[1].Value;
        var asset = release.assets.First(a => a != null && a.name == AssetName);
        var notes = ReleaseNotes(release.body, version);
        Tell("available", version, current.ToString(), asset.size.ToString(CultureInfo.InvariantCulture), notes);

        CancellationTokenSource stop = null;
        Task work = null;
        string line;
        while ((line = Console.In.ReadLine()) != null) {
            if (line == "cancel" && stop != null) stop.Cancel();
            if (line != "update" || (work != null && !work.IsCompleted)) continue;
            stop = new CancellationTokenSource();
            var token = stop.Token;
            work = Task.Run(async () => {
                try {
                    if (!Verified(file, asset)) {
                        using (var output = new FileStream(file, FileMode.Create, FileAccess.ReadWrite, FileShare.Read))
                            await Download(asset, output, n => Tell("progress", n.ToString(CultureInfo.InvariantCulture)), token).ConfigureAwait(false);
                    }
                    Tell("checked");
                    var next = record + ".new";
                    File.WriteAllText(next, Json.Serialize(new Receipt { version = version, notes = notes }));
                    if (File.Exists(record)) File.Replace(next, record, null); else File.Move(next, record);
                    try { Install(game, state, file, asset, player, token); }
                    catch (Exception) { if (!player.HasExited) File.Delete(record); throw; }
                } catch (OperationCanceledException) { Tell("cancelled"); }
                catch (Exception e) {
                    if (token.IsCancellationRequested) Tell("cancelled");
                    else if ((e.HResult & 0xffff) == 112 || (e.HResult & 0xffff) == 39) Tell("error", "There is not enough free disk space for this update.");
                    else Tell("error", e is Problem ? e.Message : "The download stopped. Check your connection and try again.");
                }
            });
        }
        // The menu closed. Only an install that has already begun carries on.
        if (work != null) {
            if (!installing) stop.Cancel();
            work.Wait();
        }
    }

    static int Elevated(string arguments) {
        using (var process = Process.Start(new ProcessStartInfo(Application.ExecutablePath, arguments) { UseShellExecute = true, Verb = "runas" })) {
            process.WaitForExit();
            return process.ExitCode;
        }
    }

    // Undoes an update that a crash or power cut interrupted. Runs before the game starts.
    static int Repair(string game, bool elevated) {
        try {
            UpdateFiles.Recover(game);
            return 0;
        } catch (UnauthorizedAccessException) {
            if (elevated) return 1;
            try { if (Elevated("/recover") == 0) return 0; } catch (Exception) { }
        } catch (Exception) { if (elevated) return 1; }
        MessageBox.Show("The last update was interrupted and the previous version could not be put back.\n\n" +
            "Download SaberTrials-Windows-Fix.zip from github.com/" + Repository + "/releases and extract it into GameData.",
            Title, MessageBoxButtons.OK, MessageBoxIcon.Warning);
        return 0;
    }

    [STAThread]
    internal static int Main(string[] args) {
        int id = 0;
        var command = args.Length == 0 ? "" : args[0];
        if (command == "/apply") {
            // Started by the installer from the staged update: GameData\SaberTrials\.update\new\SaberTrials\client.
            try {
                var folder = new DirectoryInfo(AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\'));
                var target = folder.Parent.Parent.Parent.Parent.Parent.FullName;
                if (args.Length != 1 || !File.Exists(Path.Combine(target, @"base\assets0.pk3"))) return 1;
                UpdateFiles.Apply(target);
                return 0;
            } catch (Exception) { return 1; }
        }
        if (args.Length == 2 && command == "/menu") int.TryParse(args[1], out id);
        else if (args.Length == 1 && command != "/recover") int.TryParse(command, out id);
        if (id <= 0 && command != "/recover") return 0;
        var game = Directory.GetParent(AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\')).Parent.FullName;
        if (command == "/recover") return Repair(game, true);
        var scope = Hash(SHA256.Create().ComputeHash(Encoding.UTF8.GetBytes(game.ToUpperInvariant()))).Substring(0,24);
        using (var mutex = new Mutex(false, @"Local\SaberTrialsUpdate-" + scope)) {
            // The updater that installed a new version may still be closing when that version opens.
            bool owner;
            try { owner = mutex.WaitOne(TimeSpan.FromSeconds(10)); } catch (AbandonedMutexException) { owner = true; }
            if (!owner) return 0;
            try {
                if (command != "/menu") return Repair(game, false);
                var state = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                         "SaberTrials","Updates",scope);
                Directory.CreateDirectory(state);
                using (var player = Process.GetProcessById(id)) Menu(game, state, player);
            } catch (Exception) {
                // Offline PCs, rate limits and unreadable release information can still play.
            } finally { mutex.ReleaseMutex(); }
            return 0;
        }
    }
}
