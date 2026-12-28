// The window: a borderless WinForms form with ONE custom-painted, double-buffered surface (SPEC 13.1 / 13.8).
// DPI: per-monitor aware (manifest); the scene is drawn in 860x580 logical pixels and scaled by dpi/96 (clamped to the work area).
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace DuskDial.Setup
{
    public sealed class MainForm : Form
    {
        [DllImport("user32.dll")] static extern bool ReleaseCapture();
        [DllImport("user32.dll")] static extern IntPtr SendMessage(IntPtr h, int msg, IntPtr w, IntPtr l);
        [DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr h);
        [DllImport("dwmapi.dll")] static extern int DwmSetWindowAttribute(IntPtr h, int attr, ref int val, int size);
        [DllImport("dwmapi.dll")] static extern int DwmExtendFrameIntoClientArea(IntPtr h, ref Margins m);
        [StructLayout(LayoutKind.Sequential)] struct Margins { public int L, R, T, B; }
        [StructLayout(LayoutKind.Sequential)] struct Rect { public int L, T, R, B; }

        public readonly Flow Flow; readonly Surface surface; float sc = 1; bool allowClose, frameless;
        const int WM_DPICHANGED = 0x02E0, WS_MINIMIZEBOX = 0x20000, WS_SYSMENU = 0x80000, CS_DROPSHADOW = 0x20000;

        public MainForm(Flow flow)
        {
            Flow = flow; Env.Refresh(); frameless = !Env.HC;
            SuspendLayout();
            AutoScaleMode = AutoScaleMode.None; Text = S.T("app") + (Env.TestMode ? "  [TEST" + (Env.OverrideHC ? " --hc" : "") + (Env.OverrideReduced ? " --reduced" : "") + "]" : ""); StartPosition = FormStartPosition.CenterScreen; ShowInTaskbar = true;
            if (Env.Offscreen) { StartPosition = FormStartPosition.Manual; Location = new Point(-32000, -32000); ShowInTaskbar = false; } KeyPreview = false;
            FormBorderStyle = frameless ? FormBorderStyle.None : FormBorderStyle.FixedDialog; MaximizeBox = false; MinimizeBox = true;
            BackColor = Pal.Plum; DoubleBuffered = true;
            try { Icon = Brand.AppIcon(32) ?? Icon.ExtractAssociatedIcon(Application.ExecutablePath); } catch { }
            surface = new Surface(this, flow); surface.Dock = DockStyle.Fill; Controls.Add(surface);
            flow.Scene.NativeFrame = !frameless;
            flow.CloseApp = delegate { allowClose = true; Close(); };
            flow.Minimize = delegate { WindowState = FormWindowState.Minimized; };
            ResumeLayout(false);
            ApplyScale(CurrentDpi(), true);
            Microsoft.Win32.SystemEvents.UserPreferenceChanged += OnPrefs;
        }
        void OnPrefs(object s, Microsoft.Win32.UserPreferenceChangedEventArgs e) { Flow.Tr("UserPreferenceChanged category=" + e.Category); bool was = Env.Reduced; Env.Refresh(); surface.Invalidate(); }
        protected override bool ShowWithoutActivation { get { return Env.Offscreen; } }
        protected override CreateParams CreateParams
        {
            get { CreateParams cp = base.CreateParams; if (frameless) { cp.Style |= WS_MINIMIZEBOX | WS_SYSMENU; cp.Style &= ~0x10000; cp.ClassStyle |= CS_DROPSHADOW; } return cp; }
        }
        float CurrentDpi()
        {
            try { if (IsHandleCreated) { uint d = GetDpiForWindow(Handle); if (d > 0) return d; } } catch { }
            try { using (Graphics g = CreateGraphics()) return g.DpiX; } catch { return 96; }
        }
        void ApplyScale(float dpi, bool center)
        {
            Rectangle wa = Screen.FromControl(this).WorkingArea;
            float want = dpi / 96f, maxFit = Math.Min((wa.Width - 32f) / Scene.W, (wa.Height - 32f - (frameless ? 0 : 40)) / Scene.Hh);
            sc = Math.Max(.5f, Math.Min(want, maxFit));
            ClientSize = new Size((int)Math.Round(Scene.W * sc), (int)Math.Round(Scene.Hh * sc));
            surface.Scale = sc; surface.Invalidate();
        }
        protected override void OnHandleCreated(EventArgs e)
        {
            base.OnHandleCreated(e);
            if (frameless)
            {
                try { int pref = 2; DwmSetWindowAttribute(Handle, 33, ref pref, 4); } catch { }          // DWMWA_WINDOW_CORNER_PREFERENCE = round
                try { Margins m = new Margins(); m.B = 1; DwmExtendFrameIntoClientArea(Handle, ref m); } catch { }
            }
            ApplyScale(CurrentDpi(), false);
            try
            {   // caption icon = the dedicated 16 px frame, taskbar / Alt-Tab icon = the 32 or 48 px frame (system metrics, DPI-aware)
                IntPtr small = Brand.NativeIconHandle(SystemInformation.SmallIconSize.Width), big = Brand.NativeIconHandle(SystemInformation.IconSize.Width);
                if (small != IntPtr.Zero) SendMessage(Handle, 0x80, (IntPtr)0, small);
                if (big != IntPtr.Zero) SendMessage(Handle, 0x80, (IntPtr)1, big);
            }
            catch { }
        }
        protected override void WndProc(ref Message m)
        {
            if (m.Msg == 0x112 && ((int)(m.WParam.ToInt64() & 0xFFF0) == 0xF030 || (int)(m.WParam.ToInt64() & 0xFFF0) == 0xF000)) return;   // SC_MAXIMIZE / SC_SIZE: fixed-size window
            if (m.Msg == 0xA3) return;                                                                                                          // WM_NCLBUTTONDBLCLK: no maximise by double click
            if (m.Msg == WM_DPICHANGED)
            {
                int dpi = (int)(m.WParam.ToInt64() & 0xFFFF);
                Rect r = (Rect)Marshal.PtrToStructure(m.LParam, typeof(Rect));
                ApplyScale(dpi, false); Location = new Point(r.L, r.T); surface.ResetCaches();
                return;
            }
            base.WndProc(ref m);
        }
        protected override void OnFormClosing(FormClosingEventArgs e)
        {
            if (!allowClose && Flow.Screen == "install") { e.Cancel = true; Flow.RequestClose(); return; }
            base.OnFormClosing(e);
        }
        protected override void OnFormClosed(FormClosedEventArgs e) { Microsoft.Win32.SystemEvents.UserPreferenceChanged -= OnPrefs; surface.Stop(); base.OnFormClosed(e); }
        protected override bool ProcessCmdKey(ref Message msg, Keys keyData) { return surface.HandleKey(keyData) || base.ProcessCmdKey(ref msg, keyData); }
        public void DragWindow() { ReleaseCapture(); SendMessage(Handle, 0xA1, (IntPtr)2, IntPtr.Zero); }
    }

    [StructLayout(LayoutKind.Sequential)] struct MinMax { public int ResX, ResY, MaxSizeX, MaxSizeY, MaxPosX, MaxPosY, MinTrackX, MinTrackY, MaxTrackX, MaxTrackY; }
    // ---------------------------------------------------------------- the single painted surface
    public sealed class Surface : Control
    {
        readonly MainForm form; readonly Flow flow; readonly Scene scene; readonly Timer timer = new Timer(); readonly Stopwatch sw = Stopwatch.StartNew();
        double last; int idleTick; string lastTitle;
        public new float Scale = 1;
        public Surface(MainForm f, Flow fl)
        {
            form = f; flow = fl; scene = fl.Scene;
            SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.Selectable | ControlStyles.Opaque, true);
            TabStop = true; BackColor = Pal.Plum; AccessibleRole = AccessibleRole.Client; AccessibleName = S.T("app");
            timer.Interval = 15; timer.Tick += OnTick; timer.Start();
        }
        public void Stop() { timer.Stop(); }
        public void ResetCaches() { scene.Hero.Invalidate(); Invalidate(); }
        protected override bool IsInputKey(Keys k) { return true; }
        bool lastPaintHC, firstPainted;
        protected override void OnPaint(PaintEventArgs e)
        {
            Graphics g = e.Graphics; if (Env.HC != lastPaintHC || !firstPainted) { Flow.Tr("paint: HC=" + Env.HC + " nativeFrame=" + scene.NativeFrame + (firstPainted ? " (changed after first paint)" : " (first paint)")); lastPaintHC = Env.HC; firstPainted = true; }
            try { g.Clear(Pal.Bg); scene.Paint(g, Scale, e.ClipRectangle); }
            catch (Exception ex)
            {   // never let WinForms draw its red cross: remember the stack (tests read it) and show a plain, safe screen
                LastPaintError = Flow.Sanitize(ex.ToString());
                if (!paintFaulted) { paintFaulted = true; try { BeginInvoke(new MethodInvoker(delegate { flow.Fault(ex); paintFaulted = false; })); } catch { paintFaulted = false; } }
                try { scene.Hero.Invalidate(); g.ResetTransform(); g.Clear(Pal.Bg); using (Font f = new Font("Segoe UI", 12f)) g.DrawString(S.T("paintfail"), f, Brushes.White, 24, 24); } catch { }
            }
        }
        public static string LastPaintError; bool paintFaulted;
        void OnTick(object s, EventArgs e)
        {
            double now = sw.Elapsed.TotalSeconds; float dt = (float)(now - last); last = now;
            if (form.WindowState == FormWindowState.Minimized) return;
            bool busy = scene.Tick(dt, now); busy |= flow.Poll();
            string title = scene.V != null ? scene.V.Title : null;
            if (title != null && title != lastTitle) { lastTitle = title; AccessibleName = title; try { AccessibilityNotifyClients(AccessibleEvents.NameChange, -1); } catch { } }
            if (busy) Invalidate();
            else if (!Env.Reduced && form == Form.ActiveForm) { if ((idleTick++ & 1) == 0) Invalidate(new Rectangle(0, (int)(Scene.TopH * Scale), ClientSize.Width, (int)((scene.HeroH + 2) * Scale))); }
        }
        // ---- input (logical coordinates = pixels / scale)
        PointF L(int x, int y) { return new PointF(x / Scale, y / Scale); }
        protected override void OnMouseMove(MouseEventArgs e)
        {
            PointF p = L(e.X, e.Y); bool hand = scene.MouseMove(p.X, p.Y); Cursor = hand ? Cursors.Hand : Cursors.Default; Invalidate();
        }
        protected override void OnMouseLeave(EventArgs e) { scene.MouseLeave(); Cursor = Cursors.Default; Invalidate(); }
        protected override void OnMouseDown(MouseEventArgs e)
        {
            base.OnMouseDown(e); Focus(); PointF p = L(e.X, e.Y);
            if (e.Button == MouseButtons.Left && scene.HitTest(p.X, p.Y) == null && scene.IsDragArea(p.X, p.Y)) { form.DragWindow(); return; }
            if (e.Button == MouseButtons.Left) scene.MouseDown(p.X, p.Y); Invalidate();
        }
        protected override void OnMouseUp(MouseEventArgs e) { base.OnMouseUp(e); if (e.Button == MouseButtons.Left) { PointF p = L(e.X, e.Y); scene.MouseUp(p.X, p.Y); } Invalidate(); }
        protected override void OnMouseWheel(MouseEventArgs e) { PointF p = L(e.X, e.Y); scene.Wheel(p.X, p.Y, e.Delta); Invalidate(); }
        public bool HandleKey(Keys k)
        {
            Keys code = k & Keys.KeyCode; bool shift = (k & Keys.Shift) != 0, ctrl = (k & Keys.Control) != 0, alt = (k & Keys.Alt) != 0;
            if (alt || ctrl) return false;
            bool handled = true;
            switch (code)
            {
                case Keys.Tab: scene.MoveFocus(shift); break;
                case Keys.Enter: scene.Enter(); break;
                case Keys.Space: scene.Space(); break;
                case Keys.Escape: scene.Esc(); break;
                case Keys.Down: if (!scene.MoveRow(true)) scene.MoveFocus(false); break;
                case Keys.Up: if (!scene.MoveRow(false)) scene.MoveFocus(true); break;
                case Keys.Right: if (!scene.MoveRow(true)) scene.MoveFocus(false); break;
                case Keys.Left: if (!scene.MoveRow(false)) scene.MoveFocus(true); break;
                default: handled = false; break;
            }
            if (handled) Invalidate();
            return handled;
        }
        // ---- accessibility: one child object per focusable widget
        protected override AccessibleObject CreateAccessibilityInstance() { return new SurfaceAcc(this, scene); }
        sealed class SurfaceAcc : ControlAccessibleObject
        {
            readonly Scene sc; readonly Surface sf;
            public SurfaceAcc(Surface s, Scene scene) : base(s) { sc = scene; sf = s; }
            List<Wd> Items() { return new List<Wd>(sc.FocusableWidgets()); }
            public override int GetChildCount() { return Items().Count; }
            public override AccessibleObject GetChild(int i) { List<Wd> l = Items(); return i >= 0 && i < l.Count ? new WdAcc(this, sc, sf, l[i]) : null; }
        }
        sealed class WdAcc : AccessibleObject
        {
            readonly Scene sc; readonly Surface sf; readonly Wd w; readonly AccessibleObject parent;
            public WdAcc(AccessibleObject p, Scene s, Surface f, Wd wd) { parent = p; sc = s; sf = f; w = wd; }
            public override string Name { get { return w.Name ?? w.Label ?? w.Id; } set { } }
            public override AccessibleObject Parent { get { return parent; } }
            public override AccessibleRole Role
            {
                get { return w.Kind == WK.Link ? AccessibleRole.Link : (w.Kind == WK.Row || w.Kind == WK.Check) ? (w.Radio ? AccessibleRole.RadioButton : AccessibleRole.CheckButton) : AccessibleRole.PushButton; }
            }
            public override AccessibleStates State
            {
                get
                {
                    AccessibleStates s = AccessibleStates.Focusable | AccessibleStates.Selectable;
                    if (!w.Enabled) s |= AccessibleStates.Unavailable;
                    if (w.On) s |= AccessibleStates.Checked;
                    if (sc.FocusId == w.Id) s |= AccessibleStates.Focused;
                    return s;
                }
            }
            public override Rectangle Bounds
            {
                get { RectangleF r = sc.AbsOf(w); return sf.RectangleToScreen(new Rectangle((int)(r.X * sf.Scale), (int)(r.Y * sf.Scale), (int)(r.Width * sf.Scale), (int)(r.Height * sf.Scale))); }
            }
            public override string DefaultAction { get { return w.Kind == WK.Row || w.Kind == WK.Check ? "Toggle" : "Press"; } }
            public override void DoDefaultAction() { if (w.Enabled && w.Click != null) w.Click(); }
        }
    }
}
