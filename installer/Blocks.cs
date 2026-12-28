// Widgets (focusable controls) and body blocks (paragraphs, pairs, progress, lists) of the installer window.
// Blocks lay themselves out in "body space": x 0 = left padding edge (window x 38), y 0 = top of the body area plus 18 px padding.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;

namespace DuskDial.Setup
{
    public enum WK { Button, Link, Row, Check, Lang, Min, Close }
    public enum Grp { Body, Acts, Foot, Chrome }

    public sealed class Wd
    {
        public string Id, Label, Name, Style, Icon;
        public WK Kind; public Grp Group;
        public RectangleF R;                 // group space
        public bool Enabled = true, On, Square, Radio;   // Square: rounded-square select box (standalone checkboxes)
        public Action Click;
        public float Hov, Prs, Foc;          // 0..1 animation values
        public BList Host;                   // scrolling list that owns this row
        public Block Owner;                  // block whose local space R lives in (body widgets)
        public bool Tab = true;              // takes part in the Tab order
        public Wd(string id, WK kind, Grp g) { Id = id; Kind = kind; Group = g; }
    }

    public sealed class HintRun { public string Text; public bool Bold, Mono; public string Icon; public HintRun(string t, bool b, string i) { Text = t; Bold = b; Icon = i; } }

    public sealed class View
    {
        public string Id;
        public bool Slim; public string Kind = "idle"; public float Base = .5f;
        public int Step;                 // top bar capsule: 0 none, 1..4 tabs; -1 = uninstall flow (single word)
        public string Head = "", Sub = "", Sub2;   // Sub2: a folder path under the subtitle (mono 13, white)
        public List<Block> Body = new List<Block>();
        public List<HintRun> Hint = new List<HintRun>();
        public List<Wd> FootLinks = new List<Wd>();
        public Wd Ghost, Primary;
        public string DefaultId;         // Enter target
        public string FocusId;           // initial focus
        public Action Esc;
        public bool Modal;               // "stop the installation?" dialog over the install screen
        public bool Intro;               // welcome needle intro
        public string Title;             // accessible name of the screen
        public Wd ModalKeep, ModalStop;  // dialog buttons
        public string ModalTitle, ModalText;
    }

    public abstract class Block
    {
        public float Y, H;
        public List<Wd> W = new List<Wd>();
        public abstract void Layout(float w);
        public abstract void Draw(Scene s, Graphics g, float a);
        public virtual IEnumerable<Wd> Widgets() { return W; }
    }

    // ---------------------------------------------------------------- paragraph
    public sealed class BPara : Block
    {
        public string Text; public float Px = 15, Lh = 22, MaxW = 660, Mb = 12; public bool Mono, Extra; public Color Col = Pal.Lav; public string Icon; public Color IconCol = Pal.Ok;
        List<string> lines = new List<string>(); Font f; float iw;
        public BPara(string text) { Text = text; }
        public static BPara Cap(string t, float px, float lh, float maxW) { BPara p = new BPara(t); p.Px = px; p.Lh = lh; p.MaxW = maxW; p.Mb = 0; return p; }
        public static BPara MonoLine(string t, Color c) { BPara p = new BPara(t); p.Mono = true; p.Px = 13; p.Lh = 18; p.Col = c; p.MaxW = 784; p.Mb = 10; return p; }
        public override void Layout(float w)
        {
            f = Mono ? Txt.Mono(Px, false) : Txt.F(Px, Extra); iw = Icon != null ? 22 : 0;
            lines = Txt.Wrap(Text, f, Math.Min(w, MaxW) - iw);
            H = lines.Count * Lh + Mb;
        }
        public override void Draw(Scene s, Graphics g, float a)
        {
            float y = 0;
            if (Icon == "check") Icons.Check(g, 0, (Lh - 14) / 2f, 14, Fx.A(IconCol, a), 2.4f);
            foreach (string l in lines) { Txt.Draw(g, l, f, Fx.A(Col, a), iw, y, Lh); y += Lh; }
        }
    }

    // ---------------------------------------------------------------- progress bar + percent
    public sealed class BBar : Block
    {
        public string Src;   // "search" | "install"
        float bw;
        public BBar(string src) { Src = src; }
        public override void Layout(float w) { bw = w - 14 - 42; H = 20 + 10; }
        public override void Draw(Scene s, Graphics g, float a)
        {
            float v = Math.Max(0, Math.Min(100, s.Disp(Src)));
            float by = 6;
            using (GraphicsPath tp = Fx.Pill(0, by, bw, 8))
            {
                g.FillPath(Fx.Br(Fx.A(Env.HC ? Color.Black : Pal.Track, a)), tp);
                if (Env.HC) g.DrawPath(Fx.Pn(Fx.A(Color.White, a), 2, false), tp);
            }
            float fw = bw * v / 100f;
            if (fw >= 1)
            {
                float fx = Math.Max(fw, 8);   // very short fills keep their round caps
                using (GraphicsPath fp = Fx.Pill(0, by, fx, 8))
                {
                    if (Env.HC) g.FillPath(Fx.Br(Fx.A(Pal.HcYellow, a)), fp);
                    else using (LinearGradientBrush lb = new LinearGradientBrush(new RectangleF(0, by, fx, 8), Pal.Purple, Pal.Orange, LinearGradientMode.Horizontal))
                    {
                        ColorBlend cb = new ColorBlend(3); cb.Colors = new Color[] { Fx.A(Pal.Purple, a), Fx.A(Pal.Pink, a), Fx.A(Pal.Orange, a) }; cb.Positions = new float[] { 0, .55f, 1 };
                        lb.InterpolationColors = cb; g.FillPath(lb, fp);
                    }
                }
            }
            string pc = ((int)Math.Round(v)) + "%"; Font f = Txt.F(16, false); float tw = Txt.W(pc, f);
            Txt.Draw(g, pc, f, Fx.A(Color.White, a), bw + 14 + 42 - tw, 0, 20);
        }
    }

    // ---------------------------------------------------------------- columns of label / value pairs
    public sealed class Cell
    {
        public string Label, Glyph;                 // Glyph: "" | done | on | pend (step state instead of a text label)
        public string Value, Small; public bool Lite, Mono, Pend, Done, WhiteMono;
        public float Flex = 1; public bool Auto; public float MaxW = 600;
        public Wd Link;                              // inline link after the value ("Abrir pasta")
        public List<string[]> Items;                 // scrolling list of {name, note, small} (confirm: where)
        public float MaxH;                           // clip + scroll when taller
        // computed
        public float X, Wid, Hh, Yy, Scroll, ItemsH; public List<string> VLines; public List<float> ItemY; public List<List<string>> ItemLines;
    }
    public sealed class BPairs : Block
    {
        public List<Cell> Cells = new List<Cell>(); public float Gap = 36, Mb = 0; public static bool FreezeSpin;
        public override void Layout(float w)
        {
            float fixedW = 0, flex = 0; int n = Cells.Count;
            foreach (Cell c in Cells)
            {
                if (c.Auto)
                {
                    Font vf = Txt.F(16, false); float mw = Math.Min(c.MaxW, w), cw = 0;
                    foreach (string l in Txt.Wrap(c.Value ?? "", vf, mw)) cw = Math.Max(cw, Txt.W(l, vf));
                    if (c.Small != null) cw = Math.Max(cw, Math.Min(mw, Txt.W(c.Small, Txt.Mono(12, true))));
                    c.Wid = Math.Min(mw, cw + 1); fixedW += c.Wid;
                }
                else flex += c.Flex;
            }
            float avail = Math.Max(0, w - Gap * (n - 1) - fixedW), x = 0, rowY = 0, rowH = 0;
            foreach (Cell c in Cells)
            {
                if (!c.Auto) c.Wid = flex > 0 ? avail * c.Flex / flex : 0;
                if (c.Auto && x > 0 && x + c.Wid > w + .5f) { rowY += rowH + 14; rowH = 0; x = 0; }   // several folders wrap to the next row
                c.X = x; c.Yy = rowY; Measure(c);
                if (c.MaxH > 0 && c.Hh > c.MaxH)
                {   // never cut a row: show whole items only, the rest scrolls
                    float room = c.MaxH - 21, whole = 0;
                    if (c.ItemY != null) for (int i = 0; i < c.ItemY.Count; i++) { float end = i + 1 < c.ItemY.Count ? c.ItemY[i + 1] : c.ItemsH; if (end <= room + .5f) whole = end; }
                    c.Hh = c.ItemY != null && whole > 0 ? 21 + whole : c.MaxH; c.MaxH = c.Hh;
                }
                x += c.Wid + Gap; rowH = Math.Max(rowH, c.Hh);
                if (c.Link != null)
                {
                    int last = c.VLines.Count - 1; Font vf = Txt.F(16, false); float lw = Txt.W(c.VLines[last], vf);
                    float lx = c.X + lw + 8, lw2 = Txt.W(c.Link.Label, Txt.F(13, false)) + 12;
                    c.Link.R = new RectangleF(lx, c.Yy + 21 + last * 22 + 1, lw2, 20); c.Link.Group = Grp.Body;
                }
            }
            H = rowY + rowH + Mb;
        }
        void Measure(Cell c)
        {
            float h = 18 + 3;
            if (c.Items != null)
            {
                Font nf = Txt.F(16, false);
                c.ItemY = new List<float>(); c.ItemLines = new List<List<string>>(); float y = 0;
                foreach (string[] it in c.Items)
                {
                    c.ItemY.Add(y); List<string> ls = Txt.Wrap(it[0] + (it[1] != null ? " · " + it[1] : ""), nf, c.Wid); c.ItemLines.Add(ls);
                    y += ls.Count * 22 + (it[2] != null ? 16 : 0);
                }
                c.ItemsH = y; c.Hh = h + y; return;
            }
            Font vf = c.Mono ? Txt.Mono(13, false) : c.Lite ? Txt.F(15, false) : Txt.F(16, false); float lh = c.Mono ? 18 : c.Lite ? 21 : 22;
            c.VLines = Txt.Wrap(c.Value ?? "", vf, c.Wid);
            c.Hh = h + c.VLines.Count * lh + (c.Small != null ? 16 : 0);
        }
        public override void Draw(Scene s, Graphics g, float a)
        {
            foreach (Cell c in Cells)
            {
                GraphicsState st = g.Save(); g.TranslateTransform(c.X, c.Yy);
                if (!string.IsNullOrEmpty(c.Glyph)) DrawGlyph(s, g, c.Glyph, 0, 1, a);
                else if (c.Label != null) Txt.Draw(g, c.Label, Txt.F(13, false), Fx.A(Pal.Lav, a), 0, 0, 18);
                float y = 21;
                if (c.Items != null)
                {
                    g.SetClip(new RectangleF(0, y, c.Wid + 2, (c.MaxH > 0 ? c.Hh - y : c.ItemsH)), CombineMode.Intersect);
                    Font nf = Txt.F(16, false), sf = Txt.Mono(12, true);
                    for (int i = 0; i < c.Items.Count; i++)
                    {
                        float ly = y + c.ItemY[i] - c.Scroll;
                        foreach (string l in c.ItemLines[i]) { Txt.Draw(g, l, nf, Fx.A(Color.White, a), 0, ly, 22); ly += 22; }
                        if (c.Items[i][2] != null) Txt.Draw(g, Txt.MidFit(c.Items[i][2], sf, c.Wid), sf, Fx.A(Pal.Lav, a), 0, ly, 16);
                    }
                }
                else
                {
                    Color vc = (c.Pend || c.Done || c.Lite || (c.Mono && !c.WhiteMono)) ? Pal.Lav : Color.White;
                    Font vf = c.Mono ? Txt.Mono(13, false) : c.Lite ? Txt.F(15, false) : Txt.F(16, false); float lh = c.Mono ? 18 : c.Lite ? 21 : 22;
                    foreach (string l in c.VLines) { Txt.Draw(g, l, vf, Fx.A(vc, a), 0, y, lh); y += lh; }
                    if (c.Small != null) Txt.Draw(g, Txt.Ellipsize(c.Small, Txt.Mono(12, true), c.Wid), Txt.Mono(12, true), Fx.A(Pal.Lav, a), 0, y, 16);
                }
                g.Restore(st);
            }
        }
        public static void DrawGlyph(Scene s, Graphics g, string kind, float x, float y, float a)   // step glyph in an 18 px line
        {
            if (kind == "done") Icons.Check(g, x, y, 16, Fx.A(Env.HC ? Pal.HcYellow : Pal.Ok, a), 2.4f);
            else if (kind == "on")
            {
                if (Env.Reduced || FreezeSpin) g.DrawEllipse(Fx.Pn(Fx.A(Env.HC ? Pal.HcYellow : Pal.Orange, a), 3, false), x + 1.5f, y + 1.5f, 13, 13);
                else Icons.Spinner(g, x, y, s.Clock, Fx.A(Env.HC ? Pal.HcYellow : Pal.Orange, a), Fx.A(Color.White, .2 * a));
            }
            else g.DrawEllipse(Fx.Pn(Fx.A(Pal.Lav, a), 2, false), x + 2, y + 3, 10, 10);
        }
        public override IEnumerable<Wd> Widgets() { foreach (Cell c in Cells) if (c.Link != null) yield return c.Link; }
        public bool TryScroll(float x, float y, int delta)
        {
            foreach (Cell c in Cells)
            {
                if (c.Items == null || c.MaxH <= 0) continue;
                if (!new RectangleF(c.X, c.Yy, c.Wid, c.MaxH).Contains(x, y)) continue;
                float max = Math.Max(0, c.ItemsH - (c.MaxH - 21)); c.Scroll = Math.Max(0, Math.Min(max, c.Scroll - delta / 120f * 40)); return true;
            }
            return false;
        }
    }

    // ---------------------------------------------------------------- flat list of rows (selectable or static)
    public sealed class RowData
    {
        public string Name, Status, Ins, Path; public Color StatusCol, InsCol = Fx.Rgb("#d9c6ee"); public bool StatusCheck; public Wd Wd; public float Y, H, TextX; public bool EmWrap;
    }
    public sealed class BList : Block
    {
        public List<RowData> Rows = new List<RowData>(); public float MaxH = 216, Scroll, ContentH, ViewH; public bool Selectable = true;
        public override void Layout(float w)
        {
            Font nf = Txt.F(17, false), ef = Txt.F(13, false); float y = 0;
            foreach (RowData r in Rows)
            {
                r.TextX = Selectable ? 46 : 8; float tw = Math.Min(660, w - r.TextX - 8);
                float h = 22; r.EmWrap = false;
                if (r.Status != null)
                {
                    float nw = Txt.W(r.Name, nf), ew = Txt.W(r.Status, ef) + (r.StatusCheck ? 16 : 0);
                    if (nw + 10 + ew > tw) { r.EmWrap = true; h += 18; }
                }
                if (r.Ins != null) h += 18;
                if (r.Path != null) h += 16;
                r.H = Math.Max(Selectable ? 60 : 54, h + 18); r.Y = y; y += r.H;
                if (r.Wd != null) { r.Wd.R = new RectangleF(0, r.Y, w, r.H); r.Wd.Host = this; }
            }
            ContentH = y; ViewH = Math.Min(MaxH, ContentH); H = ViewH + 12;
        }
        public override IEnumerable<Wd> Widgets() { foreach (RowData r in Rows) if (r.Wd != null) yield return r.Wd; }
        public void ScrollTo(RectangleF row)
        {
            if (row.Top < Scroll) Scroll = row.Top; else if (row.Bottom > Scroll + ViewH) Scroll = row.Bottom - ViewH;
            Scroll = Math.Max(0, Math.Min(Math.Max(0, ContentH - ViewH), Scroll));
        }
        public override void Draw(Scene s, Graphics g, float a)
        {
            GraphicsState st = g.Save();
            g.SetClip(new RectangleF(-8, -8, 800, ViewH + 12), CombineMode.Intersect);
            Font nf = Txt.F(17, false), ef = Txt.F(13, false), pf = Txt.Mono(12, false);
            foreach (RowData r in Rows)
            {
                float y = r.Y - Scroll; if (y + r.H < 0 || y > ViewH) continue;
                Wd w = r.Wd;
                if (w != null && w.Hov > .01f && w.Enabled) BCheck.StateBox(g, w, 0, y, 784, r.H, a);
                if (w != null) Scene.DrawSelect(g, 8, y + (r.H - 24) / 2f, w.On, w.Square, a);
                float tx = r.TextX, ty = y + 9;
                Txt.Draw(g, r.Name, nf, Fx.A(Color.White, a), tx, ty, 22);
                float cy = ty + 22;
                if (r.Status != null)
                {
                    float ex, ytop;
                    if (!r.EmWrap) { ex = tx + Txt.W(r.Name, nf) + 10; ytop = Txt.Top(nf, ty, 22) + Txt.Asc(nf) - Txt.Asc(ef); }
                    else { ex = tx; ytop = Txt.Top(ef, cy, 18); cy += 18; }
                    Color stc = Env.HC ? (r.StatusCheck ? Color.White : Pal.HcYellow) : r.StatusCol, stt = Env.HC ? stc : (r.StatusCheck ? Fx.Rgb("#d9c6ee") : r.StatusCol);
                    if (r.StatusCheck) { Icons.Check(g, ex, ytop + 1, 12, Fx.A(stc, a), 2.4f); ex += 16; }
                    g.DrawString(r.Status, ef, Fx.Br(Fx.A(stt, a)), ex, ytop, Txt.Fmt);   // lilac text, only the check is green
                }
                if (r.Ins != null) { Txt.Draw(g, r.Ins, ef, Fx.A(Env.HC ? (r.InsCol == Pal.Err || r.InsCol == Pal.Orange ? Pal.HcYellow : Color.White) : r.InsCol, a), tx, cy, 18); cy += 18; }
                if (r.Path != null) Txt.Draw(g, Txt.Ellipsize(r.Path, pf, Math.Min(660, 784 - tx - 8)), pf, Fx.A(Env.HC ? Color.White : Pal.Lav, a), tx, cy, 16);
                g.DrawLine(Fx.Pn(Fx.A(Pal.Lav, .2 * a), 1, false), 0, y + r.H - .5f, 784, y + r.H - .5f);
            }
            if (ContentH > ViewH + .5f)
            {
                float th = Math.Max(24, ViewH * ViewH / ContentH), ty = (ViewH - th) * (Scroll / (ContentH - ViewH));
                using (GraphicsPath tp = Fx.Pill(786, ty, 6, th)) g.FillPath(Fx.Br(Fx.A(Pal.Lav, .85 * a)), tp);
            }
            g.Restore(st);
        }
        public bool TryScroll(int delta) { if (ContentH <= ViewH) return false; Scroll = Math.Max(0, Math.Min(ContentH - ViewH, Scroll - delta / 120f * 46)); return true; }
    }

    // ---------------------------------------------------------------- one standalone checkbox row
    public sealed class BCheck : Block
    {
        public Wd Box; public string Text;
        public BCheck(Wd w, string text) { Box = w; Text = text; W.Add(w); }
        public override void Layout(float w)
        {
            float width = 8 + 24 + 12 + Txt.W(Text, Txt.F(15, false)) + 8;
            Box.R = new RectangleF(0, 6, width, 36); Box.Square = true; Box.Label = Text; H = 6 + 36;
        }
        // hover = soft fill; pressed = deeper fill + 1px inset line; high contrast = yellow outline (hover 1px, pressed 2px), no fill
        internal static void StateBox(Graphics g, Wd w, float x, float y, float wd, float h, float a)
        {
            if (Env.HC) { Fx.StrokeRound(g, Fx.Pn(Fx.A(Pal.HcYellow, a * (w.Hov + w.Prs)), 1 + w.Prs, false), x + 1, y + 1, wd - 2, h - 2, 9); return; }
            Fx.FillRound(g, Fx.Br(Fx.A(Color.White, (.06 * w.Hov + .06 * w.Prs) * a)), x, y, wd, h, 10);
            if (w.Prs > .01f) Fx.StrokeRound(g, Fx.Pn(Fx.A(Color.White, .26 * w.Prs * a), 1, false), x + .5f, y + .5f, wd - 1, h - 1, 9.5f);
        }
        public override void Draw(Scene s, Graphics g, float a)
        {
            RectangleF r = Box.R;
            if (Box.Hov > .01f) StateBox(g, Box, r.X, r.Y, r.Width, r.Height, a);
            Scene.DrawSelect(g, r.X + 8, r.Y + 6, Box.On, true, a);
            Txt.Draw(g, Text, Txt.F(15, false), Fx.A(Color.White, a), r.X + 8 + 24 + 12, r.Y + 6, 24);
        }
    }

    // ---------------------------------------------------------------- spinner + caption line
    public sealed class BSpin : Block
    {
        public string Text; public BSpin(string t) { Text = t; }
        public override void Layout(float w) { H = 18 + 12; }
        public override void Draw(Scene s, Graphics g, float a)
        {
            if (Env.Reduced) g.DrawEllipse(Fx.Pn(Fx.A(Pal.Orange, a), 3, false), 1.5f, 2.5f, 13, 13);
            else Icons.Spinner(g, 0, 1, s.Clock, Fx.A(Env.HC ? Pal.HcYellow : Pal.Orange, a), Fx.A(Color.White, .2 * a));
            Txt.Draw(g, Text, Txt.F(13, false), Fx.A(Pal.Lav, a), 26, 0, 18);
        }
    }
    public sealed class BGap : Block
    {
        public BGap(float h) { H = h; }
        public override void Layout(float w) { }
        public override void Draw(Scene s, Graphics g, float a) { }
    }
}