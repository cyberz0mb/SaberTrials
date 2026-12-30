using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Http;
using System.Security.Cryptography;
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

    static string ReleaseNotes(string body, string version) {
        if (String.IsNullOrWhiteSpace(body)) return "Saber Trials has been updated to " + version + ".";
        var section = Regex.Match(body, @"(?im)^#{1,2}[ \t]+(?:what['’]s new|changes|release notes|changelog)\b[^\r\n]*\r?\n");
        if (section.Success) {
            var content = body.Substring(section.Index + section.Length);
            var next = Regex.Match(content, @"(?m)^#{1,2}[ \t]+");
            var notes = (next.Success ? content.Substring(0, next.Index) : content).Trim();
            if (notes.Length != 0) body = notes;
        }
        return Regex.Replace(body.Trim(), @"(?m)^[-*] ", "• ");
    }

    static async Task Download(Asset asset, FileStream file, IProgress<int> progress, CancellationToken cancel) {
        var uri = new Uri(asset.browser_download_url);
        for (int redirects = 0; redirects <= 4; redirects++) {
            using (var response = await Http.GetAsync(uri, HttpCompletionOption.ResponseHeadersRead, cancel).ConfigureAwait(false)) {
                if ((int)response.StatusCode >= 300 && (int)response.StatusCode < 400 && response.Headers.Location != null) {
                    uri = new Uri(uri, response.Headers.Location);
                    if (uri.Scheme != "https" || (uri.Host != "github.com" && !uri.Host.EndsWith(".githubusercontent.com", StringComparison.OrdinalIgnoreCase)))
                        throw new IOException("Unexpected download location.");
                    continue;
                }
                response.EnsureSuccessStatusCode();
                using (var input = await response.Content.ReadAsStreamAsync().ConfigureAwait(false))
                using (var sha = SHA256.Create()) {
                    var buffer = new byte[131072];
                    long count = 0;
                    int n, reported = -1;
                    while ((n = await input.ReadAsync(buffer, 0, buffer.Length, cancel).ConfigureAwait(false)) > 0) {
                        count += n;
                        if (count > asset.size) throw new IOException("Unexpected download size.");
                        sha.TransformBlock(buffer, 0, n, buffer, 0);
                        await file.WriteAsync(buffer, 0, n, cancel).ConfigureAwait(false);
                        int percent = (int)(100 * count / asset.size);
                        if (reported != percent) { reported = percent; progress.Report(percent); }
                    }
                    sha.TransformFinalBlock(buffer, 0, 0);
                    if (count != asset.size || !String.Equals("sha256:" + Hash(sha.Hash), asset.digest, StringComparison.OrdinalIgnoreCase))
                        throw new IOException("The update could not be verified. Please try again.");
                    file.Flush(true);
                    return;
                }
            }
        }
        throw new IOException("Too many download redirects.");
    }

    static bool FetchWithProgress(Asset asset, FileStream file) {
        using (var window = new Form { Text = "Updating Saber Trials", ClientSize = new Size(380, 74),
                StartPosition = FormStartPosition.CenterScreen, FormBorderStyle = FormBorderStyle.FixedDialog,
                MaximizeBox = false, MinimizeBox = false })
        using (var stop = new CancellationTokenSource(TimeSpan.FromMinutes(15))) {
            var bar = new ProgressBar { Left = 16, Top = 39, Width = 348 };
            window.Controls.Add(new Label { Left = 16, Top = 12, Width = 348, Text = "Downloading and checking the update…" });
            window.Controls.Add(bar);
            bool finished = false, success = false;
            Exception error = null;
            window.FormClosing += (s,e) => { if (!finished) { e.Cancel = true; stop.Cancel(); } };
            window.Shown += async (s,e) => {
                try { await Download(asset, file, new Progress<int>(v => bar.Value = v), stop.Token); success = true; }
                catch (OperationCanceledException) { }
                catch (Exception ex) { error = ex; }
                finally { finished = true; window.Close(); }
            };
            window.ShowDialog();
            if (error != null) throw new IOException("The update download failed.", error);
            return success;
        }
    }

    static void ShowNotes(Receipt receipt) {
        using (var window = new Form { Text = "What's new in Saber Trials " + receipt.version,
                ClientSize = new Size(550, 355), StartPosition = FormStartPosition.CenterScreen,
                BackColor = Color.FromArgb(10, 28, 38), ForeColor = Color.White }) {
            var notes = new TextBox { Multiline = true, ReadOnly = true, ScrollBars = ScrollBars.Vertical,
                Dock = DockStyle.Fill, BorderStyle = BorderStyle.None, BackColor = window.BackColor,
                ForeColor = window.ForeColor, Font = new Font("Segoe UI", 11), Text = (receipt.notes ?? "").Replace("\r\n","\n").Replace("\n",Environment.NewLine) };
            var play = new Button { Text = "Play Saber Trials", Dock = DockStyle.Bottom, Height = 38,
                BackColor = Color.FromArgb(21, 91, 110), FlatStyle = FlatStyle.Flat, DialogResult = DialogResult.OK };
            window.Padding = new Padding(18);
            window.Controls.Add(notes); window.Controls.Add(play); window.AcceptButton = play;
            window.ShowDialog();
        }
    }

    static bool CanWrite(string folder) {
        try {
            using (new FileStream(Path.Combine(folder, Path.GetRandomFileName()), FileMode.CreateNew,
                       FileAccess.Write, FileShare.None, 1, FileOptions.DeleteOnClose)) { }
            return true;
        } catch (UnauthorizedAccessException) { return false; }
    }

    [STAThread]
    internal static int Main(string[] args) {
        int launcher;
        if (args.Length != 1 || !int.TryParse(args[0], out launcher) || launcher <= 0) return 0;
        var game = Directory.GetParent(AppDomain.CurrentDomain.BaseDirectory.TrimEnd('\\')).Parent.FullName;
        var scope = Hash(SHA256.Create().ComputeHash(Encoding.UTF8.GetBytes(game.ToUpperInvariant()))).Substring(0,24);
        bool owner;
        using (var mutex = new Mutex(true, @"Local\SaberTrialsUpdate-" + scope, out owner)) {
            if (!owner) return 42;
            try {
                var state = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),
                                         "SaberTrials","Updates",scope);
                Directory.CreateDirectory(state);
                var record = Path.Combine(state, "pending.json");
                var file = Path.Combine(state, AssetName);
                var current = Installed(game);
                if (current == null) return 0;
                Application.EnableVisualStyles();
                if (File.Exists(record)) {
                    Receipt receipt = null;
                    try { receipt = Json.Deserialize<Receipt>(File.ReadAllText(record)); }
                    catch (ArgumentException) { File.Delete(record); }
                    catch (InvalidOperationException) { File.Delete(record); }
                    if (receipt != null && receipt.version == current.ToString()) {
                        ShowNotes(receipt);
                        File.Delete(record);
                        try { File.Delete(file); } catch (IOException) { }
                        return 0;
                    }
                }
                ServicePointManager.SecurityProtocol = SecurityProtocolType.Tls12;
                Http.DefaultRequestHeaders.UserAgent.ParseAdd("SaberTrials-Launcher/" + current);
                Release release;
                using (var limit = new CancellationTokenSource(TimeSpan.FromSeconds(4)))
                using (var data = Http.GetAsync("https://api.github.com/repos/" + Repository + "/releases?per_page=100",limit.Token).GetAwaiter().GetResult()) {
                    data.EnsureSuccessStatusCode();
                    release = Choose(Json.Deserialize<Release[]>(data.Content.ReadAsStringAsync().GetAwaiter().GetResult()), current);
                }
                if (release == null) return 0;
                var target = Tag.Match(release.tag_name).Groups[1].Value;
                if (MessageBox.Show("Saber Trials " + target + " is available. Download it now and restart the launcher?",
                        Title, MessageBoxButtons.YesNo, MessageBoxIcon.Information) != DialogResult.Yes) return 0;
                try {
                    var asset = release.assets.First(a => a.name == AssetName);
                    using (var output = new FileStream(file, FileMode.Create, FileAccess.ReadWrite, FileShare.Read)) {
                        if (!FetchWithProgress(asset, output)) return 0;
                    }
                    string next = record + ".new";
                    File.WriteAllText(next, Json.Serialize(new Receipt { version = target, notes = ReleaseNotes(release.body, target) }));
                    if (File.Exists(record)) File.Replace(next, record, null); else File.Move(next, record);
                    var mode = CanWrite(game) && CanWrite(Path.Combine(game,@"SaberTrials\client")) ? "/CURRENTUSER" : "/ALLUSERS";
                    var start = new ProcessStartInfo(file, "/SILENT /SP- /NORESTART " + mode + " /DIR=\"" + game +
                              "\" /STRELAUNCH=1 /STWAITPID=" + launcher.ToString(CultureInfo.InvariantCulture)) { UseShellExecute = true };
                    using (var installer = Process.Start(start)) { if (installer == null) return 0; }
                    return 42;
                } catch (Exception) {
                    MessageBox.Show("The update could not start. Your current version will open.",Title,
                                    MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            } catch (Exception) {
                // Offline PCs, rate limits and unreadable release information can still play.
            }
            return 0;
        }
    }
}
