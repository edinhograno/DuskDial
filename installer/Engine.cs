// DuskDial installer engine: layered game/mods-folder detector, install/uninstall with rollback. No UI code here.
// C# 5 compatible (built with the compiler that ships with .NET Framework 4.x). Read-only detection, no network, no admin.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.Win32;

namespace DuskDial.Setup
{
    // ------------------------------------------------------------------------------------------ known ports (data)
    public sealed class PortDef
    {
        public string Name;
        public Regex Proc;        // process name (no .exe)
        public Regex Hint;        // product / folder name
        public string[] Known;    // fixed locations (environment variables allowed)
    }

    public static class Ports
    {
        // Only layouts verified on real installs are listed; everything else is found by the generic rule
        // "a folder that holds ViceHook.dll or *.asi plugins".
        public static readonly PortDef[] All = new PortDef[]
        {
            new PortDef { Name = "VODKA Continued", Proc = new Regex("^vodka", RegexOptions.IgnoreCase),
                          Hint = new Regex("vodka", RegexOptions.IgnoreCase), Known = new string[0] },
            new PortDef { Name = "Suspect", Proc = new Regex("^(victory-)?suspect|^darner-native", RegexOptions.IgnoreCase),
                          Hint = new Regex("suspect|victory", RegexOptions.IgnoreCase),
                          Known = new string[] { "%LOCALAPPDATA%\\Suspect", "%LOCALAPPDATA%\\VIctorySuspect" } }
        };
        public static readonly Regex NameRx = new Regex(@"vodka|suspect|victory|vice[ _.-]?hook|gta[ _.-]?(6|vi)\b|gta6", RegexOptions.IgnoreCase);
        public static readonly Regex GtaRx = new Regex(@"gta[ _.-]?6|gta[ _.-]?vi\b", RegexOptions.IgnoreCase);

        public static string PortOfText(string text)
        {
            if (text == null) return null;
            foreach (PortDef p in All) if (p.Proc.IsMatch(text) || p.Hint.IsMatch(text)) return p.Name;
            return null;
        }
    }

    // ------------------------------------------------------------------------------------------ detection model
    public enum Confidence { Maybe, Sure }
    public enum PickKind { ModsFolder, ModsSubfolder, GameWithoutMods, DecoyMods, Bad }

    public sealed class Evidence
    {
        public string Dir; public int Points; public string Why; public string Port;
    }

    public sealed class Candidate
    {
        public string Name;          // port name, or the folder name when unknown
        public string Port;          // known port or null
        public string Root;          // game folder
        public string ModsPath;      // folder where mods live (null = not found)
        public bool HasViceHook;
        public Confidence Confidence;
        public string Source;        // running | shortcut | drive
        public bool Installed;       // DuskDial.asi present
        public int Score;
        public List<string> Why = new List<string>();
        public bool Running;
    }

    public sealed class PickResult
    {
        public PickKind Kind; public string Mods; public string Root; public string Note;
    }

    public sealed class DetectProgress { public int Layer; public string Path; public int Percent; }

    public sealed class DetectOptions
    {
        public string[] SearchRoots;       // tests/CI: scan ONLY these folders; no processes, registry, shortcuts or launcher data
        public string[] ExtraLauncherRoots; // tests: folders treated like %LOCALAPPDATA%
        public int ScanSeconds = 20;
        public bool NoProcessLayer;
        public string[] TempRoots, DownloadRoots;   // tests: stand-ins for %TEMP% and the Downloads folder
        public bool Isolated;              // tests/CI: ignore the real machine (processes, registry, shortcuts, launcher folders); only SearchRoots / ExtraLauncherRoots count
    }

    // ------------------------------------------------------------------------------------------ detector
    public static class Detector
    {
        // Folders that can never be an installed port: temp (ViceHook unpacks per-process copies there) and extracted archives in Downloads.
        // Temp results are dropped; Downloads results are shown but never rated Sure.
        public static string[] TempRoots, DownloadRoots;
        static string[] DefaultTemp() { List<string> l = new List<string>(); try { l.Add(Path.GetTempPath()); } catch { } string t = Environment.GetEnvironmentVariable("TEMP"); if (!string.IsNullOrEmpty(t)) l.Add(t); string la = Environment.GetEnvironmentVariable("LOCALAPPDATA"); if (!string.IsNullOrEmpty(la)) l.Add(Path.Combine(la, "Temp")); return l.ToArray(); }
        static string[] DefaultDownloads() { List<string> l = new List<string>(); string up = Environment.GetEnvironmentVariable("USERPROFILE"); if (!string.IsNullOrEmpty(up)) l.Add(Path.Combine(up, "Downloads")); return l.ToArray(); }
        static bool Under(string path, string[] roots)
        {
            if (roots == null || string.IsNullOrEmpty(path)) return false; string p = Norm(path) + "\\";
            foreach (string r in roots) { if (string.IsNullOrEmpty(r)) continue; string n = Norm(r) + "\\"; if (p.StartsWith(n, StringComparison.OrdinalIgnoreCase)) return true; }
            return false;
        }
        static readonly Regex SkipDir = new Regex(@"^(windows|\$recycle\.bin|system volume information|node_modules|\.git|versions|cache|logs|d3d12|streamline|dlss.*|xess|fsr|shader-replace|linux|licenses|webview|native)$", RegexOptions.IgnoreCase);
        static readonly Regex BackupDir = new Regex(@"backup|\.bak$", RegexOptions.IgnoreCase);

        public static string Norm(string p)
        {
            try { return Path.GetFullPath(p).TrimEnd('\\').ToLowerInvariant(); } catch { return (p ?? "").TrimEnd('\\').ToLowerInvariant(); }
        }
        public static bool HasHook(string dir)
        {
            try { return File.Exists(Path.Combine(dir, "ViceHook.dll")); } catch { return false; }
        }
        static int AsiCount(string dir)
        {
            try { return Directory.GetFiles(dir, "*.asi").Length; } catch { return 0; }
        }
        static bool IsReparse(string dir)
        {
            try { return (File.GetAttributes(dir) & FileAttributes.ReparsePoint) != 0; } catch { return true; }
        }
        static bool Noise(string d)
        {   // drive roots and OS / user-profile roots are never a game folder (config files often mention them)
            return Regex.IsMatch(d, @"^[A-Za-z]:?$") ||
                   Regex.IsMatch(d, @"^[A-Za-z]:\\(windows|users|program files( \(x86\))?|programdata)(\\[^\\]*)?$", RegexOptions.IgnoreCase) ||
                   Regex.IsMatch(d, @"\\appdata(\\(local|roaming))?$", RegexOptions.IgnoreCase);
        }
        static Evidence Ev(string dir, int pts, string why, string port)
        {
            if (string.IsNullOrWhiteSpace(dir)) return null;
            string d = dir.Trim().Trim('"').TrimEnd('\\');
            if (d.Length == 0 || Noise(d)) return null;
            return new Evidence { Dir = d, Points = pts, Why = why, Port = port };
        }

        // Where inside dir do mods go? Never assumes "mods". Returns null when nothing plausible exists.
        // Order of preference: ViceHook.dll +40, folder named mods +20, other .asi +10, closer to dir wins ties.
        // "versions" engine copies (ViceHook.dll next to the game exe) and backup folders are skipped.
        public static string ResolveMods(string dir, out bool hasHook)
        {
            hasHook = false;
            if (string.IsNullOrEmpty(dir) || !Directory.Exists(dir)) return null;
            string best = null; int bestScore = 0; bool bestHook = false; int n = 0;
            Queue<KeyValuePair<string, int>> q = new Queue<KeyValuePair<string, int>>();
            q.Enqueue(new KeyValuePair<string, int>(dir, 0));
            while (q.Count > 0 && n < 800)
            {
                KeyValuePair<string, int> it = q.Dequeue(); n++;
                string d = it.Key; int lvl = it.Value;
                string leaf = Path.GetFileName(d.TrimEnd('\\'));
                bool hook = HasHook(d); int asi = AsiCount(d);
                bool isMods = string.Equals(leaf, "mods", StringComparison.OrdinalIgnoreCase);
                if (Regex.IsMatch(d, @"\\versions\\", RegexOptions.IgnoreCase) || BackupDir.IsMatch(leaf)) continue;
                if (hook || asi > 0 || (isMods && lvl > 0))
                {
                    int sc = (hook ? 40 : 0) + (isMods ? 20 : 0) + (asi > 0 ? 10 : 0) - 3 * lvl;
                    if (sc > 0 && (best == null || sc > bestScore)) { best = d; bestScore = sc; bestHook = hook; }
                }
                if (lvl < 4 && !isMods)
                {
                    string[] subs; try { subs = Directory.GetDirectories(d); } catch { continue; }
                    foreach (string s in subs)
                    {
                        string name = Path.GetFileName(s);
                        if (SkipDir.IsMatch(name) || BackupDir.IsMatch(name) || IsReparse(s)) continue;
                        q.Enqueue(new KeyValuePair<string, int>(s, lvl + 1));
                    }
                }
            }
            hasHook = bestHook;
            return best;
        }

        // Layer 1: running game processes, and any process that loaded ViceHook.dll.
        public static List<Evidence> ProcessEvidence(int budgetSeconds)
        {
            List<Evidence> res = new List<Evidence>();
            Stopwatch sw = Stopwatch.StartNew();
            Process[] all; try { all = Process.GetProcesses(); } catch { return res; }
            foreach (Process p in all)
            {
                try
                {
                    PortDef port = null;
                    foreach (PortDef d in Ports.All) if (d.Proc.IsMatch(p.ProcessName)) { port = d; break; }
                    if (port == null) continue;
                    string exe = null; try { exe = p.MainModule.FileName; } catch { }
                    if (exe == null) continue;
                    string dir = Path.GetDirectoryName(exe);
                    Evidence e1 = Ev(dir, 70, "ev_proc", port.Name); if (e1 != null) res.Add(e1);
                    string up = Path.GetDirectoryName(dir);
                    Evidence e2 = up == null ? null : Ev(up, 70, "ev_proc", port.Name); if (e2 != null) res.Add(e2);
                }
                catch { }
            }
            foreach (Process p in all)
            {
                if (sw.Elapsed.TotalSeconds > budgetSeconds) break;
                if (p.Id <= 4) continue;
                try
                {
                    foreach (ProcessModule m in p.Modules)
                        if (string.Equals(m.ModuleName, "ViceHook.dll", StringComparison.OrdinalIgnoreCase))
                        {
                            Evidence e = Ev(Path.GetDirectoryName(m.FileName), 90, "ev_hook_loaded", Ports.PortOfText(p.ProcessName));
                            if (e != null) res.Add(e);
                            break;
                        }
                }
                catch { }   // access denied / bitness mismatch: skip quietly
            }
            return res;
        }

        // Layer 2: Windows uninstall entries / App Paths, shortcuts, launcher data folders and their configs.
        public static List<Evidence> RegistryEvidence(string[] uninstallKeys, string[] appPathKeys)
        {
            List<Evidence> res = new List<Evidence>();
            string[] un = uninstallKeys ?? new string[] {
                @"HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall", @"HKLM\Software\Microsoft\Windows\CurrentVersion\Uninstall",
                @"HKLM\Software\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall" };
            string[] ap = appPathKeys ?? new string[] {
                @"HKCU\Software\Microsoft\Windows\CurrentVersion\App Paths", @"HKLM\Software\Microsoft\Windows\CurrentVersion\App Paths" };
            foreach (string k in un)
            {
                try
                {
                    using (RegistryKey root = OpenKey(k))
                    {
                        if (root == null) continue;
                        foreach (string sub in root.GetSubKeyNames())
                            using (RegistryKey sk = root.OpenSubKey(sub))
                            {
                                if (sk == null) continue;
                                string dn = (sk.GetValue("DisplayName") as string) ?? "";
                                if (!Ports.NameRx.IsMatch(dn) && !Ports.NameRx.IsMatch(sub)) continue;
                                string port = Ports.PortOfText(dn + " " + sub);
                                string il = sk.GetValue("InstallLocation") as string;
                                if (!string.IsNullOrEmpty(il)) { Evidence e = Ev(il, 45, "ev_reg", port); if (e != null) res.Add(e); }
                                string ico = sk.GetValue("DisplayIcon") as string;
                                if (!string.IsNullOrEmpty(ico))
                                {
                                    ico = Regex.Replace(ico, @",\s*-?\d+$", "").Trim('"');
                                    string dir = SafeDir(ico); Evidence e = Ev(dir, 45, "ev_reg", port); if (e != null) res.Add(e);
                                }
                            }
                    }
                }
                catch { }
            }
            foreach (string k in ap)
            {
                try
                {
                    using (RegistryKey root = OpenKey(k))
                    {
                        if (root == null) continue;
                        foreach (string sub in root.GetSubKeyNames())
                            using (RegistryKey sk = root.OpenSubKey(sub))
                            {
                                string exe = ((sk == null ? null : sk.GetValue("") as string) ?? "").Trim('"');
                                if (exe.Length == 0) continue;
                                if (Ports.NameRx.IsMatch(sub) || Ports.NameRx.IsMatch(exe)) { Evidence e = Ev(SafeDir(exe), 45, "ev_reg", Ports.PortOfText(exe)); if (e != null) res.Add(e); }
                            }
                    }
                }
                catch { }
            }
            return res;
        }
        static RegistryKey OpenKey(string full)
        {
            int i = full.IndexOf('\\'); string hive = full.Substring(0, i), rest = full.Substring(i + 1);
            RegistryKey r = hive == "HKCU" ? Registry.CurrentUser : Registry.LocalMachine;
            return r.OpenSubKey(rest);
        }
        static string SafeDir(string path) { try { return Path.GetDirectoryName(path); } catch { return null; } }

        public static List<Evidence> ShortcutEvidence(string[] dirs, int maxFiles)
        {
            List<Evidence> res = new List<Evidence>();
            if (dirs == null)
            {
                List<string> l = new List<string>();
                foreach (Environment.SpecialFolder sf in new Environment.SpecialFolder[] { Environment.SpecialFolder.Programs, Environment.SpecialFolder.CommonPrograms,
                    Environment.SpecialFolder.DesktopDirectory, Environment.SpecialFolder.CommonDesktopDirectory, Environment.SpecialFolder.Recent })
                { try { string p = Environment.GetFolderPath(sf); if (!string.IsNullOrEmpty(p)) l.Add(p); } catch { } }
                dirs = l.ToArray();
            }
            Type t = Type.GetTypeFromProgID("WScript.Shell"); if (t == null) return res;
            object sh = null; try { sh = Activator.CreateInstance(t); } catch { return res; }
            int n = 0;
            foreach (string d in dirs)
            {
                if (!Directory.Exists(d)) continue;
                string[] files; try { files = Directory.GetFiles(d, "*.lnk", SearchOption.AllDirectories); } catch { continue; }
                foreach (string f in files)
                {
                    if (n++ >= maxFiles) return res;
                    try
                    {
                        object lnk = t.InvokeMember("CreateShortcut", BindingFlags.InvokeMethod, null, sh, new object[] { f });
                        string target = (string)lnk.GetType().InvokeMember("TargetPath", BindingFlags.GetProperty, null, lnk, null) ?? "";
                        string work = (string)lnk.GetType().InvokeMember("WorkingDirectory", BindingFlags.GetProperty, null, lnk, null) ?? "";
                        string bn = Path.GetFileNameWithoutExtension(f);
                        if (!Ports.NameRx.IsMatch(bn) && !Ports.NameRx.IsMatch(target) && !Regex.IsMatch(target, @"ViceHook\.dll$|\.asi$", RegexOptions.IgnoreCase)) continue;
                        string port = Ports.PortOfText(bn + " " + target);
                        if (target.Length > 0) { Evidence e = Ev(SafeDir(target), 40, "ev_lnk", port); if (e != null) res.Add(e); }
                        if (work.Length > 0) { Evidence e = Ev(work, 40, "ev_lnk", port); if (e != null) res.Add(e); }
                    }
                    catch { }
                }
            }
            return res;
        }

        // Path-looking strings inside small launcher config files (json/toml/ini/cfg/txt); read-only, bounded.
        public static List<string> ConfigPaths(string dir, int max)
        {
            List<string> found = new List<string>(); int files = 0;
            foreach (string pat in new string[] { "*.json", "*.toml", "*.ini", "*.cfg", "*.txt" })
            {
                string[] fs; try { fs = Directory.GetFiles(dir, pat, SearchOption.TopDirectoryOnly); } catch { continue; }
                foreach (string f in fs)
                {
                    if (files++ >= 25) return found;
                    string txt;
                    try { FileInfo fi = new FileInfo(f); if (fi.Length > 256 * 1024) continue; txt = File.ReadAllText(f).Replace("\\\\", "\\"); } catch { continue; }
                    foreach (Match m in Regex.Matches(txt, @"[A-Za-z]:\\[^""'<>|*?\r\n]{3,200}"))
                    {
                        string p = m.Value.Trim().TrimEnd('\\', ',', ';');
                        for (int i = 0; i < 6 && p.Length > 0 && !Directory.Exists(p) && !File.Exists(p); i++) p = SafeDir(p);
                        if (string.IsNullOrEmpty(p)) continue;
                        if (File.Exists(p)) p = SafeDir(p);
                        if (p != null && Directory.Exists(p) && !found.Contains(p)) found.Add(p);
                        if (found.Count >= max) return found;
                    }
                }
            }
            return found;
        }
        public static List<Evidence> LauncherEvidence(string[] dataRoots, bool skipKnown)
        {
            List<Evidence> res = new List<Evidence>();
            if (!skipKnown) foreach (PortDef port in Ports.All)
                foreach (string k in port.Known)
                {
                    string p = Environment.ExpandEnvironmentVariables(k);
                    if (Directory.Exists(p)) { Evidence e = Ev(p, 50, "ev_launcher", port.Name); if (e != null) res.Add(e); }
                }
            if (dataRoots == null && skipKnown) return res;
            if (dataRoots == null) dataRoots = new string[] { Environment.GetEnvironmentVariable("LOCALAPPDATA"), Environment.GetEnvironmentVariable("APPDATA") };
            foreach (string r in dataRoots)
            {
                if (string.IsNullOrEmpty(r) || !Directory.Exists(r)) continue;
                string[] subs; try { subs = Directory.GetDirectories(r); } catch { continue; }
                foreach (string d in subs)
                {
                    string name = Path.GetFileName(d);
                    if (!Ports.NameRx.IsMatch(name)) continue;
                    string port = Ports.PortOfText(name);
                    Evidence e = Ev(d, 30, "ev_launcher", port); if (e != null) res.Add(e);
                    foreach (string cp in ConfigPaths(d, 30)) { Evidence c = Ev(cp, 30, "ev_cfg", port); if (c != null) res.Add(c); }
                }
            }
            return res;
        }

        // Layer 3: bounded breadth-first scan on FIXED drives (never network): folders named like a port or like the GTA VI
        // folder, and folders named "mods" that look like one. Backups, system and engine folders are skipped.
        public static List<Evidence> ScanEvidence(string[] startDirs, int timeoutSeconds, Func<bool> cancelled, Action<string, int> report)
        {
            List<Evidence> res = new List<Evidence>();
            Stopwatch sw = Stopwatch.StartNew();
            List<KeyValuePair<string, int>> roots = new List<KeyValuePair<string, int>>();
            if (startDirs != null) { foreach (string s in startDirs) roots.Add(new KeyValuePair<string, int>(s, 6)); }
            else
            {
                List<string> drives = new List<string>();
                foreach (DriveInfo di in DriveInfo.GetDrives()) { try { if (di.DriveType == DriveType.Fixed && di.IsReady) drives.Add(di.RootDirectory.FullName); } catch { } }
                foreach (string dr in drives) foreach (string n in new string[] { "Games", "Jogos", "Game", "Gaming" }) roots.Add(new KeyValuePair<string, int>(Path.Combine(dr, n), 6));
                string up = Environment.GetEnvironmentVariable("USERPROFILE");
                AddRoot(roots, Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments), 4);
                AddRoot(roots, Environment.GetFolderPath(Environment.SpecialFolder.DesktopDirectory), 4);
                if (!string.IsNullOrEmpty(up)) AddRoot(roots, Path.Combine(up, "Downloads"), 4);
                AddRoot(roots, Environment.GetEnvironmentVariable("ProgramFiles"), 3);
                AddRoot(roots, Environment.GetEnvironmentVariable("ProgramFiles(x86)"), 3);
                AddRoot(roots, Environment.GetEnvironmentVariable("LOCALAPPDATA"), 2);
                AddRoot(roots, Environment.GetEnvironmentVariable("APPDATA"), 2);
                foreach (string dr in drives) roots.Add(new KeyValuePair<string, int>(dr, 3));
            }
            HashSet<string> seen = new HashSet<string>();
            int total = Math.Max(1, roots.Count), done = 0;
            foreach (KeyValuePair<string, int> root in roots)
            {
                done++;
                Queue<KeyValuePair<string, int>> q = new Queue<KeyValuePair<string, int>>();
                if (Directory.Exists(root.Key)) q.Enqueue(new KeyValuePair<string, int>(root.Key, 0));
                while (q.Count > 0)
                {
                    if (sw.Elapsed.TotalSeconds > timeoutSeconds || (cancelled != null && cancelled())) return res;
                    KeyValuePair<string, int> it = q.Dequeue(); string dir = it.Key; int depth = it.Value;
                    if (!seen.Add(Norm(dir))) continue;
                    if (report != null) report(dir, Math.Min(99, done * 100 / total));
                    string leaf = Path.GetFileName(dir.TrimEnd('\\'));
                    if (string.Equals(leaf, "mods", StringComparison.OrdinalIgnoreCase))
                    {
                        if (HasHook(dir) || AsiCount(dir) > 0) { Evidence e = Ev(dir, 15, "ev_generic", Ports.PortOfText(dir)); if (e != null) res.Add(e); }
                        continue;
                    }
                    if (depth > 0 && Ports.GtaRx.IsMatch(leaf)) { Evidence e = Ev(dir, 25, "ev_gta", null); if (e != null) res.Add(e); }
                    else if (depth > 0 && Ports.NameRx.IsMatch(leaf)) { Evidence e = Ev(dir, 30, "ev_name", Ports.PortOfText(leaf)); if (e != null) res.Add(e); }
                    if (depth >= root.Value) continue;
                    string[] subs; try { subs = Directory.GetDirectories(dir); } catch { continue; }
                    foreach (string s in subs)
                    {
                        string name = Path.GetFileName(s);
                        if (SkipDir.IsMatch(name) || BackupDir.IsMatch(name) || IsReparse(s)) continue;
                        q.Enqueue(new KeyValuePair<string, int>(s, depth + 1));
                    }
                }
            }
            return res;
        }
        static void AddRoot(List<KeyValuePair<string, int>> l, string p, int depth) { if (!string.IsNullOrEmpty(p)) l.Add(new KeyValuePair<string, int>(p, depth)); }

        // Layer 4: resolve every evidence folder to the folder where mods live, merge by that folder, score, classify.
        public static List<Candidate> Merge(List<Evidence> evidence, Func<bool> cancelled, Action<string, int> report)
        {
            Dictionary<string, Candidate> by = new Dictionary<string, Candidate>();
            Dictionary<string, Dictionary<string, int>> byWhy = new Dictionary<string, Dictionary<string, int>>();
            Dictionary<string, string> cacheMods = new Dictionary<string, string>(); Dictionary<string, bool> cacheHook = new Dictionary<string, bool>();
            int i = 0;
            foreach (Evidence e in evidence)
            {
                if (e == null || string.IsNullOrEmpty(e.Dir)) continue;
                if (cancelled != null && cancelled()) break;
                i++; if (report != null) report(e.Dir, Math.Min(99, i * 100 / Math.Max(1, evidence.Count)));
                string k = Norm(e.Dir); string mods; bool hook;
                if (!cacheMods.TryGetValue(k, out mods)) { mods = ResolveMods(e.Dir, out hook); cacheMods[k] = mods; cacheHook[k] = hook; }
                hook = cacheHook[k];
                if (mods == null) continue;
                if (Under(mods, TempRoots ?? DefaultTemp())) continue;
                string mk = Norm(mods); Candidate c;
                if (!by.TryGetValue(mk, out c))
                {
                    c = new Candidate { ModsPath = mods.TrimEnd('\\'), HasViceHook = hook };
                    by[mk] = c; byWhy[mk] = new Dictionary<string, int>();
                }
                if (c.Port == null && e.Port != null) c.Port = e.Port;
                int old; if (!byWhy[mk].TryGetValue(e.Why, out old) || old < e.Points) byWhy[mk][e.Why] = e.Points;   // same kind of evidence counts once
                if (!c.Why.Contains(e.Why)) c.Why.Add(e.Why);
                if (e.Why == "ev_proc" || e.Why == "ev_hook_loaded") c.Running = true;
            }
            List<Candidate> list = new List<Candidate>();
            foreach (KeyValuePair<string, Candidate> kv in by)
            {
                Candidate c = kv.Value;
                List<int> pts = new List<int>(byWhy[kv.Key].Values); pts.Sort(); pts.Reverse();
                int rest = 0; for (int j = 1; j < pts.Count; j++) rest += pts[j];
                int s = pts[0] + (int)Math.Floor(rest * 0.3);
                if (c.HasViceHook) s += 15;
                if (string.Equals(Path.GetFileName(c.ModsPath), "mods", StringComparison.OrdinalIgnoreCase)) s += 5;
                c.Score = Math.Min(100, s);
                c.Confidence = (c.HasViceHook && (c.Score >= 60 || c.Running)) ? Confidence.Sure : Confidence.Maybe;
                if (!c.Running && Under(c.ModsPath, DownloadRoots ?? DefaultDownloads())) { c.Confidence = Confidence.Maybe; if (c.Score > 59) c.Score = 59; }   // an unpacked archive is not an installed port   // a running game with ViceHook.dll beside it is certain
                string parent = Path.GetDirectoryName(c.ModsPath);
                c.Root = string.Equals(Path.GetFileName(c.ModsPath), "mods", StringComparison.OrdinalIgnoreCase) && parent != null ? parent : c.ModsPath;
                c.Name = c.Port ?? Path.GetFileName(c.Root.TrimEnd('\\'));
                c.Source = c.Running ? "running" : (c.Why.Contains("ev_lnk") || c.Why.Contains("ev_reg") || c.Why.Contains("ev_launcher") || c.Why.Contains("ev_cfg")) ? "shortcut" : "drive";
                c.Installed = File.Exists(Path.Combine(c.ModsPath, "DuskDial.asi"));
                list.Add(c);
            }
            list.Sort(delegate(Candidate a, Candidate b)
            {
                int d = b.Score.CompareTo(a.Score); return d != 0 ? d : string.Compare(a.ModsPath, b.ModsPath, StringComparison.OrdinalIgnoreCase);
            });
            return list;
        }

        // Full pipeline: layers 1-4. cancelled/report are optional.
        public static List<Candidate> Find(DetectOptions o, Func<bool> cancelled, Action<DetectProgress> report)
        {
            if (o == null) o = new DetectOptions();
            TempRoots = o.TempRoots; DownloadRoots = o.DownloadRoots;
            List<Evidence> ev = new List<Evidence>();
            Action<int, string, int> rep = delegate(int layer, string path, int pct) { if (report != null) report(new DetectProgress { Layer = layer, Path = path, Percent = pct }); };
            bool isolated = o.SearchRoots != null || o.Isolated;
            if (!isolated && !o.NoProcessLayer) { rep(1, "", 0); ev.AddRange(ProcessEvidence(6)); }
            if (cancelled != null && cancelled()) return new List<Candidate>();
            rep(2, "", 0);
            if (!isolated) { ev.AddRange(RegistryEvidence(null, null)); ev.AddRange(ShortcutEvidence(null, 400)); }
            if (!o.Isolated || o.ExtraLauncherRoots != null) ev.AddRange(LauncherEvidence(o.ExtraLauncherRoots, o.Isolated));
            if (cancelled != null && cancelled()) return new List<Candidate>();
            if (o.SearchRoots != null || !o.Isolated) ev.AddRange(ScanEvidence(o.SearchRoots, o.ScanSeconds, cancelled, delegate(string p, int pct) { rep(3, p, pct); }));
            ev.RemoveAll(delegate(Evidence e) { return e == null; });
            return Merge(ev, cancelled, delegate(string p, int pct) { rep(4, p, pct); });
        }

        // The picker rules (SPEC 12.4).
        public static PickResult ResolvePicked(string dir)
        {
            PickResult r = new PickResult();
            string d = (dir ?? "").Trim().Trim('"').TrimEnd('\\');
            if (d.Length == 0 || !Directory.Exists(d)) { r.Kind = PickKind.Bad; return r; }
            if (HasHook(d)) { r.Kind = PickKind.ModsFolder; r.Mods = d; r.Root = Path.GetDirectoryName(d) ?? d; return r; }                       // 1
            bool hook; string sub = ResolveMods(d, out hook);
            if (sub != null && hook) { r.Kind = PickKind.ModsSubfolder; r.Mods = sub; r.Root = d; r.Note = sub; return r; }                       // 2
            string leaf = Path.GetFileName(d);
            if (string.Equals(leaf, "mods", StringComparison.OrdinalIgnoreCase) || AsiCount(d) > 0) { r.Kind = PickKind.DecoyMods; r.Mods = d; r.Root = Path.GetDirectoryName(d) ?? d; return r; }   // 4
            if (LooksLikeGame(d)) { r.Kind = PickKind.GameWithoutMods; r.Root = d; return r; }                                                      // 3
            r.Kind = PickKind.Bad; return r;                                                                                                          // 5
        }
        public static bool LooksLikeGame(string d)
        {
            string leaf = Path.GetFileName(d.TrimEnd('\\'));
            if (Ports.NameRx.IsMatch(leaf) || Ports.GtaRx.IsMatch(leaf)) return true;
            try
            {
                foreach (string f in Directory.GetFiles(d, "*.exe"))
                {
                    string n = Path.GetFileNameWithoutExtension(f);
                    foreach (PortDef p in Ports.All) if (p.Proc.IsMatch(n)) return true;
                    if (Ports.GtaRx.IsMatch(n)) return true;
                }
            }
            catch { }
            return false;
        }

        // Running-game check: port process (not launcher) whose exe is inside root, or any process that loaded ViceHook.dll from mods.
        public static List<string> RunningNames(string root, string mods)
        {
            List<string> names = new List<string>();
            string nr = Norm(root ?? ""), nm = Norm(mods ?? "");
            foreach (Process p in SafeProcesses())
            {
                try
                {
                    bool port = false; foreach (PortDef d in Ports.All) if (d.Proc.IsMatch(p.ProcessName)) port = true;
                    if (port && !Regex.IsMatch(p.ProcessName, "launcher", RegexOptions.IgnoreCase))
                    {
                        string exe = null; try { exe = p.MainModule.FileName; } catch { }
                        if (exe != null && nr.Length > 0 && Norm(exe).StartsWith(nr + "\\")) { names.Add(p.ProcessName); continue; }
                        // Suspect keeps data and mods in a parent folder of the engine exe
                        if (exe != null && nm.Length > 0 && Norm(exe).StartsWith(Norm(Path.GetDirectoryName(mods) ?? "") + "\\")) { names.Add(p.ProcessName); continue; }
                    }
                    if (nm.Length > 0)
                        foreach (ProcessModule m in p.Modules)
                            if (string.Equals(m.ModuleName, "ViceHook.dll", StringComparison.OrdinalIgnoreCase) && Norm(Path.GetDirectoryName(m.FileName)) == nm) { names.Add(p.ProcessName); break; }
                }
                catch { }
            }
            return names;
        }
        static Process[] SafeProcesses() { try { return Process.GetProcesses(); } catch { return new Process[0]; } }
    }

    // ------------------------------------------------------------------------------------------ install / uninstall
    public enum FailReason { None, Running, Write, Hash, Cancelled, Other }

    public sealed class OpResult
    {
        public bool Ok; public FailReason Reason; public string Detail; public string Backup; public string Dir; public bool IniCreated; public bool Replaced;
        public List<string> Removed = new List<string>(), Kept = new List<string>(); public bool IniKept;
        public bool Restored; public string RestoredFrom;   // uninstall: the original previous version was put back
    }

    public static class Setup
    {
        public const string AsiName = "DuskDial.asi", IniName = "DuskDial.ini";
        public static bool TestCorruptWrite;   // test-only (--test-corrupt-write): proves the verify-before-replace path refuses a bad copy
        static readonly Regex StampBak = new Regex(@"^DuskDial-\d{8}-\d{6}\.asi\.bak$", RegexOptions.IgnoreCase);

        public static byte[] Resource(string name)
        {
            using (Stream s = Assembly.GetExecutingAssembly().GetManifestResourceStream(name))
            {
                if (s == null) return null;
                using (MemoryStream ms = new MemoryStream()) { s.CopyTo(ms); return ms.ToArray(); }
            }
        }
        public static string Sha256(byte[] data) { using (SHA256 h = SHA256.Create()) return Hex(h.ComputeHash(data)); }
        public static string Sha256File(string path)
        {
            using (SHA256 h = SHA256.Create())
            using (FileStream fs = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete)) return Hex(h.ComputeHash(fs));
        }
        static string Hex(byte[] b) { StringBuilder sb = new StringBuilder(); foreach (byte x in b) sb.Append(x.ToString("x2")); return sb.ToString(); }

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        static extern bool DeleteFileW(string path);
        // Mark-of-the-Web: remove the Zone.Identifier stream (what Unblock-File does).
        public static void Unblock(string file) { try { DeleteFileW(file + ":Zone.Identifier"); } catch { } }

        static bool IsLockError(Exception ex)
        {
            IOException io = ex as IOException; if (io == null) return false;
            int code = Marshal.GetHRForException(io) & 0xFFFF;
            return code == 32 || code == 33;   // sharing / lock violation
        }
        public static bool CanWrite(string dir)
        {
            try { string p = Path.Combine(dir, ".duskdial-write-test-" + Guid.NewGuid().ToString("N")); File.WriteAllText(p, "x"); File.Delete(p); return true; } catch { return false; }
        }

        // steps reported through step(index 0..3, fraction 0..1); cancel is checked between steps; failures roll back.
        public static OpResult Install(string mods, byte[] asi, byte[] ini, bool dryRun, Func<bool> cancelled, Action<int, double> step)
        {
            OpResult r = new OpResult { Dir = mods, Reason = FailReason.None };
            string target = Path.Combine(mods, AsiName), tmp = target + ".new", iniT = Path.Combine(mods, IniName), bak = null;
            Action<int, double> st = delegate(int i, double f) { if (step != null) step(i, f); };
            if (asi == null) { r.Reason = FailReason.Other; r.Detail = "installer has no embedded DuskDial.asi"; return r; }
            string want = Sha256(asi);
            bool existed = File.Exists(target), replaced = false;
            try
            {
                if (dryRun) { for (int i = 0; i < 4; i++) st(i, 1); r.Ok = true; return r; }
                if (!Directory.Exists(mods) || !CanWrite(mods)) { r.Reason = FailReason.Write; r.Detail = "folder not writable: " + mods; return r; }
                // step 0: backup of the current version
                st(0, 0);
                if (existed)
                {
                    bak = Path.Combine(mods, "DuskDial-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".asi.bak");
                    if (File.Exists(bak)) { System.Threading.Thread.Sleep(1000); bak = Path.Combine(mods, "DuskDial-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".asi.bak"); }
                    File.Copy(target, bak);
                }
                st(0, 1);
                if (cancelled != null && cancelled()) { Rollback(tmp, bak, target, replaced, existed); r.Reason = FailReason.Cancelled; return r; }
                // step 1: write a temp file next to the target and verify its hash BEFORE touching the real file
                st(1, 0);
                byte[] toWrite = asi;
                if (TestCorruptWrite) { toWrite = (byte[])asi.Clone(); toWrite[toWrite.Length / 2] ^= 0xFF; }
                File.WriteAllBytes(tmp, toWrite);
                st(1, 1);
                st(2, 0);
                if (Sha256File(tmp) != want) { Rollback(tmp, bak, target, replaced, existed); r.Reason = FailReason.Hash; r.Detail = "temp file hash mismatch"; return r; }
                st(2, 0.5);
                if (cancelled != null && cancelled()) { Rollback(tmp, bak, target, replaced, existed); r.Reason = FailReason.Cancelled; return r; }
                // replace (same volume): the old file stays in place until this succeeds
                if (existed) File.Replace(tmp, target, null); else File.Move(tmp, target);
                replaced = true;
                if (Sha256File(target) != want) { Rollback(tmp, bak, target, replaced, existed); r.Reason = FailReason.Hash; r.Detail = "installed file hash mismatch"; return r; }
                r.Replaced = true;
                st(2, 1);
                // settings are only created when missing, never overwritten
                if (!File.Exists(iniT) && ini != null) { File.WriteAllBytes(iniT, ini); r.IniCreated = true; } else r.IniKept = File.Exists(iniT);
                // step 3: let Windows trust the file
                st(3, 0); Unblock(target); if (File.Exists(iniT)) Unblock(iniT); st(3, 1);
                r.Backup = bak; r.Ok = true;
                PruneBackups(mods, 3);
                return r;
            }
            catch (Exception ex)
            {
                try { Rollback(tmp, bak, target, replaced, existed); } catch { }
                r.Ok = false; r.Detail = ex.GetType().Name + ": " + ex.Message;
                r.Reason = IsLockError(ex) ? FailReason.Running : (ex is UnauthorizedAccessException ? FailReason.Write : FailReason.Other);
                if (ex is UnauthorizedAccessException && File.Exists(target)) r.Reason = FailReason.Running;   // read-only/locked existing file looks the same
                return r;
            }
        }
        static void Rollback(string tmp, string bak, string target, bool replaced, bool existed)
        {
            try { if (File.Exists(tmp)) File.Delete(tmp); } catch { }
            if (replaced)
            {
                try { if (existed && bak != null && File.Exists(bak)) File.Copy(bak, target, true); else if (!existed) File.Delete(target); } catch { }
            }
            // the backup of a swap that never happened is clutter; after a restore it is a duplicate too
            try { if (bak != null && File.Exists(bak)) File.Delete(bak); } catch { }
        }
        // Keeps the newest `keep` timestamped backups PLUS the original (oldest backup that is not a DuskDial build):
        // that one is what an uninstall puts back, so it must survive the rotation.
        public static void PruneBackups(string dir, int keep)
        {
            try
            {
                List<string> baks = StampedBackups(dir);   // oldest first
                string original = FindOriginal(dir);
                int removable = baks.Count - keep;
                for (int i = 0; i < baks.Count && removable > 0; i++)
                {
                    if (original != null && string.Equals(baks[i], original, StringComparison.OrdinalIgnoreCase)) continue;
                    try { File.Delete(baks[i]); removable--; } catch { }
                }
            }
            catch { }
        }
        static List<string> StampedBackups(string dir)   // oldest first
        {
            List<string> baks = new List<string>();
            foreach (string f in Directory.GetFiles(dir)) if (StampBak.IsMatch(Path.GetFileName(f))) baks.Add(f);
            baks.Sort(StringComparer.OrdinalIgnoreCase);
            return baks;
        }
        // A DuskDial build = same bytes as the embedded asi, or it carries the plugin's own name marker.
        public static bool IsDuskDialBuild(string file)
        {
            try
            {
                byte[] b = File.ReadAllBytes(file);
                byte[] emb = Resource(AsiName);
                if (emb != null && Sha256(b) == Sha256(emb)) return true;
                byte[] ascii = Encoding.ASCII.GetBytes("DuskDial"), wide = Encoding.Unicode.GetBytes("DuskDial");
                return IndexOf(b, ascii) >= 0 || IndexOf(b, wide) >= 0;
            }
            catch { return true; }   // unreadable: never treat it as an original to restore
        }
        static int IndexOf(byte[] hay, byte[] needle)
        {
            for (int i = 0; i + needle.Length <= hay.Length; i++)
            {
                int j = 0; while (j < needle.Length && hay[i + j] == needle[j]) j++;
                if (j == needle.Length) return i;
            }
            return -1;
        }
        // The original previous version: the OLDEST backup (legacy DuskDial.asi.bak first, then timestamped), only if it is
        // not itself a DuskDial build. Null = nothing to restore.
        public static string FindOriginal(string dir)
        {
            try
            {
                string oldest = null;
                string legacy = Path.Combine(dir, AsiName + ".bak");
                if (File.Exists(legacy)) oldest = legacy;
                else { List<string> baks = StampedBackups(dir); if (baks.Count > 0) oldest = baks[0]; }
                if (oldest == null || IsDuskDialBuild(oldest)) return null;
                return oldest;
            }
            catch { return null; }
        }
        public static List<string> UninstallItems(string dir)
        {
            List<string> l = new List<string>();
            foreach (string n in new string[] { AsiName, AsiName + ".new", "DuskDial.default.ini" })
            { string p = Path.Combine(dir, n); if (File.Exists(p)) l.Add(p); }
            string upd = Path.Combine(dir, "DuskDial.update"); if (Directory.Exists(upd)) l.Add(upd);
            try { foreach (string f in Directory.GetFiles(dir)) if (Path.GetFileName(f).StartsWith("DuskDial.asi.old", StringComparison.OrdinalIgnoreCase)) l.Add(f); } catch { }
            return l;
        }
        public static List<string> BackupItems(string dir)
        {
            List<string> l = new List<string>();
            string legacy = Path.Combine(dir, AsiName + ".bak"); if (File.Exists(legacy)) l.Add(legacy);
            string upd = Path.Combine(dir, "DuskDial.backup"); if (Directory.Exists(upd)) l.Add(upd);
            try { foreach (string f in Directory.GetFiles(dir)) if (StampBak.IsMatch(Path.GetFileName(f))) l.Add(f); } catch { }
            return l;
        }
        public static OpResult Uninstall(string mods, bool removeIni, bool removeBackups, bool dryRun)
        {
            // (1) If the original previous version exists (see FindOriginal) it is put back as DuskDial.asi through a verified
            // temp file + atomic replace; on any failure the DuskDial build is put back and nothing else is touched.
            // (2) DuskDial's own leftovers are removed. (3) After a restore the DuskDial backups are redundant and removed;
            // without a restore backups are kept unless removeBackups. DuskDial.ini is kept unless removeIni.
            OpResult r = new OpResult { Dir = mods };
            string target = Path.Combine(mods, AsiName), tmp = target + ".restore", swap = target + ".old-restore";
            try
            {
                string original = File.Exists(target) ? FindOriginal(mods) : null;
                bool restore = original != null;
                if (restore && !dryRun)
                {
                    string want = Sha256File(original);
                    File.Copy(original, tmp, true);
                    if (Sha256File(tmp) != want) { try { File.Delete(tmp); } catch { } r.Reason = FailReason.Hash; r.Detail = "restore copy hash mismatch"; return r; }
                    File.Replace(tmp, target, swap);   // throws (target untouched) when locked or read-only
                    if (Sha256File(target) != want)
                    {
                        try { File.Copy(swap, target, true); } catch { }
                        try { File.Delete(swap); } catch { }
                        r.Reason = FailReason.Hash; r.Detail = "restored file hash mismatch"; return r;
                    }
                    try { File.Delete(swap); } catch { }
                }
                if (restore) { r.Restored = true; r.RestoredFrom = original; }
                List<string> items = UninstallItems(mods);
                if (restore) items.RemoveAll(delegate(string p) { return string.Equals(p, target, StringComparison.OrdinalIgnoreCase); });   // the restored original stays
                string ini = Path.Combine(mods, IniName);
                List<string> backups = BackupItems(mods);
                if (removeBackups || restore) items.AddRange(backups); else r.Kept.AddRange(backups);
                if (File.Exists(ini)) { if (removeIni) items.Add(ini); else { r.Kept.Add(ini); r.IniKept = true; } }
                foreach (string p in items)
                {
                    if (!dryRun) { if (Directory.Exists(p)) Directory.Delete(p, true); else File.Delete(p); }
                    r.Removed.Add(p);
                }
                r.Ok = true;
            }
            catch (Exception ex)
            {
                try { if (File.Exists(tmp)) File.Delete(tmp); } catch { }
                r.Ok = false; r.Restored = false; r.Detail = ex.GetType().Name + ": " + ex.Message;
                r.Reason = IsLockError(ex) || ex is UnauthorizedAccessException ? FailReason.Running : FailReason.Other;
            }
            return r;
        }
    }
}
