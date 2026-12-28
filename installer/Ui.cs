// Window entry points: the real window, plus two headless helpers for the review loop:
//   --ui-shots <dir> [--scale 1|1.25|1.5|2] [--lang pt|en] [--state <name>] [--hc] [--reduced]   renders every screen/sub-state to PNG
//   --ui-audit [--log <file>]                                                                    layout assertions of SPEC 13.14 on every screen, both languages
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Text;
using System.Windows.Forms;

namespace DuskDial.Setup
{
    public static class Ui
    {
        public static int Run(Options o)
        {
            Application.SetUnhandledExceptionMode(UnhandledExceptionMode.CatchException);   // must run BEFORE any control or window handle exists
            bool uiMode = o.UiAudit || o.UiShots != null || o.UiFrames != null || o.UiKeys != null || o.UiStates != null || o.UiHover != null || o.UiWindow != null || o.UiCloseTest != null || o.UiIcons != null;
            Env.TestMode = o.Isolated || o.TestOffscreen || uiMode;
            Env.AllowOverrides = Env.TestMode;   // --hc / --reduced only count in test runs; a plain "--hc" on a normal launch is ignored (real HC follows the Windows flag)
            Env.Offscreen = o.UiWindow != null || o.UiCloseTest != null || (o.TestOffscreen && Env.TestMode);   // window-capture and close tests are ALWAYS offscreen
            Flow.TraceFile = o.Trace ?? (uiMode ? null : o.Log);   // real launch: the HC decision line goes to --trace and/or --log Flow.Tr("start pid=" + System.Diagnostics.Process.GetCurrentProcess().Id);
            Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false);
            if (o.NoPalms) Hero.Palms = false; else if (o.Palms) Hero.Palms = true; Env.OverrideHC = o.Hc && Env.AllowOverrides; Env.OverrideReduced = o.Reduced && Env.AllowOverrides; Env.Refresh();
            if (o.OpenNow != null && o.Isolated) { Flow fo = new Flow(o, true); fo.TestOpenFolder(o.OpenNow); return 0; }   // headless proof of "Abrir pasta" (writes to --test-open-folder-log, never starts explorer)
            if (o.UiAudit) return Audit(o);
            if (o.UiShots != null) return Shots(o);
            if (o.UiFrames != null) return Frames(o);
            if (o.UiKeys != null) return Keys(o);
            if (o.UiStates != null) return States(o);
            if (o.UiHover != null) return Hover(o);
            if (o.UiWindow != null) return WindowShot(o);
            if (o.UiCloseTest != null) return CloseTest(o);
            if (o.UiIcons != null) return Icons(o);
            bool first; System.Threading.Mutex one = new System.Threading.Mutex(true, Env.TestMode ? @"Local\DuskDial-Setup-window-TEST-" + System.Diagnostics.Process.GetCurrentProcess().Id : @"Local\DuskDial-Setup-window", out first);   // a test window never captures a person's launch (and vice versa)
            if (!first) { FocusRunning(); return 0; }   // one window at a time: bring the first one forward and leave
            Flow f = new Flow(o, false); MainForm form = new MainForm(f); f.Start(o.Uninstall);
            Application.ThreadException += delegate(object s, System.Threading.ThreadExceptionEventArgs ev) { f.Fault(ev.Exception); };
            AppDomain.CurrentDomain.UnhandledException += delegate(object s, UnhandledExceptionEventArgs ev) { Exception ex = ev.ExceptionObject as Exception; if (ex != null && o.Log != null) { try { File.AppendAllText(o.Log, "UNHANDLED EXCEPTION" + Environment.NewLine + Flow.Sanitize(ex.ToString()) + Environment.NewLine, new UTF8Encoding(false)); } catch { } } };
            Application.Run(form); GC.KeepAlive(one); return 0;
        }
        [System.Runtime.InteropServices.DllImport("user32.dll", CharSet = System.Runtime.InteropServices.CharSet.Unicode)] static extern IntPtr FindWindow(string cls, string title);
        [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr h);
        [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool ShowWindow(IntPtr h, int cmd);
        static void FocusRunning()
        {
            foreach (string l in new string[] { "pt", "en" })
            {
                string old = S.Lang; S.Lang = l; IntPtr h = FindWindow(null, S.T("app")); S.Lang = old;
                if (h != IntPtr.Zero) { ShowWindow(h, 9); SetForegroundWindow(h); return; }
            }
        }

        static string[] Langs(Options o) { return o.Lang == "pt" || o.Lang == "en" ? new string[] { o.Lang } : new string[] { "pt", "en" }; }
        static Flow Prepared(Options o, string state)
        {
            Flow f = new Flow(o, true); f.Scene.NativeFrame = Env.HC; f.Demo(state);
            double clock = 0; for (int i = 0; i < 300; i++) { clock += 1 / 60.0; f.Scene.Tick(1 / 60f, clock); }   // let springs, entrances and the crack/check animations finish
            return f;
        }
        // --work 1366x768 : window scale as the real window would pick it on a screen with that work area (taskbar 40 px high), see MainForm.ApplyScale
        static float FitScale(Options o, float want)
        {
            if (o.Work == null) return want; string[] p = o.Work.ToLowerInvariant().Split(new char[] { (char)120 }); int w, h;
            if (p.Length != 2 || !int.TryParse(p[0], out w) || !int.TryParse(p[1], out h)) return want;
            h -= 40; return Math.Max(.5f, Math.Min(want, Math.Min((w - 32f) / Scene.W, (h - 32f) / Scene.Hh)));
        }
        // --ui-hover <dir> [--state s] [--lang] [--scale]: every focusable body widget (buttons, rows, links, checkboxes) in hover / pressed / focus, whole window
        static int Hover(Options o)
        {
            Directory.CreateDirectory(o.UiHover); float sc = FitScale(o, o.Scale > 0 ? o.Scale : 1); int n = 0;
            string scs = sc.ToString("0.##", System.Globalization.CultureInfo.InvariantCulture);
            string[] states = o.State != null ? new string[] { o.State } : new string[] { "welcome", "choose", "choose-none", "confirm", "success", "e_hash", "u_confirm" };
            foreach (string lang in Langs(o))
                foreach (string st in states)
                {
                    S.Lang = lang; List<string> ids = new List<string>(); { Flow f0 = Prepared(o, st); foreach (Wd w in f0.Scene.FocusableWidgets()) if (w.Group != Grp.Chrome) ids.Add(w.Id); if (st == "install-undo") { ids.Clear(); ids.Add("close"); ids.Add("min"); } }   // undoing screen: only the window chrome (close/minimise hover) is interactive
                    foreach (string id in ids)
                        foreach (string mode in new string[] { "hover", "pressed", "focus" })
                        {
                            Flow f = Prepared(o, st); f.Scene.ForceChrome(id, mode);
                            double clock = f.Scene.Clock; for (int i = 0; i < 40; i++) { clock += 1 / 60.0; f.Scene.Tick(1 / 60f, clock); }
                            using (Bitmap b = new Bitmap((int)Math.Round(Scene.W * sc), (int)Math.Round(Scene.Hh * sc), PixelFormat.Format32bppPArgb))
                            {
                                using (Graphics g = Graphics.FromImage(b)) f.Scene.Paint(g, sc, new RectangleF(0, 0, Scene.W, Scene.Hh));
                                b.Save(Path.Combine(o.UiHover, st + "-" + id + "-" + mode + "-" + lang + (Env.HC ? "-hc" : "") + "-" + scs + "x.png"), ImageFormat.Png); n++;
                            }
                        }
                }
            return n > 0 ? 0 : 1;
        }
        static int Shots(Options o)
        {
            Directory.CreateDirectory(o.UiShots); float sc = FitScale(o, o.Scale > 0 ? o.Scale : 1); int n = 0;
            foreach (string lang in Langs(o))
            {
                S.Lang = lang; int idx = 0;
                List<string> allStates = new List<string>(Flow.DemoStates); if (o.State == "choose-others" || o.State == "install-undo") allStates.Add(o.State);
                foreach (string st in allStates)
                {
                    idx++; if (o.State != null && o.State != st) continue;
                    Flow f = Prepared(o, st);
                    using (Bitmap b = new Bitmap((int)Math.Round(Scene.W * sc), (int)Math.Round(Scene.Hh * sc), PixelFormat.Format32bppPArgb))
                    {
                        using (Graphics g = Graphics.FromImage(b)) f.Scene.Paint(g, sc, new RectangleF(0, 0, Scene.W, Scene.Hh));
                        b.Save(Path.Combine(o.UiShots, idx.ToString("00") + "-" + st + "-" + lang + (Env.HC ? "-hc" : "") + (sc != 1 ? "-" + sc.ToString("0.##", System.Globalization.CultureInfo.InvariantCulture) + "x" : "") + ".png"), ImageFormat.Png); n++;
                    }
                }
            }
            return n > 0 ? 0 : 1;
        }
        // ---- window-button states: --ui-states <dir> [--lang] [--scale s] [--state demo] [--hc]: top-right 330x70 crops (min and close x normal/hover/pressed/focus) + full window with close hover
        static int States(Options o)
        {
            Directory.CreateDirectory(o.UiStates); float sc = o.Scale > 0 ? o.Scale : 1; int n = 0; string st = o.State ?? "welcome";
            string scs = sc.ToString("0.##", System.Globalization.CultureInfo.InvariantCulture);
            foreach (string lang in Langs(o))
                foreach (string id in new string[] { "min", "close" })
                    foreach (string mode in new string[] { "normal", "hover", "pressed", "focus" })
                    {
                        S.Lang = lang; Flow f = Prepared(o, st); f.Scene.ForceChrome(id, mode);
                        double clock = f.Scene.Clock; for (int i = 0; i < 40; i++) { clock += 1 / 60.0; f.Scene.Tick(1 / 60f, clock); }
                        using (Bitmap b = new Bitmap((int)Math.Round(Scene.W * sc), (int)Math.Round(Scene.Hh * sc), PixelFormat.Format32bppPArgb))
                        {
                            using (Graphics g = Graphics.FromImage(b)) f.Scene.Paint(g, sc, new RectangleF(0, 0, Scene.W, Scene.Hh));
                            int cw = (int)Math.Round(330 * sc), ch = (int)Math.Round(70 * sc);
                            using (Bitmap crop = b.Clone(new Rectangle(b.Width - cw, 0, cw, ch), b.PixelFormat))
                                crop.Save(Path.Combine(o.UiStates, id + "-" + mode + "-" + lang + (Env.HC ? "-hc" : "") + "-" + scs + "x.png"), ImageFormat.Png);
                            if (id == "close" && mode == "hover") b.Save(Path.Combine(o.UiStates, "window-close-hover-" + lang + (Env.HC ? "-hc" : "") + "-" + scs + "x.png"), ImageFormat.Png);
                            n++;
                        }
                    }
            return n > 0 ? 0 : 1;
        }
        [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
        [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
        [System.Runtime.InteropServices.DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, int msg, IntPtr w, IntPtr l);
        [System.Runtime.InteropServices.StructLayout(System.Runtime.InteropServices.LayoutKind.Sequential)] struct RECT { public int L, T, R, B; }
        // --ui-window <png> [--state s] [--hc] [--lang]: a REAL MainForm (native frame in high contrast), captured by hwnd with PrintWindow, frame included
        static int WindowShot(Options o)
        {
            S.Lang = Langs(o)[0]; Flow f = new Flow(o, true); MainForm form = new MainForm(f); string st = o.State ?? "welcome";
            form.StartPosition = FormStartPosition.Manual; form.Location = Env.Offscreen ? new Point(-32000, -32000) : new Point(20, 20); form.Show(); f.Demo(st);
            System.Diagnostics.Stopwatch sw = System.Diagnostics.Stopwatch.StartNew(); while (sw.ElapsedMilliseconds < 1800) { Application.DoEvents(); System.Threading.Thread.Sleep(15); }
            RECT r; GetWindowRect(form.Handle, out r);
            using (Bitmap b = new Bitmap(r.R - r.L, r.B - r.T)) { using (Graphics g = Graphics.FromImage(b)) { IntPtr dc = g.GetHdc(); PrintWindow(form.Handle, dc, 2); g.ReleaseHdc(dc); } b.Save(o.UiWindow, ImageFormat.Png); }
            f.CloseApp(); return 0;
        }
        // --ui-closetest <modsDir> --duration <ms after Install click> --state stop|keep --log f : real window, fake folder; posts WM_CLOSE, reports dialog + files
        static int CloseTest(Options o)
        {
            o.Isolated = true; string mods = o.UiCloseTest; int at = o.DurationMs; bool stop = o.State == "stop" || o.State == "stopretry", retried = false; StringBuilder sb = new StringBuilder();
            Flow f = new Flow(o, false); MainForm form = new MainForm(f);
            System.Diagnostics.Stopwatch sw = System.Diagnostics.Stopwatch.StartNew(); long t0 = 0, t1 = 0; int ph = 0; Timer tm = new Timer(); tm.Interval = 20;
            long lastSample = -1000, stopAt = -1; int shotIx = 0; int[] shotMs = { 500, 1000, 2000, 3000 };
            tm.Tick += delegate
            {
                long ms = sw.ElapsedMilliseconds;
                if (stopAt >= 0 && ms - lastSample >= 100 && f.Screen == "install")
                {   // evidence for the undo motion on the REAL flow: bar (displayed %), needle value, view, every 100 ms
                    lastSample = ms; sb.AppendLine(string.Format(System.Globalization.CultureInfo.InvariantCulture, "sample +{0} ms after stop: bar={1:0.0} needle={2:0.0000} view={3}", ms - stopAt, f.Scene.Disp("install"), f.Scene.Hero.V, f.Screen));
                    if (shotIx < shotMs.Length && ms - stopAt >= shotMs[shotIx])
                    {
                        string sp = (o.Log ?? "closetest.txt") + ".stop+" + shotMs[shotIx] + "ms.png";
                        using (Bitmap bm = new Bitmap(form.Width, form.Height, PixelFormat.Format32bppPArgb))
                        {
                            using (Graphics gg = Graphics.FromImage(bm)) { IntPtr dc = gg.GetHdc(); PrintWindow(form.Handle, dc, 2); gg.ReleaseHdc(dc); }
                            HashSet<int> seenC = new HashSet<int>(); for (int yy = 0; yy < bm.Height; yy += 40) for (int xx = 0; xx < bm.Width; xx += 40) seenC.Add(bm.GetPixel(xx, yy).ToArgb());
                            if (seenC.Count > 1) { bm.Save(sp, ImageFormat.Png); shotIx++; }   // PrintWindow of an offscreen window can return an all-black bitmap: keep the slot and retry on the next sample
                        }   // real window, PrintWindow by hwnd
                    }
                }
                if (ph == 0 && ms > 300 && ms < 320) { PostMessage(form.Handle, 0x112, (IntPtr)0xF030, IntPtr.Zero); PostMessage(form.Handle, 0xA3, (IntPtr)2, IntPtr.Zero); }   // SC_MAXIMIZE and a caption double click must do nothing
                else if (ph == 0 && ms > 500) { sb.AppendLine("maximize attempt: state=" + form.WindowState + " client=" + form.ClientSize.Width + "x" + form.ClientSize.Height); f.TestBegin(mods); t0 = ms; ph = 1; sb.AppendLine("begin screen=" + f.Screen); }
                else if (ph == 1 && o.State == "fault" && ms - t0 >= at) { f.Fault(new InvalidOperationException("forced test exception")); sb.AppendLine("fault shown: screen=" + f.Screen + " (user " + Environment.UserName + " must not appear in the text)"); ph = 3; t1 = ms; }
                else if (ph == 1 && ms - t0 >= at) { sb.AppendLine("close at +" + (ms - t0) + " ms, screen=" + f.Screen); PostMessage(form.Handle, 0x10, IntPtr.Zero, IntPtr.Zero); t1 = ms; ph = 2; }
                else if (ph == 2 && ms - t1 >= 800)
                {
                    sb.AppendLine("after WM_CLOSE: alive=" + (!form.IsDisposed) + " screen=" + f.Screen + " stopDialog=" + f.StopShown);
                    if (stop && f.StopShown) { sb.AppendLine(string.Format(System.Globalization.CultureInfo.InvariantCulture, "before stop: bar={0:0.0} needle={1:0.0000}", f.Scene.Disp("install"), f.Scene.Hero.V)); f.TestStop(); stopAt = ms; sb.AppendLine("stop chosen"); } ph = 3; t1 = ms;
                }
                else if (ph == 3 && o.State == "stopretry" && !retried && f.Screen == "welcome") { retried = true; sb.AppendLine("retry: new install from welcome"); f.TestBegin(mods); t1 = ms; }
                else if (ph == 3 && (f.Screen != "install" || ms - t1 > 25000))
                {
                    lock (Flow.Trace) foreach (string tl in Flow.Trace) sb.AppendLine("trace " + tl);
                    sb.AppendLine("end screen=" + f.Screen); sb.AppendLine("paint error: " + (Surface.LastPaintError == null ? "none" : Surface.LastPaintError.Replace("\r", " ").Replace("\n", " | ")));
                    foreach (string fl in Directory.GetFiles(mods, "*", SearchOption.AllDirectories)) sb.AppendLine("file " + fl.Substring(mods.Length));
                    tm.Stop(); File.WriteAllText(o.Log ?? "closetest.txt", sb.ToString(), new UTF8Encoding(false)); f.CloseApp();
                }
            };
            form.Shown += delegate { tm.Start(); };
            form.FormClosed += delegate { if (!File.Exists(o.Log ?? "closetest.txt")) { sb.AppendLine("window closed (screen=" + f.Screen + ")"); File.WriteAllText(o.Log ?? "closetest.txt", sb.ToString(), new UTF8Encoding(false)); } };
            Application.Run(form); return 0;
        }
        // ---- scripted keyboard walk, no foreground window needed: --ui-keys "tab,tab,enter,esc,space,up,down,left,right,shift+tab" [--state <demo state>] [--lang] [--log file]
        // prints, at start and after every key: the key, the screen, the focus id, whether the focus ring shows, and the tab order
        static int Keys(Options o)
        {
            string lang = Langs(o)[0]; S.Lang = lang; Flow f = new Flow(o, o.State != null); f.Scene.NativeFrame = Env.HC;
            if (o.State != null) f.Demo(o.State); else f.Start(false);
            double clock = 0; Action settle = delegate { for (int i = 0; i < 60; i++) { clock += 1 / 60.0; f.Scene.Tick(1 / 60f, clock); f.Poll(); } };
            settle(); StringBuilder sb = new StringBuilder();
            sb.AppendLine("start      screen=" + f.Screen + " focus=" + f.Scene.FocusId + " ring=" + f.Scene.KeyFocus + " order=" + f.Scene.FocusDump());
            foreach (string k in o.UiKeys.Split(','))
            {
                string key = k.Trim().ToLowerInvariant(); Keys code = System.Windows.Forms.Keys.None;
                switch (key.Replace("shift+", ""))
                {
                    case "tab": code = System.Windows.Forms.Keys.Tab; break; case "enter": code = System.Windows.Forms.Keys.Enter; break; case "esc": code = System.Windows.Forms.Keys.Escape; break;
                    case "space": code = System.Windows.Forms.Keys.Space; break; case "up": code = System.Windows.Forms.Keys.Up; break; case "down": code = System.Windows.Forms.Keys.Down; break;
                    case "left": code = System.Windows.Forms.Keys.Left; break; case "right": code = System.Windows.Forms.Keys.Right; break;
                }
                bool shift = key.StartsWith("shift+"); Scene sc = f.Scene;
                switch (code)
                {
                    case System.Windows.Forms.Keys.Tab: sc.MoveFocus(shift); break; case System.Windows.Forms.Keys.Enter: sc.Enter(); break; case System.Windows.Forms.Keys.Escape: sc.Esc(); break;
                    case System.Windows.Forms.Keys.Space: sc.Space(); break;
                    case System.Windows.Forms.Keys.Down: case System.Windows.Forms.Keys.Right: if (!sc.MoveRow(true)) sc.MoveFocus(false); break;
                    case System.Windows.Forms.Keys.Up: case System.Windows.Forms.Keys.Left: if (!sc.MoveRow(false)) sc.MoveFocus(true); break;
                }
                settle();
                sb.AppendLine(key.PadRight(10) + " screen=" + f.Screen + " focus=" + sc.FocusId + " ring=" + sc.KeyFocus + " lang=" + S.Lang + " order=" + sc.FocusDump());
            }
            if (o.Log != null) File.WriteAllText(o.Log, sb.ToString(), new UTF8Encoding(false)); else MessageBox.Show(sb.ToString());
            return 0;
        }
        // ---- headless frame sequence of the REAL animation timeline (same Scene.Tick as the window; fixed dt = 1/fps instead of the timer's ~15 ms)
        //   --ui-frames <dir> --state <name> [--from <state>] [--fps 30] [--duration 1800] [--scale 1] [--lang pt|en] [--reduced]
        static int Frames(Options o)
        {
            string st = o.State ?? "e_hash"; string from = o.From ?? "welcome"; float sc = o.Scale > 0 ? o.Scale : 1; int fps = o.Fps, n = Math.Max(2, o.DurationMs * fps / 1000);
            string lang = Langs(o)[0]; S.Lang = lang; Directory.CreateDirectory(o.UiFrames);
            Flow f = Prepared(o, from); f.Demo(st);
            bool prog = st.StartsWith("install") || st.StartsWith("search") || st.StartsWith("u_search");
            StringBuilder log = new StringBuilder();
            log.AppendLine("# frame-time log. Real window timer: WinForms Timer Interval=15 ms (Windows rounds to ~15.6 ms), dt measured by Stopwatch each tick and clamped to 50 ms; this capture uses fixed dt = 1000/fps ms.");
            log.AppendLine("# state=" + st + " from=" + from + " fps=" + fps + " scale=" + sc.ToString(System.Globalization.CultureInfo.InvariantCulture) + " lang=" + lang + " reducedMotion=" + Env.Reduced);
            log.AppendLine("# easing: entrance = cubic-bezier(.16,1,.3,1) over 280 ms (120 ms fade when reduced); needle/morph/progress = critically-tuned springs (SPEC 13.7); progress display pv += (target-pv)*(1-exp(-10 dt))");
            log.AppendLine("frame;t_ms;entrance_age_s;hero_morph_P;needle_V;needle_vel;kind");
            double clock = f.Scene.Clock; int cols = 4; int thumbW = (int)(Scene.W * .30f), thumbH = (int)(Scene.Hh * .30f);
            int picks = Math.Min(16, n); List<Bitmap> thumbs = new List<Bitmap>();
            for (int i = 0; i < n; i++)
            {
                float dt = 1f / fps; clock += dt;
                if (prog && st != "install-undo") { float tgt = Math.Min(100f, 100f * i / (n - 1)); if (st.StartsWith("install")) f.Scene.InstallTarget = tgt; else f.Scene.SearchTarget = tgt; }
                f.Scene.Tick(dt, clock);
                using (Bitmap b = new Bitmap((int)Math.Round(Scene.W * sc), (int)Math.Round(Scene.Hh * sc), PixelFormat.Format32bppPArgb))
                {
                    using (Graphics g = Graphics.FromImage(b)) f.Scene.Paint(g, sc, new RectangleF(0, 0, Scene.W, Scene.Hh));
                    b.Save(Path.Combine(o.UiFrames, st + "-" + i.ToString("000") + ".png"), ImageFormat.Png);
                    if (i % Math.Max(1, n / picks) == 0 && thumbs.Count < picks) thumbs.Add(new Bitmap(b, thumbW, thumbH));
                }
                Hero h = f.Scene.Hero;
                log.AppendLine(string.Format(System.Globalization.CultureInfo.InvariantCulture, "{0};{1:0.0};{2:0.000};{3:0.0000};{4:0.0000};{5:0.0000};{6}", i, i * 1000.0 / fps, f.Scene.Age, h.P, h.V, h.Vel, h.Kind));
            }
            int rows = (thumbs.Count + cols - 1) / cols;
            using (Bitmap sheet = new Bitmap(cols * thumbW + (cols + 1) * 6, rows * (thumbH + 18) + 6))
            using (Graphics g = Graphics.FromImage(sheet))
            using (Font lf = new Font("Segoe UI", 8f))
            {
                g.Clear(Color.FromArgb(20, 14, 30));
                for (int i = 0; i < thumbs.Count; i++)
                {
                    int x = 6 + (i % cols) * (thumbW + 6), y = 6 + (i / cols) * (thumbH + 18); g.DrawImage(thumbs[i], x, y);
                    g.DrawString("frame " + (i * Math.Max(1, n / picks)) + "  " + Math.Round(i * Math.Max(1, n / picks) * 1000.0 / fps) + " ms", lf, Brushes.White, x, y + thumbH + 1);
                    thumbs[i].Dispose();
                }
                sheet.Save(Path.Combine(o.UiFrames, st + "-contact-sheet.png"), ImageFormat.Png);
            }
            File.WriteAllText(Path.Combine(o.UiFrames, st + "-frame-log.txt"), log.ToString(), new UTF8Encoding(false));
            return 0;
        }
        // ---- evidence for the window icons: the frames the form actually loads, per size, plus the ICO directory
        static int Icons(Options o)
        {
            Directory.CreateDirectory(o.UiIcons); StringBuilder sb = new StringBuilder();
            sb.AppendLine("window caption (PT): " + new Func<string>(delegate { S.Lang = "pt"; return S.T("app"); })());
            sb.AppendLine("window caption (EN): " + new Func<string>(delegate { S.Lang = "en"; return S.T("app"); })());
            foreach (int s in new int[] { 16, 20, 24, 32, 40, 48, 64, 256 })
            {
                try
                {
                    using (Icon ic = Brand.AppIcon(s))
                    {
                        if (ic == null) { sb.AppendLine("icon " + s + ": MISSING"); continue; }
                        using (Bitmap b = ic.ToBitmap()) { b.Save(Path.Combine(o.UiIcons, "form-icon-" + s + ".png"), ImageFormat.Png); sb.AppendLine("icon requested " + s + " -> frame " + ic.Width + "x" + ic.Height); }
                    }
                }
                catch (Exception ex) { sb.AppendLine("icon " + s + ": " + ex.GetType().Name + " " + ex.Message); }
            }
            try { using (Icon a = Brand.AppIcon(0)) sb.AppendLine("Form.Icon (taskbar) frame: " + (a != null ? a.Width + "x" + a.Height : "none")); } catch (Exception ex) { sb.AppendLine("Form.Icon: " + ex.Message); }
            File.WriteAllText(Path.Combine(o.UiIcons, "icons.txt"), sb.ToString(), new UTF8Encoding(false)); return 0;
        }
        static int Audit(Options o)
        {
            StringBuilder sb = new StringBuilder(); int bad = 0, total = 0;
            foreach (string lang in Langs(o))
            {
                S.Lang = lang;
                foreach (string st in Flow.DemoStates)
                {
                    Flow f = new Flow(o, true); f.Demo(st); total++;
                    { double clock = 0; for (int i = 0; i < 300; i++) { clock += 1 / 60.0; f.Scene.Tick(1 / 60f, clock); } }
                    int before = sb.Length; f.Scene.Audit(sb, st + "/" + lang);
                    if (sb.ToString(before, sb.Length - before).StartsWith("FAIL")) bad++;
                }
            }
            sb.AppendLine("audit: " + total + " screens, " + bad + " with violations");
            if (o.Log != null) File.WriteAllText(o.Log, sb.ToString(), new UTF8Encoding(false)); else MessageBox.Show(sb.ToString());
            return bad == 0 ? 0 : 1;
        }
    }
}
