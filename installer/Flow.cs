// Installer flow: the state machine behind the window (SPEC sections 6, 12, 13.9). Talks to the engine (Detector / Setup),
// runs search / install on worker threads, and publishes Views to the Scene. All UI state is touched on the UI thread only:
// workers write plain fields under `sync` and Poll() (called every frame) picks them up.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;
using System.Windows.Forms;

namespace DuskDial.Setup
{
    public sealed class Game
    {
        public string Name, Root, Mods; public bool Vh, Installed, Sure, Missing;
        public OpResult Result;
    }

    public sealed partial class Flow
    {
        public readonly Scene Scene = new Scene();
        public Action CloseApp, Minimize;
        public string Screen = "welcome";
        readonly Options opt; readonly object sync = new object();
        readonly bool demo;
        // ---- state
        List<Game> games = new List<Game>(); HashSet<int> sel = new HashSet<int>();
        List<Game> uGames = new List<Game>(); HashSet<int> uSel = new HashSet<int>();
        bool wipe, orig = true, singleAuto, subNote, stopDlg, pickBadDecoy;
        string pickFor = "game", pickBack = "welcome"; Game pendingMods, decoy;
        FailReason errReason = FailReason.None; string errDetail, errPath;
        List<Game> installList = new List<Game>(); bool restoredAny; List<string> keptNames = new List<string>();
        const string Key = "Page Up";
        public string Lang { get { return S.Lang; } }

        public Flow(Options o, bool demoMode) { opt = o; demo = demoMode; Scene.Lang = S.Lang; Scene.Version = "v" + Version.Text; Scene.OnLang = SetLang; Scene.OnMin = delegate { if (Minimize != null) Minimize(); }; Scene.OnClose = RequestClose; }

        public void Start(bool uninstall) { Go(uninstall ? "u_search" : "welcome"); }
        public void SetLang(string l)
        {
            if (l != "pt" && l != "en") return; S.Lang = l; Scene.Lang = l; Refresh();
        }
        // ---- test hooks (--ui-closetest): the same paths a real click takes
        public bool StopShown { get { return stopDlg; } }
        public void TestBegin(string mods)
        {
            Game g = new Game { Name = "Test", Root = Path.GetDirectoryName(mods), Mods = mods, Vh = true, Installed = false, Sure = true };
            games.Clear(); games.Add(g); sel.Clear(); sel.Add(0); Go("confirm"); BeginInstall(Selected());
        }
        public void TestStop() { StopChosen(); }
        void StopChosen() { Tr("STOP chosen"); instCancel = true; stopping = true; stopDlg = false; Scene.Rewind = !Env.Reduced; Scene.Hero.Rewind = !Env.Reduced; Scene.InstallTarget = 0; if (!Env.Reduced) Scene.Hero.Vel = 0; Refresh(); }   // bar and needle sweep back to 0 while the rollback runs (reduced motion: they stay still)
        public void RequestClose()
        {
            Tr("RequestClose screen=" + Screen + " stopDlg=" + stopDlg);
            if (Screen == "install" && stopping) return;   // already undoing: nothing to ask again
            if (Screen == "install") { if (!stopDlg) { stopDlg = true; Refresh(); Scene.FocusId = "x-keep"; } return; }
            if (CloseApp != null) CloseApp();
        }
        public static readonly List<string> Trace = new List<string>(); static readonly System.Diagnostics.Stopwatch traceClock = System.Diagnostics.Stopwatch.StartNew();
        public static string TraceFile;   // --trace <file>: every Tr line is also appended here (real launches; no personal data is ever traced)
        public static void Tr(string s) { string line = traceClock.ElapsedMilliseconds.ToString().PadLeft(6) + " ms  " + s; lock (Trace) { Trace.Add(line); if (TraceFile != null) { try { System.IO.File.AppendAllText(TraceFile, line + "\r\n"); } catch { } } } }
        bool stopping;   // "Parar e desfazer" was chosen: the engine is rolling back; the Install screen says so, ignores further close requests and leaves as soon as the engine is done
        void Go(string s)
        {
            openMsg = null;
            if (s != "install") { stopping = false; BPairs.FreezeSpin = false; Scene.Rewind = false; Scene.Hero.Rewind = false; }
            Tr("view -> " + s + " (was " + Screen + ", stopDlg=" + stopDlg + ", engineStarted=" + (instThread != null) + ", instDone=" + instDone + ", instCancel=" + instCancel + ")");
            Screen = s; stopDlg = false;
            View v = Build(s); Scene.SetView(v, true);
            if (!demo) OnEnter(s);
        }
        void Refresh() { View v = Build(Screen); Scene.SetView(v, false); }

        // ================================================================== workers
        // ---- search
        Thread searchThread; volatile bool searchCancel, searchDone; List<Candidate> searchResult; int sLayer, sPct; string sPath = ""; int searchT0, lastLi = -1, lastHintT; string lastHintPath = "";
        bool searchForUninstall;
        void StartSearch(bool forUninstall)
        {
            searchForUninstall = forUninstall; searchCancel = false; searchDone = false; searchResult = null; sLayer = 1; sPct = 0; sPath = ""; searchT0 = Environment.TickCount; lastLi = -1; lastHintPath = "";
            Scene.SearchTarget = 0;
            DetectOptions d = new DetectOptions(); d.Isolated = opt.Isolated;
            if (opt.SearchRoots.Count > 0) d.SearchRoots = opt.SearchRoots.ToArray();
            if (opt.LauncherRoots.Count > 0) d.ExtraLauncherRoots = opt.LauncherRoots.ToArray();
            searchThread = new Thread(delegate()
            {
                List<Candidate> res;
                try { res = Detector.Find(d, delegate { return searchCancel; }, delegate(DetectProgress p) { lock (sync) { sLayer = p.Layer; sPct = p.Percent; if (!string.IsNullOrEmpty(p.Path)) sPath = p.Path; } }); }
                catch { res = new List<Candidate>(); }
                lock (sync) { searchResult = res; }
                searchDone = true;
            });
            searchThread.IsBackground = true; searchThread.Start();
        }
        // ---- running-game check
        Thread runThread; volatile bool runDone; List<string> runNames; int lastRunCheck; List<Game> runFor; string runPurpose;
        void StartRunCheck(List<Game> gs, string purpose)
        {
            runDone = false; runNames = null; runFor = gs; runPurpose = purpose; lastRunCheck = Environment.TickCount;
            List<Game> copy = new List<Game>(gs);
            runThread = new Thread(delegate()
            {
                List<string> all = new List<string>();
                try { foreach (Game g in copy) all.AddRange(Detector.RunningNames(g.Root, g.Mods)); } catch { }
                runNames = all; runDone = true;
            });
            runThread.IsBackground = true; runThread.Start();
        }
        // ---- install
        Thread instThread; volatile bool instDone, instCancel; int instT0; int iGame, iStep; double iFrac; bool instCancelled; List<Game> instRun;
        void StartInstall(List<Game> list)
        {
            installList = list; instRun = list; instDone = false; instCancel = false; instCancelled = false; iGame = 0; iStep = 0; iFrac = 0; instT0 = Environment.TickCount; lastGi = -1; lastSt = -1;
            Scene.InstallTarget = 0; foreach (Game g in list) g.Result = null;
            byte[] asi = Setup.Resource("DuskDial.asi"), ini = Setup.Resource("DuskDial.ini");
            int slow = opt.Isolated ? opt.TestSlow : 0;   // test-only (--test-slow-engine <ms>): honoured ONLY together with --isolated, so a normal run can never be slowed down
            Tr("engine start");
            instThread = new Thread(delegate()
            {
                for (int i = 0; i < list.Count; i++)
                {
                    lock (sync) { iGame = i; iStep = 0; iFrac = 0; }
                    int gi = i;
                    OpResult r;
                    try { r = Setup.Install(list[i].Mods, asi, ini, false, delegate { return instCancel; }, delegate(int s, double f) { lock (sync) { iGame = gi; iStep = s; iFrac = f; } if (slow > 0) Thread.Sleep(slow); }); }
                    catch (Exception ex) { r = new OpResult { Ok = false, Reason = FailReason.Other, Detail = ex.GetType().Name + ": " + ex.Message }; }
                    list[i].Result = r;
                    if (r.Reason == FailReason.Cancelled) { instCancelled = true; break; }
                }
                instDone = true; Tr("engine end cancelled=" + instCancelled);
            });
            instThread.IsBackground = true; instThread.Start();
        }
        int lastGi = -1, lastSt = -1;
        // ---- uninstall
        Thread unThread; volatile bool unDone; List<Game> unRun;
        void StartUninstall(List<Game> list)
        {
            unDone = false; unRun = list; restoredAny = false; keptNames.Clear();
            bool w = wipe;
            unThread = new Thread(delegate()
            {
                foreach (Game g in list)
                {
                    OpResult r;
                    try { r = Setup.Uninstall(g.Mods, w, w, false); }
                    catch (Exception ex) { r = new OpResult { Ok = false, Reason = FailReason.Other, Detail = ex.GetType().Name + ": " + ex.Message }; }
                    g.Result = r;
                }
                unDone = true;
            });
            unThread.IsBackground = true; unThread.Start();
        }

        // ================================================================== per-frame work
        // returns true while a worker is active (the canvas keeps its timer running)
        public bool Poll()
        {
            if (demo) return false;
            int now = Environment.TickCount;
            if (Screen == "search" || Screen == "u_search")
            {
                int layer, pct; string path; lock (sync) { layer = sLayer; pct = sPct; path = sPath; }
                float target = searchDone ? 100 : Math.Min(97, (layer - 1) * 25 + Math.Max(0, Math.Min(100, pct)) * .25f);
                Scene.SearchTarget = target;
                int li = Math.Min(3, (int)(Scene.Disp("search") / 25));
                if (li != lastLi) { lastLi = li; Refresh(); }
                if (now - lastHintT > 100 && path != lastHintPath) { lastHintT = now; lastHintPath = path; Scene.UpdateHint(SearchHint(path)); }
                if (searchDone && now - searchT0 >= 900 && Scene.Disp("search") >= 98.5f) FinishSearch();
                return true;
            }
            if (checking && Screen == "install")
            {   // scanning for a running game: nothing is written yet; Stop just goes back to Confirm
                if (instCancel) { checking = false; instCancel = false; stopping = false; runDone = false; Go("confirm"); return true; }
                if (runDone) { runDone = false; OnRunChecked(); }
                return true;
            }
            if (Screen == "install")
            {
                int n = Math.Max(1, installList.Count);
                lock (sync) { double overall = ((double)iGame + (iStep + iFrac) / 4.0) / n * 100.0; if (!instDone && !stopping) Scene.InstallTarget = (float)Math.Min(96, overall); }
                if (instDone && !stopping) Scene.InstallTarget = 100;
                float d = Scene.Disp("install"); float seg = 100f / n; int gi = Math.Min(n - 1, (int)(d / seg)); int st = Math.Min(3, (int)(((d % seg) / seg) * 4)); if (d >= 99.5f) { gi = n - 1; st = 3; }
                if (gi != lastGi || st != lastSt) { lastGi = gi; lastSt = st; Refresh(); }
                if (instDone && stopping) FinishInstall();
                else if (instDone && (now - instT0 >= 1500) && (instCancelled || d >= 99f)) FinishInstall();
                return true;
            }
            if (Screen == "pre_run" || checking)
            {
                if (runDone) { runDone = false; OnRunChecked(); }
                else if (Screen == "pre_run" && runThread != null && !runThread.IsAlive && now - lastRunCheck > 1000) StartRunCheck(runFor, runPurpose);
                return true;
            }
            if (working) { if (unDone) { unDone = false; working = false; FinishUninstall(); } return true; }
            return false;
        }
        bool checking, working;

        List<HintRun> SearchHint(string path)
        {
            List<HintRun> h = new List<HintRun>(); h.Add(new HintRun(S.T("looking") + " ", false, null));
            HintRun m = new HintRun(path ?? "", false, null); m.Mono = true; h.Add(m); return h;
        }

        // ---------------------------------------------------------------- search finished
        void FinishSearch()
        {
            List<Candidate> res; lock (sync) { res = searchResult ?? new List<Candidate>(); }
            searchDone = false;
            if (searchCancel) return;
            if (searchForUninstall)
            {
                uGames.Clear(); uSel.Clear();
                foreach (Candidate c in res) if (c.Installed && c.ModsPath != null) uGames.Add(FromCandidate(c));
                uSel.Clear(); if (uGames.Count > 0) uSel.Add(0);
                if (uGames.Count == 0) Go("u_none"); else if (uGames.Count == 1) { orig = Setup.FindOriginal(uGames[0].Mods) != null; Go("u_confirm"); } else Go("u_pick");
                return;
            }
            games.Clear(); sel.Clear(); singleAuto = false; subNote = false; showOthers = false;
            List<Candidate> withMods = res.FindAll(delegate(Candidate c) { return c.ModsPath != null; });
            if (res.Count == 0) { pickFor = "game"; pickBack = "welcome"; Go("none_ask"); return; }
            if (withMods.Count == 0) { Candidate c0 = res[0]; pendingMods = FromCandidate(c0); games.Add(pendingMods); pickFor = "mods"; pickBack = "mods_ask"; Go("mods_ask"); return; }
            foreach (Candidate c in withMods) games.Add(FromCandidate(c));
            if (games.Count == 1 && games[0].Sure && games[0].Vh) { sel.Add(0); singleAuto = true; Go("confirm"); return; }
            for (int i = 0; i < games.Count; i++) if (games[i].Sure && games[i].Vh) { sel.Add(i); break; }
            Go("choose");
        }
        static Game FromCandidate(Candidate c)
        {
            return new Game { Name = c.Name, Root = c.Root, Mods = c.ModsPath, Vh = c.HasViceHook, Installed = c.Installed, Sure = c.Confidence == Confidence.Sure };
        }

        // ---------------------------------------------------------------- install flow
        void BeginInstall(List<Game> list)
        {
            // the Install screen opens at once (the "is the game running" scan can take seconds); closing in this phase already shows the stop dialog
            stopping = false; Scene.Rewind = false; Scene.Hero.Rewind = false; installList = list; pendingList = list; instRun = list; instCancel = false; instCancelled = false; instDone = false; iGame = 0; iStep = 0; iFrac = 0; instT0 = Environment.TickCount; lastGi = -1; lastSt = -1;
            Scene.InstallTarget = 3; checking = true; StartRunCheck(list, "install"); Go("install");
        }
        List<Game> pendingList;
        void OnRunChecked()
        {
            checking = false; List<string> names = runNames ?? new List<string>();
            if (runPurpose == "uninstall") { if (names.Count > 0) { Go("u_run"); } else { working = true; Refresh(); StartUninstall(unRun); } return; }
            if (names.Count > 0) { if (Screen != "pre_run") Go("pre_run"); else Refresh(); return; }
            if (Screen != "install") Go("install"); StartInstall(runFor);
        }
        void OnEnter(string s)
        {
            if (s == "search") StartSearch(false);
            else if (s == "u_search") StartSearch(true);
        }
        void FinishInstall()
        {
            Tr("FinishInstall cancelled=" + instCancelled);
            instDone = false;
            if (instCancelled) { Go("welcome"); return; }
            bool all = true, any = false; Game firstFail = null;
            foreach (Game g in installList) { bool ok = g.Result != null && g.Result.Ok; all &= ok; any |= ok; if (!ok && firstFail == null) firstFail = g; }
            if (all) { Go("success"); return; }
            if (any) { Go("partial"); return; }
            SetError(firstFail);
        }
        void SetError(Game g)
        {
            errReason = g != null && g.Result != null ? g.Result.Reason : FailReason.Other; errDetail = g != null && g.Result != null ? g.Result.Detail : null; errPath = g != null ? g.Mods : null;
            Go(errReason == FailReason.Running ? "e_run" : errReason == FailReason.Hash ? "e_hash" : errReason == FailReason.Write ? "e_write" : "e_generic");
        }
        void Retry()
        {
            List<Game> list = new List<Game>();
            if (Screen == "partial") { foreach (Game g in installList) if (g.Result == null || !g.Result.Ok) list.Add(g); }
            else list.AddRange(installList);
            if (list.Count == 0) return; BeginInstall(list);
        }
        void FinishUninstall()
        {
            restoredAny = false; keptNames.Clear(); Game fail = null;
            foreach (Game g in unRun)
            {
                if (g.Result == null || !g.Result.Ok) { if (fail == null) fail = g; continue; }
                if (g.Result.Restored) restoredAny = true;
                foreach (string k in g.Result.Kept) { string n = Path.GetFileName(k); string nn = n.StartsWith("DuskDial-", StringComparison.OrdinalIgnoreCase) || n.EndsWith(".bak", StringComparison.OrdinalIgnoreCase) || n.Equals("DuskDial.backup", StringComparison.OrdinalIgnoreCase) ? "DuskDial-*.asi.bak" : n; if (!keptNames.Contains(nn)) keptNames.Add(nn); }
            }
            if (fail != null) { errReason = fail.Result != null ? fail.Result.Reason : FailReason.Other; errDetail = fail.Result != null ? fail.Result.Detail : null; errPath = fail.Mods; Go(errReason == FailReason.Running ? "u_run" : "u_fail"); return; }
            orig = restoredAny; Go("u_done");
        }

        // ---------------------------------------------------------------- folder picker
        void PickFolder()
        {
            using (FolderBrowserDialog d = new FolderBrowserDialog())
            {
                d.Description = S.T(pickFor == "mods" ? "dlg_mods" : "dlg_game"); d.ShowNewFolderButton = false;
                if (lastPicked != null && Directory.Exists(lastPicked)) d.SelectedPath = lastPicked;
                if (d.ShowDialog() != DialogResult.OK) return;
                lastPicked = d.SelectedPath; OnPicked(d.SelectedPath);
            }
        }
        string lastPicked;
        void OnPicked(string path)
        {
            PickResult r = Detector.ResolvePicked(path);
            if (Screen == "u_none" || Screen == "u_pick")
            {
                string mods = r.Mods ?? path; if (r.Kind == PickKind.Bad || r.Kind == PickKind.GameWithoutMods || !File.Exists(Path.Combine(mods, Setup.AsiName))) { Go("u_none"); return; }
                Game ug = new Game { Name = NameOf(r.Root ?? path), Root = r.Root ?? path, Mods = mods, Vh = Detector.HasHook(mods), Installed = true, Sure = true };
                uGames.Clear(); uGames.Add(ug); uSel.Clear(); uSel.Add(0); orig = Setup.FindOriginal(mods) != null; Go("u_confirm"); return;
            }
            if (pickFor == "mods" && pendingMods != null)
            {
                if (r.Kind == PickKind.ModsFolder || r.Kind == PickKind.ModsSubfolder) { pendingMods.Mods = r.Mods; pendingMods.Vh = true; AcceptPicked(pendingMods, r.Kind == PickKind.ModsSubfolder); return; }
                if (r.Kind == PickKind.DecoyMods) { pickBadDecoy = true; decoy = new Game { Name = pendingMods.Name, Root = pendingMods.Root, Mods = r.Mods, Vh = false, Sure = true }; pickBack = "mods_ask"; Go("pick_bad"); return; }
                pickBadDecoy = false; pickBack = "mods_ask"; Go("pick_bad"); return;
            }
            switch (r.Kind)
            {
                case PickKind.ModsFolder: case PickKind.ModsSubfolder:
                    AcceptPicked(new Game { Name = NameOf(r.Root), Root = r.Root, Mods = r.Mods, Vh = true, Installed = File.Exists(Path.Combine(r.Mods, Setup.AsiName)), Sure = true }, r.Kind == PickKind.ModsSubfolder); break;
                case PickKind.GameWithoutMods:
                    pendingMods = new Game { Name = NameOf(r.Root), Root = r.Root, Sure = true }; games.Clear(); games.Add(pendingMods); sel.Clear(); pickFor = "mods"; pickBack = "mods_ask"; Go("mods_ask"); break;
                case PickKind.DecoyMods:
                    pickBadDecoy = true; decoy = new Game { Name = NameOf(r.Root), Root = r.Root, Mods = r.Mods, Vh = false, Installed = File.Exists(Path.Combine(r.Mods, Setup.AsiName)), Sure = true }; pickBack = Screen == "pick_bad" ? pickBack : Screen; Go("pick_bad"); break;
                default: pickBadDecoy = false; if (Screen != "pick_bad") pickBack = Screen; Go("pick_bad"); break;
            }
        }
        static string NameOf(string root) { string n = Path.GetFileName((root ?? "").TrimEnd('\\')); return string.IsNullOrEmpty(n) ? S.T("unnamed") : n; }
        void AcceptPicked(Game g, bool subfolder)
        {
            int idx = games.FindIndex(delegate(Game x) { return string.Equals(x.Mods, g.Mods, StringComparison.OrdinalIgnoreCase); });
            if (idx < 0) { games.Add(g); idx = games.Count - 1; } else games[idx].Vh = true;
            sel.Clear(); sel.Add(idx); subNote = subfolder; singleAuto = false; Go("confirm");
        }

        // ---------------------------------------------------------------- details for "Copiar detalhes"
        string Details()
        {
            StringBuilder b = new StringBuilder();
            b.AppendLine("DuskDial Setup " + Version.Text); b.AppendLine("Windows " + Environment.OSVersion.Version); b.AppendLine("Screen: " + Screen);
            b.AppendLine("Reason: " + errReason); if (errDetail != null) b.AppendLine("Detail: " + errDetail); if (errPath != null) b.AppendLine("Folder: " + errPath);
            foreach (Game g in installList) { b.Append("Game: " + g.Name + " | " + g.Mods + " | "); b.AppendLine(g.Result == null ? "no result" : g.Result.Ok ? "ok" : g.Result.Reason + " " + g.Result.Detail); }
            return b.ToString();
        }
        // ---- unexpected exception: never the red cross. Sanitised text goes to the --log file and to the generic error screen (with "Copiar detalhes").
        bool faulted;
        public static string Sanitize(string s)
        {
            if (s == null) return null;
            foreach (string v in new string[] { Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), Environment.UserName, Environment.MachineName }) if (!string.IsNullOrEmpty(v) && v.Length > 2) s = s.Replace(v, "<user>");
            return s;
        }
        public void Fault(Exception ex)
        {
            string txt = Sanitize(ex.GetType().FullName + ": " + ex.Message + Environment.NewLine + ex.StackTrace);
            try { if (opt.Log != null) File.AppendAllText(opt.Log, "UNEXPECTED EXCEPTION" + Environment.NewLine + txt + Environment.NewLine, new UTF8Encoding(false)); } catch { }
            if (faulted) return; faulted = true;
            try { errReason = FailReason.Other; errDetail = txt; errPath = null; instThread = null; checking = false; working = false; Go("e_generic"); } catch { }
            faulted = false;
        }
        void CopyDetails() { try { Clipboard.SetText(Details()); Scene.Announce = S.T("copied"); copiedAt = Environment.TickCount; } catch { } }
        int copiedAt;
        // "Abrir pasta": explorer.exe with the quoted path. Missing folder = a clear message. Test hook (--test-open-folder-log <file>, honoured only with --isolated): writes the resolved path and the result instead of starting explorer.
        string openMsg;   // visible one-line message under the success list (folder missing)
        void OpenFolder(string p)
        {
            string res; string args = "\"" + p + "\"";
            try
            {
                if (string.IsNullOrEmpty(p) || !Directory.Exists(p)) { res = "missing"; Scene.Announce = S.T("nofolder"); openMsg = S.T("nofolder"); }
                else if (opt.OpenLog != null && opt.Isolated) res = "ok(test: explorer not started)";
                else { Process.Start("explorer.exe", args); res = "ok"; }
            }
            catch (Exception ex) { res = "failed: " + ex.GetType().Name; Scene.Announce = S.T("nofolder"); openMsg = S.T("nofolder"); }
            Refresh();
            Tr("open folder: path=[" + p + "] args=[" + args + "] result=" + res);
            if (opt.OpenLog != null && opt.Isolated) { try { File.AppendAllText(opt.OpenLog, "path=" + p + "\r\nargs=" + args + "\r\nresult=" + res + "\r\n", new UTF8Encoding(false)); } catch { } }
        }
        public void TestOpenFolder(string p) { OpenFolder(p); }
    }
}
