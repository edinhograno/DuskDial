// Drawing toolkit for the installer window: palette, easing, brush/pen caches, text layout and the small stroke icons.
// Everything is drawn in a 860x580 logical space; the canvas applies the DPI scale with Graphics.ScaleTransform.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Text;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace DuskDial.Setup
{
    // ---- accessibility / environment switches
    public static class Env
    {
        public static bool Reduced;      // reduced motion: springs snap, entrances are a short fade
        public static bool HC;           // Windows High Contrast
        static bool seen;
        public static bool AllowOverrides;
        public static bool TestMode;      // any test run (--isolated/--hc/--reduced/--test-offscreen/--ui-*): own single-instance mutex, tagged title, never bothers a person
        public static bool Offscreen;     // test window created at -32000,-32000: no taskbar button, no focus steal, still capturable by PrintWindow
        [StructLayout(LayoutKind.Sequential)] struct HIGHCONTRAST { public int cbSize, dwFlags; public IntPtr lpszDefaultScheme; }
        [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW")] static extern bool SystemParametersInfoHc(int action, int param, ref HIGHCONTRAST value, int winIni);
        public static bool OverrideHC, OverrideReduced;   // test switches (--hc / --reduced)
        [DllImport("user32.dll")] static extern bool SystemParametersInfo(int action, int param, ref int value, int winIni);
        public static void Refresh()
        {
            bool anim = true;
            try
            {
                int v = 1; if (SystemParametersInfo(0x1042, 0, ref v, 0)) anim = v != 0;   // SPI_GETCLIENTAREAANIMATION
                if (!SystemInformation.UIEffectsEnabled) anim = false;
            }
            catch { }
            Reduced = !anim;
            bool sys = false; int rawFlags = -1;
            try { sys = SystemInformation.HighContrast; } catch { sys = false; }
            try { HIGHCONTRAST hc = new HIGHCONTRAST(); hc.cbSize = Marshal.SizeOf(typeof(HIGHCONTRAST)); if (SystemParametersInfoHc(0x42, hc.cbSize, ref hc, 0)) rawFlags = hc.dwFlags; } catch { }
            bool was = HC; HC = sys | OverrideHC; Reduced |= OverrideReduced;
            if (!seen || was != HC) Flow.Tr("HC decision: HC=" + HC + " (Windows flag=" + sys + ", SPI dwFlags=0x" + (rawFlags < 0 ? "?" : rawFlags.ToString("X")) + ", --hc=" + OverrideHC + ") reduced=" + Reduced + (seen ? " CHANGED" : " initial"));
            seen = true;
        }
    }

    public static class Pal
    {
        public static Color Pink = Color.FromArgb(0xff, 0x3f, 0xa4), Purple = Color.FromArgb(0xa2, 0x3f, 0xe0), Orange = Color.FromArgb(0xff, 0x8a, 0x1f);
        public static Color Plum = Color.FromArgb(0x2a, 0x12, 0x40), Deep = Color.FromArgb(0x15, 0x0f, 0x1e), Cream = Color.FromArgb(0xff, 0xf4, 0xe8);
        public static Color Lav = Color.FromArgb(0xd9, 0xc6, 0xee), Track = Color.FromArgb(0x5b, 0x35, 0x90), Line = Color.FromArgb(0x4a, 0x2a, 0x74);
        public static Color Ok = Color.FromArgb(0x3d, 0xdc, 0x97), Err = Color.FromArgb(0xff, 0x5a, 0x6e), Warn = Color.FromArgb(0xff, 0x8a, 0x1f);
        public static Color TopA = Color.FromArgb(0x7a, 0x3f, 0xb0), TopB = Color.FromArgb(0xad, 0x3f, 0x9f);
        public static Color White = Color.White, Black = Color.Black, HcYellow = Color.FromArgb(0xff, 0xe6, 0x00);
        public static Color Bg { get { return Env.HC ? Color.Black : Plum; } }
    }

    public static class Fx
    {
        public static float Lerp(float a, float b, float p) { return a + (b - a) * p; }
        public static float Clamp01(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
        public static float Clamp(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
        public static Color A(Color c, double a) { int v = (int)Math.Round(c.A * a); return Color.FromArgb(v < 0 ? 0 : v > 255 ? 255 : v, c); }
        public static Color Mix(Color a, Color b, float p) { p = Clamp01(p); return Color.FromArgb((int)(a.A + (b.A - a.A) * p), (int)(a.R + (b.R - a.R) * p), (int)(a.G + (b.G - a.G) * p), (int)(a.B + (b.B - a.B) * p)); }
        public static Color Rgb(string hex) { return Color.FromArgb(Convert.ToInt32(hex.Substring(1, 2), 16), Convert.ToInt32(hex.Substring(3, 2), 16), Convert.ToInt32(hex.Substring(5, 2), 16)); }

        // cubic-bezier(x1,y1,x2,y2) easing, solved with Newton + bisection (same curve the CSS mockup uses)
        public static float Bez(float x1, float y1, float x2, float y2, float x)
        {
            if (x <= 0) return 0; if (x >= 1) return 1;
            float t = x;
            for (int i = 0; i < 6; i++)
            {
                float cx = 3 * x1 * t * (1 - t) * (1 - t) + 3 * x2 * t * t * (1 - t) + t * t * t - x;
                float d = 3 * x1 * (1 - t) * (1 - t) + 6 * (x2 - x1) * (1 - t) * t + 3 * (1 - x2) * t * t;
                if (Math.Abs(d) < 1e-5f) break;
                t -= cx / d; if (t < 0) t = 0; if (t > 1) t = 1;
            }
            return 3 * y1 * t * (1 - t) * (1 - t) + 3 * y2 * t * t * (1 - t) + t * t * t;
        }
        public static float Out(float x) { return Bez(.16f, 1f, .3f, 1f, x); }      // entrances
        public static float InOut(float x) { return Bez(.4f, 0f, .2f, 1f, x); }     // tints, sweeps
        public static float Micro(float x) { return Bez(.2f, .8f, .2f, 1f, x); }    // buttons

        // brush / pen caches (keyed by colour and width): nothing is allocated per frame after warm-up
        static readonly Dictionary<int, SolidBrush> brushes = new Dictionary<int, SolidBrush>();
        static readonly Dictionary<long, Pen> pens = new Dictionary<long, Pen>();
        // High Contrast = white + yellow only: lilac / green become white, rose / orange / pink become yellow (alpha kept); everything else is already white / black / yellow
        public static Color Hc(Color c)
        {
            if (!Env.HC) return c; int rgb = c.ToArgb() & 0xFFFFFF;
            if (rgb == (Pal.Lav.ToArgb() & 0xFFFFFF) || rgb == (Pal.Ok.ToArgb() & 0xFFFFFF)) return Color.FromArgb(c.A, 255, 255, 255);
            if (rgb == (Pal.Err.ToArgb() & 0xFFFFFF) || rgb == (Pal.Warn.ToArgb() & 0xFFFFFF) || rgb == (Pal.Pink.ToArgb() & 0xFFFFFF)) return Color.FromArgb(c.A, 255, 230, 0);
            return c;
        }
        public static SolidBrush Br(Color c)
        {
            c = Hc(c); SolidBrush b; int k = c.ToArgb();
            if (!brushes.TryGetValue(k, out b)) { b = new SolidBrush(c); brushes[k] = b; }
            return b;
        }
        public static Pen Pn(Color c, float w) { return Pn(c, w, true); }
        public static Pen Pn(Color c, float w, bool round)
        {
            c = Hc(c); Pen p; long k = ((long)c.ToArgb() << 20) ^ ((long)(w * 100) << 1) ^ (round ? 1 : 0);
            if (!pens.TryGetValue(k, out p))
            {
                p = new Pen(c, w);
                if (round) { p.StartCap = LineCap.Round; p.EndCap = LineCap.Round; p.LineJoin = LineJoin.Round; }
                pens[k] = p;
            }
            return p;
        }

        public static GraphicsPath Pill(float x, float y, float w, float h) { return Round(x, y, w, h, Math.Min(w, h) / 2f); }
        public static GraphicsPath Round(float x, float y, float w, float h, float r)
        {
            GraphicsPath p = new GraphicsPath();
            if (r > w / 2) r = w / 2; if (r > h / 2) r = h / 2;
            if (r <= 0.01f) { p.AddRectangle(new RectangleF(x, y, w, h)); return p; }
            float d = r * 2;
            p.AddArc(x, y, d, d, 180, 90); p.AddArc(x + w - d, y, d, d, 270, 90);
            p.AddArc(x + w - d, y + h - d, d, d, 0, 90); p.AddArc(x, y + h - d, d, d, 90, 90);
            p.CloseFigure(); return p;
        }
        public static void FillRound(Graphics g, Brush b, float x, float y, float w, float h, float r) { using (GraphicsPath p = Round(x, y, w, h, r)) g.FillPath(b, p); }
        public static void StrokeRound(Graphics g, Pen pen, float x, float y, float w, float h, float r) { using (GraphicsPath p = Round(x, y, w, h, r)) g.DrawPath(pen, p); }
    }

    // ---- text: fonts, measuring, wrapping, drawing with CSS-like line boxes
    public static class Txt
    {
        static readonly Dictionary<string, Font> fonts = new Dictionary<string, Font>();
        static readonly Dictionary<string, float> cellRatio = new Dictionary<string, float>();
        static StringFormat fmt;
        static Graphics mg;
        static Txt()
        {
            fmt = (StringFormat)StringFormat.GenericTypographic.Clone();
            fmt.FormatFlags |= StringFormatFlags.NoWrap | StringFormatFlags.MeasureTrailingSpaces;
            fmt.Trimming = StringTrimming.None;
            mg = Graphics.FromImage(new Bitmap(1, 1));
            mg.PageUnit = GraphicsUnit.Pixel; mg.TextRenderingHint = TextRenderingHint.AntiAlias;
        }
        public static Font F(float px, bool extra)
        {
            string k = "n" + px.ToString("0.##") + (extra ? "x" : "b"); Font f;
            if (!fonts.TryGetValue(k, out f)) { f = Brand.MakeFontPx(px, extra); fonts[k] = f; }
            return f;
        }
        public static Font Mono(float px, bool bold)
        {
            string k = "m" + px.ToString("0.##") + (bold ? "b" : "r"); Font f;
            if (!fonts.TryGetValue(k, out f))
            {
                FontStyle st = bold ? FontStyle.Bold : FontStyle.Regular;
                try { f = new Font("Consolas", px, st, GraphicsUnit.Pixel); if (f.Name != "Consolas") { f.Dispose(); f = new Font("Courier New", px, st, GraphicsUnit.Pixel); } }
                catch { f = new Font(FontFamily.GenericMonospace, px, st, GraphicsUnit.Pixel); }
                fonts[k] = f;
            }
            return f;
        }
        public static StringFormat Fmt { get { return fmt; } }
        public static float W(string s, Font f)
        {
            if (string.IsNullOrEmpty(s)) return 0;
            return mg.MeasureString(s, f, 100000, fmt).Width;
        }
        // (ascent + descent) / em for the font: lets us centre glyphs in a CSS line box exactly like a browser does
        static float Cell(Font f)
        {
            string k = f.FontFamily.Name + (int)f.Style; float r;
            if (!cellRatio.TryGetValue(k, out r))
            {
                FontFamily ff = f.FontFamily; FontStyle st = f.Style;
                r = (ff.GetCellAscent(st) + ff.GetCellDescent(st)) / (float)ff.GetEmHeight(st);
                cellRatio[k] = r;
            }
            return r;
        }
        public static float Asc(Font f) { FontFamily ff = f.FontFamily; FontStyle st = f.Style; return ff.GetCellAscent(st) / (float)ff.GetEmHeight(st) * f.Size; }
        // y at which DrawString must start so that the text sits centred in a line box of height lineH starting at `top`
        public static float Top(Font f, float top, float lineH) { return top + (lineH - Cell(f) * f.Size) / 2f; }
        public static void Draw(Graphics g, string s, Font f, Color c, float x, float top, float lineH)
        {
            if (string.IsNullOrEmpty(s) || c.A == 0) return;
            g.DrawString(s, f, Fx.Br(c), x, Top(f, top, lineH), fmt);
        }
        // draws with horizontal letter-spacing emulated by a tiny x-scale (used for the -0.01em headline tracking)
        public static void DrawTracked(Graphics g, string s, Font f, Color c, float x, float top, float lineH, float trackPx)
        {
            if (string.IsNullOrEmpty(s) || c.A == 0) return;
            float w = W(s, f), tw = w + trackPx * s.Length, sx = w > 0 ? Math.Max(0.5f, tw / w) : 1;
            GraphicsState st = g.Save(); g.TranslateTransform(x, 0); g.ScaleTransform(sx, 1);
            g.DrawString(s, f, Fx.Br(c), 0, Top(f, top, lineH), fmt); g.Restore(st);
        }
        public static float TrackedW(string s, Font f, float trackPx) { return Math.Max(0, W(s, f) + trackPx * (s ?? "").Length); }
        // greedy word wrap (explicit \n honoured). Words longer than the width are cut by characters (overflow-wrap:anywhere).
        public static List<string> Wrap(string s, Font f, float maxW)
        {
            List<string> lines = new List<string>();
            if (s == null) s = "";
            foreach (string para in s.Split('\n'))
            {
                string line = "";
                foreach (string word in para.Split(' '))
                {
                    string cand = line.Length == 0 ? word : line + " " + word;
                    if (line.Length == 0 || W(cand, f) <= maxW) { line = cand; if (W(line, f) > maxW && line.Length > 1) line = CutChars(line, f, maxW, lines); }
                    else { lines.Add(line); line = word; if (W(line, f) > maxW) line = CutChars(line, f, maxW, lines); }
                }
                lines.Add(line);
            }
            return lines;
        }
        static string CutChars(string w, Font f, float maxW, List<string> lines)
        {
            while (w.Length > 1 && W(w, f) > maxW)
            {
                int n = w.Length - 1; while (n > 1 && W(w.Substring(0, n), f) > maxW) n--;
                lines.Add(w.Substring(0, n)); w = w.Substring(n);
            }
            return w;
        }
        // end ellipsis
        public static string Ellipsize(string s, Font f, float maxW)
        {
            if (W(s, f) <= maxW) return s;
            int n = s.Length; while (n > 1 && W(s.Substring(0, n) + "…", f) > maxW) n--;
            return s.Substring(0, n) + "…";
        }
        // middle shortening of long paths (same rule as the mockup)
        // keeps the start (drive and first folder) and the end (the last folders, e.g. \mods); the middle becomes an ellipsis
        public static string MidFit(string s, Font f, float w)
        {
            if (s == null || W(s, f) <= w) return s;
            for (int keep = s.Length - 1; keep > 3; keep--) { int h = keep / 3, t = keep - h; string r = s.Substring(0, h) + "\u2026" + s.Substring(s.Length - t); if (W(r, f) <= w) return r; }
            return s;
        }
        public static string MidPath(string p, int max)
        {
            if (p == null) return "";
            return p.Length <= max ? p : p.Substring(0, 14) + "…" + p.Substring(p.Length - (max - 15));
        }
    }

    // ---- stroke icons drawn in a 20x20 viewBox (stroke width in viewBox units, like the SVG originals)
    public static class Icons
    {
        static void Begin(Graphics g, float x, float y, float size, out GraphicsState st) { st = g.Save(); g.TranslateTransform(x, y); g.ScaleTransform(size / 20f, size / 20f); }
        public static void Check(Graphics g, float x, float y, float size, Color c, float sw)
        {
            GraphicsState st; Begin(g, x, y, size, out st);
            g.DrawLines(Fx.Pn(c, sw), new PointF[] { new PointF(4, 10.5f), new PointF(8, 14.5f), new PointF(16, 5.5f) }); g.Restore(st);
        }
        public static void Arrow(Graphics g, float x, float y, float size, Color c)
        {
            GraphicsState st; Begin(g, x, y, size, out st); Pen p = Fx.Pn(c, 2.4f);
            g.DrawLine(p, 4, 10, 16, 10); g.DrawLines(p, new PointF[] { new PointF(11, 5), new PointF(16, 10), new PointF(11, 15) }); g.Restore(st);
        }
        public static void Retry(Graphics g, float x, float y, float size, Color c)
        {
            GraphicsState st; Begin(g, x, y, size, out st); Pen p = Fx.Pn(c, 2.4f);
            g.DrawArc(p, 4, 4, 12, 12, 0, 311.4f); g.DrawLines(p, new PointF[] { new PointF(16, 3), new PointF(16, 7), new PointF(12, 7) }); g.Restore(st);
        }
        public static void Trash(Graphics g, float x, float y, float size, Color c)
        {
            GraphicsState st; Begin(g, x, y, size, out st); Pen p = Fx.Pn(c, 2.2f);
            g.DrawLine(p, 4, 6, 16, 6); g.DrawLines(p, new PointF[] { new PointF(8, 6), new PointF(8, 4), new PointF(12, 4), new PointF(12, 6) });
            g.DrawLines(p, new PointF[] { new PointF(5.5f, 6), new PointF(6.3f, 16), new PointF(13.7f, 16), new PointF(14.5f, 6) }); g.Restore(st);
        }
        public static void Lock(Graphics g, float x, float y, Color c)   // 14x16 box
        {
            GraphicsState st = g.Save(); g.TranslateTransform(x, y); Pen p = Fx.Pn(c, 1.8f);
            Fx.StrokeRound(g, p, 2, 7, 10, 8, 2);
            g.DrawLine(p, 4.5f, 7, 4.5f, 5); g.DrawArc(p, 4.5f, 2.5f, 5, 5, 180, 180); g.DrawLine(p, 9.5f, 5, 9.5f, 7); g.Restore(st);
        }
        public static void Minus(Graphics g, float x, float y, Color c) { GraphicsState st = g.Save(); g.TranslateTransform(x, y); g.DrawLine(Fx.Pn(c, 1.6f), 1, 6, 11, 6); g.Restore(st); }
        public static void Cross(Graphics g, float x, float y, Color c)
        {
            GraphicsState st = g.Save(); g.TranslateTransform(x, y); Pen p = Fx.Pn(c, 1.6f);
            g.DrawLine(p, 1.5f, 1.5f, 10.5f, 10.5f); g.DrawLine(p, 10.5f, 1.5f, 1.5f, 10.5f); g.Restore(st);
        }
        // 16px spinner: 3px ring (white 20%) with a 180 degree orange arc, one turn per 0.8 s
        public static void Spinner(Graphics g, float x, float y, double t, Color arc, Color track)
        {
            float a = (float)((t % 0.8) / 0.8 * 360.0);
            g.DrawEllipse(Fx.Pn(track, 3, false), x + 1.5f, y + 1.5f, 13, 13);
            g.DrawArc(Fx.Pn(arc, 3, false), x + 1.5f, y + 1.5f, 13, 13, -135 + a, 180);
        }
    }
}
