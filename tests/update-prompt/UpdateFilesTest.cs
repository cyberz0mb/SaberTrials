using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;

// Stops an update at every step, including inside the recovery itself, and requires the
// folder to end up as exactly the old version or exactly the new one.
static class UpdateFilesTest {
    static readonly string root = Path.Combine(Path.GetTempPath(), "st-update-" + Guid.NewGuid().ToString("N"));
    static readonly string game = Path.Combine(root, "GameData");
    static void Put(string name, string text) {
        string path = Path.Combine(game, name); Directory.CreateDirectory(Path.GetDirectoryName(path)); File.WriteAllText(path, text);
    }
    static void Reset() {
        if (Directory.Exists(game)) Directory.Delete(game, true);
        foreach (var p in new[]{UpdateFiles.Helper, UpdateFiles.Launcher, UpdateFiles.Engine, "SaberTrials/uix86_64.dll", "SaberTrials/z.pk3"}) Put(p, "old " + p);
        Put("SaberTrials/server/mine.cfg", "my settings"); Put("SaberTrials/personal.pk3", "personal"); Put("base/assets0.pk3", "retail");
        Stage();
    }
    static void Stage() {
        foreach (var p in new[]{UpdateFiles.Helper, UpdateFiles.Launcher, UpdateFiles.Engine, "SaberTrials/uix86_64.dll", "SaberTrials/z.pk3",
                                "SaberTrials/fresh/new.pk3", "SaberTrials/server/mine.cfg", "SaberTrials/server/fresh.cfg"})
            Put("SaberTrials/.update/new/" + p, "new " + p);
    }
    static string Tree() {
        return String.Join("\n", Directory.GetFiles(game, "*", SearchOption.AllDirectories)
            .Where(f => !f.Contains(".update")).OrderBy(f => f, StringComparer.Ordinal).Select(f => f.Substring(game.Length).Replace('\\', '/') + "=" + File.ReadAllText(f)));
    }
    static void Check(bool ok, string what) { if (!ok) throw new Exception("FAILED " + what + "\n" + Tree()); }
    static bool Run(int stop, Action work) {
        int at = 0;
        UpdateFiles.Step = delegate { if (at++ == stop) throw new UpdateFiles.Crash(); };
        try { work(); return true; } catch (UpdateFiles.Crash) { return false; } finally { UpdateFiles.Step = delegate { }; }
    }
    static void Main() {
        try {
            Reset(); string before = Tree();
            UpdateFiles.Apply(game); string after = Tree();
            Check(after.Contains("mine.cfg=my settings") && after.Contains("fresh.cfg=new") && after.Contains("personal.pk3=personal") &&
                  after.Contains("client/SaberTrials.x86_64.exe=new"), "a normal update");
            Check(!Directory.Exists(UpdateFiles.Work(game)), "cleanup");
            int crashes = 0, nested = 0;
            for (int i = 0; ; i++) {
                Reset();
                if (Run(i, () => UpdateFiles.Apply(game))) break;
                crashes++;
                // Whatever is half done, a program that can recover must already be in place.
                if (Tree() != before) Check(File.ReadAllText(Path.Combine(game, UpdateFiles.Helper)).StartsWith("new"), "recovery program at step " + i);
                UpdateFiles.Recover(game); UpdateFiles.Clean(game);
                Check(Tree() == before && !Directory.Exists(UpdateFiles.Work(game)), "recovery from step " + i);
                for (int j = 0; ; j++) {
                    Reset(); Run(i, () => UpdateFiles.Apply(game));
                    if (Run(j, () => UpdateFiles.Recover(game))) break;
                    nested++; UpdateFiles.Recover(game);
                    Check(Tree() == before, "recovery from step " + i + " stopped at " + j);
                }
                // Running the installer again by hand, without a recovery in between.
                Reset(); Run(i, () => UpdateFiles.Apply(game)); Stage();
                UpdateFiles.Apply(game); Check(Tree() == after, "installing again after step " + i);
            }
            Reset(); Directory.CreateDirectory(Path.Combine(game, "SaberTrials/fresh/new.pk3"));
            bool refused = false; try { UpdateFiles.Apply(game); } catch (IOException) { refused = true; }
            Check(refused && File.ReadAllText(Path.Combine(game, UpdateFiles.Engine)).StartsWith("old"), "a blocked file");
            Reset(); File.Delete(Path.Combine(game, "SaberTrials/.update/new/" + UpdateFiles.Engine));
            refused = false; try { UpdateFiles.Apply(game); } catch (IOException) { refused = true; }
            Check(refused && Tree() == before, "an incomplete update");
            // A real error halfway through (not a crash) must undo itself.
            Reset(); int n = 0; refused = false;
            UpdateFiles.Step = s => { if (s.StartsWith("swap") && ++n == 4) throw new IOException("disk"); };
            try { UpdateFiles.Apply(game); } catch (IOException) { refused = true; }
            UpdateFiles.Step = delegate { };
            Check(refused && Tree() == before, "an error during the swap");
            Console.WriteLine("Passed: update, settings kept, " + crashes + " crash points, " + nested + " crashes during recovery, blocked and incomplete updates.");
        } finally { if (Directory.Exists(root)) Directory.Delete(root, true); }
    }
}
