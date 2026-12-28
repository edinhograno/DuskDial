// DuskDial installer entry point: command line (unattended / CI / tests) or the window.
// Exit codes: 0 ok | 1 error | 2 nothing done (cancelled / nothing found) | 3 invalid folder | 4 ambiguous (several games)
//             5 game is running | 6 file hash mismatch (nothing replaced)
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace DuskDial.Setup
{
    public sealed class Options
    {
        public List<string> Folders = new List<string>();
        public bool Yes, DryRun, Uninstall, RemoveIni, Detect, All, Help, Version, AllowNoHook, ForceGui;
        public string Lang, Log, Trace, OpenLog, OpenNow;
        public List<string> SearchRoots = new List<string>();
        public List<string> LauncherRoots = new List<string>();
        public List<string> TempRoots = new List<string>(), DownloadRoots = new List<string>();   // tests: stand-ins for %TEMP% / Downloads
        public bool TestOffscreen, TestCorrupt, AsiHash, Isolated, RemoveBackups, UiAudit, Hc, Reduced, Palms, NoPalms; public string UiShots, State, UiFrames, UiIcons, From, UiKeys, UiStates, UiHover, Work, UiWindow, UiCloseTest; public int TestSlow; public float Scale; public int Fps = 30, DurationMs = 1800;
        public bool Cli { get { return Yes || DryRun || Detect || Help || Version || AsiHash; } }
        public string Error;

        public static Options Parse(string[] a)
        {
            Options o = new Options();
            for (int i = 0; i < a.Length; i++)
            {
                string s = a[i].ToLowerInvariant();
                Func<string> next = null;
                int idx = i; next = delegate { return idx + 1 < a.Length ? a[idx + 1] : null; };
                switch (s)
                {
                    case "--yes": case "-y": o.Yes = true; break;
                    case "--dry-run": o.DryRun = true; break;
                    case "--uninstall": o.Uninstall = true; break;
                    case "--remove-ini": o.RemoveIni = true; break;
                    case "--remove-backups": o.RemoveBackups = true; break;
                    case "--isolated": o.Isolated = true; break; case "--test-offscreen": o.TestOffscreen = true; break;   // tests/CI: ignore the real machine
                    case "--detect": o.Detect = true; break;
                    case "--asi-hash": o.AsiHash = true; break;   // prints the SHA-256 of the embedded DuskDial.asi (CI check)
                    case "--all": o.All = true; break;
                    case "--allow-no-vicehook": o.AllowNoHook = true; break;
                    case "--test-corrupt-write": o.TestCorrupt = true; break;   // test-only
                    case "--gui": o.ForceGui = true; break;
                    case "--help": case "-h": case "/?": o.Help = true; break;
                    case "--version": o.Version = true; break;
                    case "--ui-audit": o.UiAudit = true; break;      // headless layout assertions (review loop)
                    case "--palms": o.Palms = true; break; case "--no-palms": o.NoPalms = true; break; case "--hc": o.Hc = true; break; case "--reduced": o.Reduced = true; break;
                    case "--ui-shots": case "--state": case "--scale": case "--test-slow-engine": case "--ui-window": case "--ui-closetest": case "--ui-hover": case "--work": case "--ui-states": case "--ui-keys": case "--ui-frames": case "--ui-icons": case "--from": case "--fps": case "--duration":
                        string sv = next(); if (sv == null) { o.Error = "missing value for " + a[i]; return o; }
                        i++; if (s == "--ui-shots") o.UiShots = sv; else if (s == "--test-slow-engine") { int ms; int.TryParse(sv, out ms); o.TestSlow = Math.Max(0, Math.Min(5000, ms)); } else if (s == "--ui-window") o.UiWindow = sv; else if (s == "--ui-closetest") o.UiCloseTest = sv; else if (s == "--ui-hover") o.UiHover = sv; else if (s == "--work") o.Work = sv; else if (s == "--ui-states") o.UiStates = sv; else if (s == "--ui-keys") o.UiKeys = sv; else if (s == "--ui-frames") o.UiFrames = sv; else if (s == "--ui-icons") o.UiIcons = sv; else if (s == "--from") o.From = sv; else if (s == "--fps") { int.TryParse(sv, out o.Fps); if (o.Fps < 5 || o.Fps > 120) o.Fps = 30; } else if (s == "--duration") { int.TryParse(sv, out o.DurationMs); if (o.DurationMs < 100) o.DurationMs = 1800; } else if (s == "--state") o.State = sv; else { float sf; float.TryParse(sv, System.Globalization.NumberStyles.Float, System.Globalization.CultureInfo.InvariantCulture, out sf); o.Scale = sf; }
                        break;
                    case "--folder": case "--lang": case "--log": case "--trace": case "--test-open-folder-log": case "--test-open-folder": case "--search-root": case "--launcher-root": case "--temp-root": case "--download-root":
                        string v = next();
                        if (v == null) { o.Error = "missing value for " + a[i]; return o; }
                        i++;
                        if (s == "--folder") o.Folders.Add(v); else if (s == "--lang") o.Lang = v.ToLowerInvariant();
                        else if (s == "--log") o.Log = v; else if (s == "--trace") o.Trace = v; else if (s == "--test-open-folder-log") o.OpenLog = v; else if (s == "--test-open-folder") o.OpenNow = v; else if (s == "--search-root") o.SearchRoots.Add(v); else if (s == "--temp-root") o.TempRoots.Add(v); else if (s == "--download-root") o.DownloadRoots.Add(v); else o.LauncherRoots.Add(v);
                        break;
                    default: o.Error = "unknown option: " + a[i]; return o;
                }
            }
            return o;
        }
    }

    public static class Program
    {
        [DllImport("kernel32.dll")] static extern bool AttachConsole(int pid);
        static TextWriter log;

        [STAThread]
        public static int Main(string[] args)
        {
            Options o = Options.Parse(args);
            string lang = o.Lang;
            if (lang != "pt" && lang != "en") lang = CultureInfo.CurrentUICulture.TwoLetterISOLanguageName == "pt" ? "pt" : "en";
            S.Lang = lang;
            if (o.Cli || o.Error != null)
            {
                AttachConsole(-1);   // winexe: write to the parent console when there is one
                if (o.Log != null) { try { log = new StreamWriter(o.Log, false, new UTF8Encoding(false)); } catch { } }
                try { return RunCli(o); } finally { if (log != null) log.Dispose(); }
            }
            return Ui.Run(o);
        }

        static void Say(string s) { try { Console.WriteLine(s); } catch { } if (log != null) { log.WriteLine(s); log.Flush(); } }

        static int RunCli(Options o)
        {
            if (o.Error != null) { Say(o.Error); Say(S.T("cli_help")); return 1; }
            if (o.Help) { Say(S.T("cli_help")); return 0; }
            if (o.Version) { Say(Version.Text); return 0; }
            if (o.AsiHash) { byte[] a = Setup.Resource("DuskDial.asi"); if (a == null) return 1; Say(Setup.Sha256(a)); return 0; }
            Setup.TestCorruptWrite = o.TestCorrupt;
            DetectOptions d = new DetectOptions(); d.Isolated = o.Isolated;
            if (o.SearchRoots.Count > 0) d.SearchRoots = o.SearchRoots.ToArray();
            if (o.LauncherRoots.Count > 0) d.ExtraLauncherRoots = o.LauncherRoots.ToArray();
            if (o.TempRoots.Count > 0) d.TempRoots = o.TempRoots.ToArray();
            if (o.DownloadRoots.Count > 0) d.DownloadRoots = o.DownloadRoots.ToArray();
            if (o.Detect)
            {
                foreach (Candidate c in Detector.Find(d, null, null))
                    Say(string.Format("{0}|{1}|{2}|{3}|{4}|{5}|{6}|{7}", c.Name, c.Confidence, c.Score, c.HasViceHook ? "vicehook" : "no-vicehook", c.Source, c.Installed ? "installed" : "-", c.ModsPath, string.Join(",", c.Why.ToArray())));
                return 0;
            }
            // targets
            List<Candidate> targets = new List<Candidate>();
            if (o.Folders.Count > 0)
            {
                foreach (string f in o.Folders)
                {
                    PickResult p = Detector.ResolvePicked(f);
                    if (p.Kind == PickKind.Bad || p.Kind == PickKind.GameWithoutMods) { Say(S.T("cli_bad_folder", f)); return 3; }
                    if (p.Kind == PickKind.DecoyMods && !o.AllowNoHook && !o.Uninstall) { Say(S.T("cli_no_hook", p.Mods)); return 3; }
                    if (p.Kind == PickKind.ModsSubfolder) Say(S.T("cli_inside", p.Mods));
                    targets.Add(new Candidate { ModsPath = p.Mods, Root = p.Root, Name = Path.GetFileName(p.Root.TrimEnd('\\')), HasViceHook = Detector.HasHook(p.Mods) });
                }
            }
            else
            {
                List<Candidate> found = Detector.Find(d, null, null);
                if (o.Uninstall) found = found.FindAll(delegate(Candidate c) { return c.Installed; });
                List<Candidate> sure = found.FindAll(delegate(Candidate c) { return c.Confidence == Confidence.Sure && c.HasViceHook; });
                if (found.Count == 0) { Say(S.T("cli_none")); return 2; }
                if (sure.Count == 1) targets.Add(sure[0]);
                else if (o.All && sure.Count > 1) targets.AddRange(sure);
                else if (found.Count == 1 && o.Uninstall) targets.Add(found[0]);
                else { Say(S.T("cli_ambiguous")); foreach (Candidate c in found) Say("  " + c.ModsPath + "  (" + c.Confidence + " " + c.Score + ")"); return 4; }
            }
            foreach (Candidate t in targets) Say(S.T("cli_target", t.ModsPath));
            return o.Uninstall ? CliUninstall(o, targets) : CliInstall(o, targets);
        }

        static int CliInstall(Options o, List<Candidate> targets)
        {
            byte[] asi = Setup.Resource("DuskDial.asi"), ini = Setup.Resource("DuskDial.ini");
            if (asi == null) { Say(S.T("cli_noasi")); return 1; }
            int rc = 0;
            foreach (Candidate t in targets)
            {
                List<string> run = Detector.RunningNames(t.Root, t.ModsPath);
                if (run.Count > 0 && !o.DryRun) { Say(S.T("cli_running", string.Join(", ", run.ToArray()))); return 5; }
                OpResult r = Setup.Install(t.ModsPath, asi, ini, o.DryRun, null, null);
                if (r.Ok)
                {
                    Say(o.DryRun ? S.T("cli_dry_ok", t.ModsPath) : S.T("cli_ok", t.ModsPath));
                    if (r.Backup != null) Say(S.T("cli_backup", Path.GetFileName(r.Backup)));
                    if (r.IniKept) Say(S.T("cli_ini_kept"));
                }
                else
                {
                    Say(S.T("cli_fail_" + r.Reason.ToString().ToLowerInvariant(), t.ModsPath));
                    if (r.Detail != null) Say(S.T("cli_detail", r.Detail));
                    rc = r.Reason == FailReason.Hash ? 6 : r.Reason == FailReason.Running ? 5 : 1;
                }
            }
            return rc;
        }
        static int CliUninstall(Options o, List<Candidate> targets)
        {
            int rc = 0;
            foreach (Candidate t in targets)
            {
                OpResult r = Setup.Uninstall(t.ModsPath, o.RemoveIni, o.RemoveBackups, o.DryRun);
                foreach (string p in r.Removed) Say((o.DryRun ? S.T("cli_would_remove") : S.T("cli_removed")) + " " + Path.GetFileName(p));
                if (r.Restored) Say(S.T(o.DryRun ? "cli_would_restore" : "cli_restored", Path.GetFileName(r.RestoredFrom)));
                foreach (string k in r.Kept) Say(S.T("cli_kept") + " " + Path.GetFileName(k));
                if (!r.Ok) { Say(S.T("cli_fail_" + r.Reason.ToString().ToLowerInvariant(), t.ModsPath)); if (r.Detail != null) Say(S.T("cli_detail", r.Detail)); rc = r.Reason == FailReason.Running ? 5 : 1; }
                else if (r.Removed.Count == 0) Say(S.T("cli_nothing", t.ModsPath));
            }
            return rc;
        }
    }

    public static class Version
    {
        public static string Text { get { return typeof(Version).Assembly.GetName().Version.ToString(3); } }
    }
}
