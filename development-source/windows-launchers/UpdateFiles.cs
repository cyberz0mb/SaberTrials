using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Web.Script.Serialization;

// Swaps a complete, already extracted update into the game folder. The previous files stay
// in SaberTrials\.update until every new file is in place, so a crash, power cut or locked
// file at any point can be undone by Recover.
internal static class UpdateFiles {
    internal const string Helper = "SaberTrials/client/SaberTrialsUpdate.exe";
    internal const string Launcher = "SaberTrials.x86_64.exe";
    internal const string Engine = "SaberTrials/client/SaberTrials.x86_64.exe";

    public sealed class Entry {
        public string path { get; set; }
        public string added { get; set; }     // hash of the new file
        public bool existed { get; set; }
    }

    // Tests stop the process model here to imitate a crash. Never set in the shipped program.
    internal sealed class Crash : Exception { }
    internal static Action<string> Step = delegate { };

    internal static string Work(string game) { return Path.Combine(game, "SaberTrials", ".update"); }
    static string Journal(string game) { return Path.Combine(Work(game), "journal.json"); }
    internal static bool Pending(string game) { return File.Exists(Journal(game)); }
    static string Local(string root, string name) { return Path.Combine(root, name.Replace('/', Path.DirectorySeparatorChar)); }

    static string Hash(string file) {
        using (var data = new FileStream(file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
        using (var sha = SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "").ToLowerInvariant();
    }

    static void DurableCopy(string source, string target) {
        Directory.CreateDirectory(Path.GetDirectoryName(target));
        using (var input = new FileStream(source, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete))
        using (var output = new FileStream(target, FileMode.Create, FileAccess.Write, FileShare.None)) {
            input.CopyTo(output);
            output.Flush(true);
        }
    }

    // The new contents must reach the disk before they replace anything.
    static void Flush(string file) {
        try {
            using (var data = new FileStream(file, FileMode.Open, FileAccess.ReadWrite, FileShare.Read)) data.Flush(true);
        } catch (Exception) {
            // The running updater is itself one of the new files and cannot be opened for writing.
            string copy = file + ".copy";
            DurableCopy(file, copy);
            Rename(file, file + ".running");
            Rename(copy, file);
        }
    }

    // Order matters. With the updater and launcher first, whichever one starts next can undo
    // an interrupted swap. The engine carries the version number, so it changes last.
    static int Rank(string name) {
        if (String.Equals(name, Helper, StringComparison.OrdinalIgnoreCase)) return 0;
        if (String.Equals(name, Launcher, StringComparison.OrdinalIgnoreCase)) return 1;
        return String.Equals(name, Engine, StringComparison.OrdinalIgnoreCase) ? 3 : 2;
    }

    static void Swap(string game, string source, string target) {
        try { Rename(source, target); }
        catch (Exception) {
            if (!File.Exists(target)) throw;
            // A program that is still running can be moved aside, but not overwritten.
            string trash = Path.Combine(Work(game), "trash");
            Directory.CreateDirectory(trash);
            string aside = Path.Combine(trash, Path.GetRandomFileName());
            Rename(target, aside);
            try { Rename(source, target); }
            catch (Exception) { Rename(aside, target); throw; }
        }
    }

    // Installs SaberTrials\.update\new. Throws after restoring the old files if it cannot finish.
    internal static void Apply(string game) {
        Recover(game, true);
        string staged = Path.Combine(Work(game), "new"), old = Path.Combine(Work(game), "old");
        if (!File.Exists(Local(staged, Engine))) throw new IOException("The update files are missing.");
        if (Directory.Exists(old)) Directory.Delete(old, true);

        var entries = new List<Entry>();
        foreach (var file in Directory.GetFiles(staged, "*", SearchOption.AllDirectories)) {
            string name = file.Substring(staged.Length + 1).Replace('\\', '/');
            string target = Local(game, name);
            if (Directory.Exists(target)) throw new IOException("A folder is in the way of " + name + ".");
            // Presets that already exist belong to the player or host.
            if (name.EndsWith(".cfg", StringComparison.OrdinalIgnoreCase) && File.Exists(target)) continue;
            Flush(file);
            entries.Add(new Entry { path = name, added = Hash(file), existed = File.Exists(target) });
        }
        entries = entries.OrderBy(e => Rank(e.path)).ThenBy(e => e.path, StringComparer.Ordinal).ToList();

        foreach (var entry in entries.Where(e => e.existed)) {
            Step("backup " + entry.path);
            string keep = Local(old, entry.path);
            Directory.CreateDirectory(Path.GetDirectoryName(keep));
            if (!Link(Local(game, entry.path), keep)) DurableCopy(Local(game, entry.path), keep);
        }
        string next = Journal(game) + ".new";
        File.WriteAllText(next, new JavaScriptSerializer { MaxJsonLength = Int32.MaxValue }.Serialize(entries));
        Flush(next);
        Step("journal");
        Rename(next, Journal(game));
        try {
            foreach (var entry in entries) {
                Step("swap " + entry.path);
                string target = Local(game, entry.path);
                Directory.CreateDirectory(Path.GetDirectoryName(target));
                Swap(game, Local(staged, entry.path), target);
            }
            foreach (var entry in entries)
                if (Hash(Local(game, entry.path)) != entry.added) throw new IOException("Could not verify " + entry.path + ".");
            Step("commit");
        } catch (Crash) { throw; }
        catch (Exception) { Recover(game); throw; }
        File.Delete(Journal(game));
        Clean(game);
    }

    // Puts back the previous version when an update stopped partway. Safe to repeat.
    internal static bool Recover(string game, bool keepStaged = false) {
        if (!Pending(game)) return false;
        var entries = new JavaScriptSerializer { MaxJsonLength = Int32.MaxValue }.Deserialize<List<Entry>>(File.ReadAllText(Journal(game)));
        entries.Reverse();
        foreach (var entry in entries) {
            Step("restore " + entry.path);
            string target = Local(game, entry.path), keep = Local(Path.Combine(Work(game), "old"), entry.path);
            // Leave alone anything that this update did not write, such as files from a manual ZIP.
            if (File.Exists(target) && Hash(target) != entry.added) continue;
            if (entry.existed) {
                string copy = Path.Combine(Work(game), "restore.tmp");
                DurableCopy(keep, copy);
                Swap(game, copy, target);
            } else if (File.Exists(target)) File.Delete(target);
        }
        Step("restored");
        File.Delete(Journal(game));
        if (!keepStaged) Clean(game);
        return true;
    }

    internal static void Clean(string game) {
        if (Pending(game) || !Directory.Exists(Work(game))) return;
        foreach (var file in Directory.GetFiles(Work(game), "*", SearchOption.AllDirectories))
            try { File.Delete(file); } catch (Exception) { }  // a file still in use goes next time
        try { Directory.Delete(Work(game), true); } catch (Exception) { }
    }

#if ST_UNIX_TEST
    [DllImport("libc", SetLastError = true)] static extern int rename(string from, string to);
    [DllImport("libc", SetLastError = true)] static extern int link(string from, string to);
    static void Rename(string from, string to) { if (rename(from, to) != 0) throw new IOException("rename failed: " + to); }
    static bool Link(string from, string to) { return link(from, to) == 0; }
#else
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool MoveFileExW(string from, string to, int flags);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    static extern bool CreateHardLinkW(string link, string existing, IntPtr security);
    static void Rename(string from, string to) {
        // Virus scanners often hold a new file for a moment. Replace in one step, written through.
        for (int attempt = 0; ; attempt++) {
            if (MoveFileExW(from, to, 1 | 8)) return;
            int error = Marshal.GetLastWin32Error();
            if (attempt == 8 || (error != 5 && error != 32)) throw new IOException("Could not replace " + to + " (error " + error + ").");
            System.Threading.Thread.Sleep(60);
        }
    }
    static bool Link(string from, string to) { return CreateHardLinkW(to, from, IntPtr.Zero); }
#endif
}
