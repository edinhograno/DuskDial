// The sunset hero and the speedometer dial (own vector illustration: never the logo). Geometry, colours and motion follow SPEC 13.5-13.7.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;

namespace DuskDial.Setup
{
    public sealed class Hero
    {
        // ---- state driven by the controller
        public bool SlimTarget;
        public string Kind = "idle";     // idle | sweep | prog | err | warn | ok
        public float Base = .7f;         // idle needle value
        public bool Intro;               // welcome intro spring
        public bool Rewind;              // undo: the needle target never goes above where the needle is now (no lag-rise after Parar)
        public float Progress;           // 0..100 displayed progress (prog kind)
        public bool Frozen;
        // ---- integrator state
        public float P, Pp;              // morph 0 tall .. 1 slim, and its velocity
        public float Jitter;             // warning tremble, added to the displayed needle value only
        public float V, Vel;             // needle value 0..1 and velocity
        public double Clock, KindT0;
        float errTint, warnTint;

        public float H { get { return Fx.Lerp(360, 170, P); } }
        public double KindT { get { return Clock - KindT0; } }

        public void SetKind(string kind, float bas, bool restart)
        {
            if (restart || Kind != kind)
            {
                KindT0 = Clock;
                if (kind == "err") { V = .8f; Vel = 0; }
                if (kind == "ok") { V = Env.Reduced ? 1 : .7f; Vel = 0; }   // SPEC 13.15: the needle starts at 70 percent and lands on the full mark
            }
            Kind = kind; Base = bas;
        }

        // returns true while anything still moves (so the owner can keep the 15 ms timer running)
        public bool Update(float dt, double clock)
        {
            Clock = clock; if (dt > .05f) dt = .05f;
            bool moving = false;
            float tp = SlimTarget ? 1 : 0;
            if (Env.Reduced) { P = tp; Pp = 0; }
            else { float a = 170 * (tp - P) - 26 * Pp; Pp += a * dt; P += Pp * dt; if (Math.Abs(tp - P) > .0005f || Math.Abs(Pp) > .005f) moving = true; else { P = tp; Pp = 0; } }
            float tv, k = 90, c = 19; double t = clock; Jitter = 0;
            switch (Kind)
            {
                case "idle": tv = Base + .012f * (float)Math.Sin(t * 1.3); if (Intro) { k = 120; c = 17.5f; } break;
                case "sweep": tv = Math.Min(.95f, (float)(.5 - .5 * Math.Cos(t * 2 * Math.PI / 1.8)) * .98f); k = 300; c = 35; break;
                case "prog": tv = Progress / 100f; if (Rewind) tv = Math.Min(tv, V); k = 70; c = 16.7f; break;
                case "err": tv = -.03f; k = 190; c = 22; break;   // ~380 ms drop and a ~4 degree bounce (zeta .8); the SPEC c=11 swung the needle 57 degrees past the stop
                case "warn":
                    {
                        double e = t - KindT0; float tr = 0;
                        if (e < 1.8 && e >= 0) { double ph = e % .6; tr = (float)(Math.Sin(e * 70) * .0055 * Math.Sin(ph / .6 * Math.PI)); }
                        tv = .9f; k = 300; c = 32; Jitter = tr; break;   // the tremble is added AFTER the spring (it filtered it to 0.27 degrees)
                    }
                default: tv = 1; k = 210; c = 18; break;   // ok: zeta ~.62, 5-6 degrees past the full mark, settled by 0.6 s
            }
            if (Env.Reduced) { V = Kind == "sweep" ? .5f : (Kind == "idle" ? Base : tv); Vel = 0; if (Kind == "err") V = -.03f; }
            else { float a = k * (tv - V) - c * Vel; Vel += a * dt; V += Vel * dt; }
            // sky tints cross-fade in 300 ms
            float te = Kind == "err" ? 1 : 0, tw = Kind == "warn" ? 1 : 0, st = Env.Reduced ? 1 : Math.Min(1, dt / .3f);
            errTint += (te - errTint) * st; warnTint += (tw - warnTint) * st;
            if (Math.Abs(te - errTint) > .003f || Math.Abs(tw - warnTint) > .003f) moving = true;
            float mt = (Wrapped || Kind == "err" || Kind == "warn") ? 0 : 1, ms = Env.Reduced ? 1 : Math.Min(1, dt / .25f);
            mFade += (mt - mFade) * ms; if (Math.Abs(mt - mFade) > .003f) moving = true; else mFade = mt;
            // continuous idle motion (breathing, drift, needle sway) is slow: the owner redraws the hero at a low rate
            return moving;
        }
        public bool NeedleMoving { get { return Math.Abs(Vel) > .002f; } }
        public bool KindAnimating
        {
            get
            {
                if (Env.Reduced) return false;
                double e = KindT;
                if (Kind == "err") return e < 1.3; if (Kind == "ok") return e < 1.5; if (Kind == "warn") return e < 3.3;
                return false;
            }
        }

        // ------------------------------------------------------------------ cached layers
        float cacheScale; Bitmap skyT, skyS, gndT, gndS;
        public void Invalidate() { Dispose(); }
        public void Dispose()
        {
            Bitmap[] all = new Bitmap[] { skyT, skyS, gndT, gndS };
            foreach (Bitmap b in all) if (b != null) b.Dispose();
            skyT = skyS = gndT = gndS = null; if (palmN != null) { palmN.Dispose(); palmN = null; } if (palmM != null) { palmM.Dispose(); palmM = null; }
        }
        Bitmap Layer(ref Bitmap slot, float sc, float p, bool sky)
        {
            if (slot != null && cacheScale == sc) return slot;
            if (cacheScale != sc) { Dispose(); cacheScale = sc; }
            float H = Fx.Lerp(360, 170, p);
            Bitmap b = new Bitmap(Math.Max(1, (int)Math.Ceiling(860 * sc)), Math.Max(1, (int)Math.Ceiling(H * sc)), PixelFormat.Format32bppPArgb);
            using (Graphics g = Graphics.FromImage(b))
            {
                g.SmoothingMode = SmoothingMode.AntiAlias; g.ScaleTransform(sc, sc);
                if (sky) PaintSky(g, p); else PaintGround(g, p);
            }
            slot = b; return b;
        }
        static float Yh(float p) { return Fx.Lerp(224, 92, p); }
        static float Rr(float p) { return Fx.Lerp(92, 36, p); }
        static float Cx(float p) { return Fx.Lerp(580, 650, p); }

        static void PaintSky(Graphics g, float p)
        {
            float yh = Yh(p);
            using (LinearGradientBrush b = new LinearGradientBrush(new RectangleF(0, -1, 860, yh + 2), Color.White, Color.White, LinearGradientMode.Vertical))
            {
                ColorBlend cb = new ColorBlend(4);
                cb.Colors = new Color[] { Fx.Rgb("#8e3b9c"), Fx.Rgb("#d4508f"), Fx.Rgb("#f2796c"), Fx.Rgb("#f8a553") };
                cb.Positions = new float[] { 0, .38f, .72f, 1 };
                b.InterpolationColors = cb; g.FillRectangle(b, 0, -1, 860, yh + 1);
            }
        }
        static void PaintGround(Graphics g, float p)
        {
            float yh = Yh(p), H = Fx.Lerp(360, 170, p);
            using (GraphicsPath far = new GraphicsPath())
            {
                far.AddBezier(0, yh - 10, 140, yh - 38, 260, yh - 8, 420, yh - 20);
                far.AddBezier(420, yh - 20, 580, yh - 32, 720, yh - 34, 860, yh - 12);
                far.AddLine(860, yh - 12, 860, 360); far.AddLine(860, 360, 0, 360); far.CloseFigure();
                g.FillPath(Fx.Br(Color.FromArgb((int)(255 * .55), 0x8a, 0x3a, 0x8e)), far);
            }
            using (GraphicsPath gnd = new GraphicsPath())
            {
                gnd.AddBezier(0, yh - 2, 160, yh - 22, 300, yh + 2, 460, yh - 6);
                gnd.AddBezier(460, yh - 6, 620, yh - 14, 740, yh - 18, 860, yh - 2);
                gnd.AddLine(860, yh - 2, 860, 360); gnd.AddLine(860, 360, 0, 360); gnd.CloseFigure();
                float y0 = yh - 40, y1 = Math.Max(H, yh + 40);
                using (LinearGradientBrush b = new LinearGradientBrush(new PointF(0, y0), new PointF(0, y1), Color.White, Color.White))
                {
                    ColorBlend cb = new ColorBlend(3); float f = (yh - 16 - y0) / (y1 - y0);
                    cb.Colors = new Color[] { Fx.Rgb("#6a2a7e"), Fx.Rgb("#6a2a7e"), Fx.Rgb("#2a1240") }; cb.Positions = new float[] { 0, f, 1 };
                    b.InterpolationColors = cb; g.FillPath(b, gnd);
                }
            }
        }

        // ------------------------------------------------------------------ drawing
        public void Draw(Graphics g, float sc)
        {
            float p = P, H = Fx.Lerp(360, 170, p), yh = Yh(p), R = Rr(p), cx = Cx(p);
            double t = Clock;
            GraphicsState saved = g.Save();
            g.SetClip(new RectangleF(0, 60, 860, H), CombineMode.Intersect);
            g.TranslateTransform(0, 60);
            if (Env.HC)
            {
                g.FillRectangle(Fx.Br(Color.Black), 0, 0, 860, H);
                DrawDial(g, cx, yh - R, R, t, true);
                g.DrawLine(Fx.Pn(Color.White, 2, false), 0, H - 1, 860, H - 1);
                g.Restore(saved); return;
            }
            bool settledTall = p < .0005f, settledSlim = p > .9995f;
            if (settledTall) Blit(g, Layer(ref skyT, sc, 0, true), sc);
            else if (settledSlim) Blit(g, Layer(ref skyS, sc, 1, true), sc);
            else PaintSky(g, p);
            if (errTint > .004f) g.FillRectangle(Fx.Br(Color.FromArgb((int)(255 * .32 * errTint), 0xff, 0x2a, 0x50)), 0, 0, 860, yh);
            if (warnTint > .004f) g.FillRectangle(Fx.Br(Color.FromArgb((int)(255 * .20 * warnTint), 0xff, 0xa8, 0x1f)), 0, 0, 860, yh);
            bool drifts = !Env.Reduced && (Kind == "ok" || (Kind == "idle" && !SlimTarget && Base > .6f));
            DrawCirrus(g, yh, t, drifts);

            float br = Env.Reduced ? 0 : (float)Math.Sin(t * .9);
            float sr = R * 1.63f * (1 + .012f * br), scy = yh - R + R * .35f;
            using (LinearGradientBrush sg = new LinearGradientBrush(new RectangleF(cx - sr, scy - sr, sr * 2, sr * 2 + .01f), Pal.Orange, Pal.Pink, LinearGradientMode.Vertical))
                g.FillEllipse(sg, cx - sr, scy - sr, sr * 2, sr * 2);
            if (settledTall) Blit(g, Layer(ref gndT, sc, 0, false), sc);
            else if (settledSlim) Blit(g, Layer(ref gndS, sc, 1, false), sc);
            else PaintGround(g, p);
            if (Palms) DrawPalms(g, sc);
            DrawDial(g, cx, yh - R, R, t, false);
            // legibility veil over the lower 72 %: transparent -> rgba(21,15,30,.3) at 40 % -> .74, then the last 28 px melt into the window plum
            // five stops, blended between the tall and the slim hero (critic R14: slim = 0 at yh-20, .30 at yh+40, .55 at the subtitle top, .62 at the end; never above .62)
            float[] ty = { 100.8f, 152.6f, 204.5f, 282f, 360f }, ta = { 0, .15f, .30f, .52f, .74f }, sa = { 0, .22f, .5f, .56f, .62f };
            float tt = Math.Max(30f, Math.Min(150f, TextTop)); float[] sy = { tt - 48, tt - 22, tt, tt + 26, 170 };   // slim: the veil follows the text block (text-aware), never above .62
            float vy = (float)Math.Floor(Fx.Lerp(ty[0], sy[0], p) * sc) / sc, vh = H - vy;   // whole device pixels: no hairline at 125/150%
            using (LinearGradientBrush vb = new LinearGradientBrush(new RectangleF(0, vy, 860, vh + 1), Color.White, Color.White, LinearGradientMode.Vertical))
            {
                ColorBlend cb = new ColorBlend(5); cb.Colors = new Color[5]; cb.Positions = new float[5];
                for (int q = 0; q < 5; q++) { float yy = Fx.Lerp(ty[q], sy[q], p), aa = Fx.Lerp(ta[q], sa[q], p); cb.Colors[q] = Color.FromArgb((int)(255 * aa), 21, 15, 30); cb.Positions[q] = q == 0 ? 0 : q == 4 ? 1 : Fx.Clamp01((yy - vy) / vh); }
                vb.InterpolationColors = cb; g.FillRectangle(vb, 0, vy, 860, vh + 1);
            }            using (LinearGradientBrush mb = new LinearGradientBrush(new RectangleF(0, (float)Math.Floor((H - 28) * sc) / sc, 860, 29), Color.FromArgb(0, 42, 18, 64), Pal.Plum, LinearGradientMode.Vertical))
                g.FillRectangle(mb, 0, (float)Math.Floor((H - 28) * sc) / sc, 860, 29);            g.Restore(saved);
        }
        // ---- SPEC 13.5 cirrus: long thin lens-shaped streaks, gradient opacity 0 -> a -> 0 along the length, no blur, no birds
        static readonly Color Cream = Color.FromArgb(0xff, 0xf4, 0xe8), Violet = Color.FromArgb(0xa2, 0x3f, 0xe0);
        // group, x, dy, w, h, rot, violet, alpha
        static readonly float[][] Streaks = new float[][] {
            new float[] { 0, 40, 0, 340, 9, -4, 1, .55f }, new float[] { 0, 520, 10, 300, 7, -3, 1, .5f },
            new float[] { 1, 170, 0, 430, 8, -2, 0, .6f }, new float[] { 1, 590, 6, 250, 6, -5, 0, .55f }, new float[] { 1, 60, 26, 200, 4, -1, 0, .5f },
            new float[] { 2, 300, 0, 380, 6, 0, 0, .6f }, new float[] { 2, -20, 14, 260, 7, -2, 1, .5f } };
        static readonly float[] GroupY = { .14f, .30f, .50f }, GroupAmp = { 6, 10, 14 }, GroupSpeed = { .10f, .16f, .24f };
        static void DrawCirrus(Graphics g, float yh, double t, bool drift)
        {
            foreach (float[] s in Streaks)
            {
                int gi = (int)s[0]; float dx = drift ? (float)Math.Sin(t * GroupSpeed[gi]) * GroupAmp[gi] : 0;
                float x = s[1] + dx, y = yh * GroupY[gi] + s[2], w = s[3], h = s[4]; Color c = s[6] > 0 ? Violet : Cream; float a = s[7];
                GraphicsState st = g.Save(); g.TranslateTransform(x, y); g.RotateTransform(s[5]);
                using (GraphicsPath lens = new GraphicsPath())
                {
                    lens.AddBezier(0, 0, .3f * w, -h, .7f * w, -h, w, 0); lens.AddBezier(w, 0, .7f * w, h, .3f * w, h, 0, 0); lens.CloseFigure();
                    using (LinearGradientBrush b = new LinearGradientBrush(new PointF(0, 0), new PointF(w, 0), c, c))
                    {
                        ColorBlend cb = new ColorBlend(3); cb.Colors = new Color[] { Color.FromArgb(0, c), Color.FromArgb((int)(255 * a), c), Color.FromArgb(0, c) }; cb.Positions = new float[] { 0, .5f, 1 };
                        b.InterpolationColors = cb; g.FillPath(b, lens);
                    }
                }
                g.Restore(st);
            }
            using (LinearGradientBrush b = new LinearGradientBrush(new PointF(70, 70), new PointF(450, 70), Cream, Cream))
            {
                ColorBlend cb = new ColorBlend(3); cb.Colors = new Color[] { Color.FromArgb(0, Cream), Color.FromArgb((int)(255 * .7), Cream), Color.FromArgb(0, Cream) }; cb.Positions = new float[] { 0, .5f, 1 };
                b.InterpolationColors = cb;
                if (yh > 150) { GraphicsState st = g.Save(); g.TranslateTransform(70, 70); g.RotateTransform(-9); using (Pen pn = new Pen(b, 1.6f)) g.DrawLine(pn, 0, 0, 380, 0); g.Restore(st); }
            }
        }
        // ---- SPEC 13.6b palms v6: four trimmed PNG layers (the owner's own artwork, stored at 2x), baked per DPI scale into two 860x236 layers:
        //      N = the two big palms (always), M = the two small palms (fade out when the headline wraps and on error / warning heroes).
        public static bool Palms = true;   // owner decision: ON in v1 (hidden in High Contrast and on the slim hero; static in reduced motion); --no-palms for tests
        public bool Wrapped; public float TextTop = 100;   // set by the scene: hero-local y of the headline block top               // set by the scene: the headline needs two lines
        float mFade = 1; Bitmap palmN, palmM; float palmScale;
        static void PutLayer(Graphics g, string name, float x, float y, float w, float h, bool mirror)
        {
            using (Bitmap src = Brand.Art(name))
            {
                if (src == null) return;
                if (mirror) g.DrawImage(src, new RectangleF(x + w, y, -w, h), new RectangleF(0, 0, src.Width, src.Height), GraphicsUnit.Pixel);
                else g.DrawImage(src, new RectangleF(x, y, w, h), new RectangleF(0, 0, src.Width, src.Height), GraphicsUnit.Pixel);
            }
        }
        void BakePalms(float sc)
        {
            if (palmN != null && palmScale == sc) return;
            if (palmN != null) palmN.Dispose(); if (palmM != null) palmM.Dispose();
            int w = (int)Math.Ceiling(860 * sc), h = (int)Math.Ceiling(236 * sc);
            palmN = new Bitmap(w, h, PixelFormat.Format32bppPArgb); palmM = new Bitmap(w, h, PixelFormat.Format32bppPArgb); palmScale = sc;
            using (Graphics g = Graphics.FromImage(palmN)) { g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.ScaleTransform(sc, sc); PutLayer(g, "palm_big_a", -10, 70, 150, 144, false); PutLayer(g, "palm_big_b", 742, 70, 119, 144, false); }
            using (Graphics g = Graphics.FromImage(palmM)) { g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.ScaleTransform(sc, sc); PutLayer(g, "palm_small_b", 176, 128, 71, 86, false); PutLayer(g, "palm_small_a", 781 - 77, 140, 77, 74, true); }
        }
        void DrawPalms(Graphics g, float sc)
        {
            float vis = 1 - P; if (vis < .01f || Env.HC) return;
            BakePalms(sc);
            DrawLayer(g, palmN, sc, vis);
            if (mFade > .01f) DrawLayer(g, palmM, sc, vis * mFade);
        }
        static void DrawLayer(Graphics g, Bitmap b, float sc, float alpha)
        {
            using (System.Drawing.Imaging.ImageAttributes ia = new System.Drawing.Imaging.ImageAttributes())
            {
                System.Drawing.Imaging.ColorMatrix cm = new System.Drawing.Imaging.ColorMatrix(); cm.Matrix33 = alpha; ia.SetColorMatrix(cm);
                InterpolationMode im = g.InterpolationMode; g.InterpolationMode = InterpolationMode.NearestNeighbor; PixelOffsetMode po = g.PixelOffsetMode; g.PixelOffsetMode = PixelOffsetMode.Half;
                g.DrawImage(b, new Rectangle(0, 0, (int)(b.Width / sc + .5f), (int)(b.Height / sc + .5f)), 0, 0, b.Width, b.Height, GraphicsUnit.Pixel, ia);
                g.InterpolationMode = im; g.PixelOffsetMode = po;
            }
        }        static void Blit(Graphics g, Bitmap b, float sc)
        {
            InterpolationMode im = g.InterpolationMode; PixelOffsetMode po = g.PixelOffsetMode; CompositingQuality cq = g.CompositingQuality;
            g.InterpolationMode = InterpolationMode.NearestNeighbor; g.PixelOffsetMode = PixelOffsetMode.Half; g.CompositingQuality = CompositingQuality.HighSpeed;
            g.DrawImage(b, new RectangleF(0, 0, b.Width / sc, b.Height / sc), new RectangleF(0, 0, b.Width, b.Height), GraphicsUnit.Pixel);
            g.InterpolationMode = im; g.PixelOffsetMode = po; g.CompositingQuality = cq;
        }
        // ------------------------------------------------------------------ the dial (unit geometry R = 100)
        static GraphicsPath[] chunks; static Color[] chunkCol; static PointF[][] cracks; static float[][] crackLen; static GraphicsPath trackPath, rimPath, facePath;
        static void Build()
        {
            if (chunks != null) return;
            chunks = new GraphicsPath[54]; chunkCol = new Color[54];
            for (int i = 0; i < 54; i++)
            {
                float a0 = 135 + i * 5 - (i > 0 ? .3f : 0), a1 = 135 + (i + 1) * 5 + (i < 53 ? .3f : 0);
                GraphicsPath gp = new GraphicsPath(); gp.AddArc(-93, -93, 186, 186, a0, a1 - a0); chunks[i] = gp;
                chunkCol[i] = RingCol((i + .5f) / 54f);
            }
            trackPath = new GraphicsPath(); trackPath.AddArc(-93, -93, 186, 186, 135, 270);
            rimPath = new GraphicsPath(); rimPath.AddArc(-97, -97, 194, 194, 150, 60);
            facePath = new GraphicsPath(); facePath.AddEllipse(-145.5f, -23.3f - 145.5f, 291, 291);
            cracks = new PointF[][] {
                new PointF[] { Pt(0,0), Pt(16,-22), Pt(12,-44), Pt(28,-66) },
                new PointF[] { Pt(0,0), Pt(-24,-10), Pt(-44,-36), Pt(-70,-44) },
                new PointF[] { Pt(0,0), Pt(22,14), Pt(30,40), Pt(46,58) },
                new PointF[] { Pt(16,-22), Pt(40,-26), Pt(58,-42) },
                new PointF[] { Pt(-24,-10), Pt(-38,8), Pt(-62,14) } };
            crackLen = new float[cracks.Length][];
            for (int i = 0; i < cracks.Length; i++)
            {
                crackLen[i] = new float[cracks[i].Length - 1];
                for (int j = 0; j < crackLen[i].Length; j++) { float dx = cracks[i][j + 1].X - cracks[i][j].X, dy = cracks[i][j + 1].Y - cracks[i][j].Y; crackLen[i][j] = (float)Math.Sqrt(dx * dx + dy * dy); }
            }
        }
        static PointF Pt(float x, float y) { return new PointF(x, y); }
        // the HERO dial only uses the in-game Dusk dial colours (guardian rule D5b); sky, sun and UI stay on the brand palette
        static readonly Color DialA = Color.FromArgb(0x8f, 0x7c, 0xf0), DialB = Color.FromArgb(0xfa, 0x53, 0xd5), DialC = Color.FromArgb(0xff, 0x6a, 0x10), DialNeedle = Color.FromArgb(0xff, 0x43, 0x76), DialHub = Color.FromArgb(0xff, 0x7a, 0x00);
        static Color RingCol(float u)   // pink -> purple -> orange
        {
            return u <= .5f ? Fx.Mix(DialA, DialB, u / .5f) : Fx.Mix(DialB, DialC, (u - .5f) / .5f);
        }
        static PointF[] Partial(PointF[] pts, float[] len, float frac)
        {
            float total = 0; foreach (float l in len) total += l; float want = total * frac, acc = 0;
            List<PointF> o = new List<PointF>(); o.Add(pts[0]);
            for (int i = 0; i < len.Length; i++)
            {
                if (acc + len[i] <= want + .0001f) { o.Add(pts[i + 1]); acc += len[i]; continue; }
                float f = (want - acc) / len[i]; o.Add(new PointF(pts[i].X + (pts[i + 1].X - pts[i].X) * f, pts[i].Y + (pts[i + 1].Y - pts[i].Y) * f)); break;
            }
            return o.ToArray();
        }

        void DrawDial(Graphics g, float cx, float cy, float R, double t, bool hc)
        {
            Build();
            GraphicsState st = g.Save(); g.TranslateTransform(cx, cy); float u = R / 100f; g.ScaleTransform(u, u);
            float minw = 1f / u;    // strokes never thinner than 1 device px at logical scale
            double e = KindT; string kind = Kind; bool err = kind == "err", warn = kind == "warn", ok = kind == "ok";
            if (Env.Reduced) e = 99;
            // face
            if (hc) { g.FillEllipse(Fx.Br(Color.Black), -97, -97, 194, 194); g.DrawEllipse(Fx.Pn(Color.White, Math.Max(2.5f, minw), false), -97, -97, 194, 194); }
            else
            {
                using (PathGradientBrush pg = new PathGradientBrush(facePath))
                {
                    pg.CenterPoint = new PointF(0, -23.3f); pg.CenterColor = Pal.Plum; pg.SurroundColors = new Color[] { Pal.Deep };
                    g.FillEllipse(pg, -97, -97, 194, 194);
                }
                g.DrawEllipse(Fx.Pn(Color.FromArgb((int)(255 * .12), 255, 255, 255), Math.Max(1, minw), false), -97, -97, 194, 194);
            }
            // track
            Color trk = hc ? Color.White : err ? Fx.A(Pal.Err, .35) : Fx.A(Color.White, .14);
            g.DrawPath(Fx.Pn(trk, Math.Max(14, minw), true), trackPath);
            // lit chunks
            float v = Math.Max(-.1f, Math.Min(1.06f, V + Jitter)); int lit = (int)Math.Round(v * 54); if (lit > 54) lit = 54; if (lit < 0) lit = 0;
            for (int i = 0; i < lit; i++)
            {
                Color cc = hc ? Pal.HcYellow : err ? Pal.Err : warn ? Pal.Warn : chunkCol[i];
                g.DrawPath(Fx.Pn(cc, 14, false), chunks[i]);
            }
            // ticks (turn green one by one on success)
            for (int i = 0; i < 28; i++)
            {
                bool mj = i % 3 == 0; double a = (135 + i * 10) * Math.PI / 180; float r0 = 79, r1 = 79 - (mj ? 17 : 9);
                Color tc = hc ? Color.White : Fx.A(Pal.Cream, mj ? .75 : .35);
                // success: the ticks stay cream (SPEC 13.15 revision: no green on the hero dial)
                g.DrawLine(Fx.Pn(tc, Math.Max(mj ? 3 : 1.8f, minw)), (float)(r0 * Math.Cos(a)), (float)(r0 * Math.Sin(a)), (float)(r1 * Math.Cos(a)), (float)(r1 * Math.Sin(a)));
            }
            // warning: dashed amber arc + cone (shape coding), opacity pulse twice
            if (warn)
            {
                double op = 1; if (!Env.Reduced && e < 3.2) { double ph = (e % 1.6) / 1.6; op = ph < .5 ? 1 - .45 * Fx.InOut((float)(ph / .5)) : .55 + .45 * Fx.InOut((float)((ph - .5) / .5)); }
                Color wc = hc ? Pal.HcYellow : Fx.A(Pal.Warn, op);
                Pen dp = new Pen(wc, 14); dp.DashStyle = DashStyle.Custom; dp.DashPattern = new float[] { 7f / 14f, 5f / 14f }; dp.DashCap = DashCap.Flat;
                g.DrawArc(dp, -93, -93, 186, 186, 135 + 270 * .78f, 270 * .22f); dp.Dispose();
                double ea = 405 * Math.PI / 180; float ex = (float)(93 * Math.Cos(ea)), ey = (float)(93 * Math.Sin(ea));
                g.FillPolygon(Fx.Br(wc), new PointF[] { Pt(ex, ey), Pt(ex - 6, ey - 14), Pt(ex + 6, ey - 14) });
            }
            // success (SPEC 13.15): one soft glow pulse behind the needle
            if (ok && !hc && !Env.Reduced && e > .6 && e < 1.4) { float gk = (float)((e - .6) / .8); float ga = gk < .5f ? gk / .5f : (1 - gk) / .5f; g.FillEllipse(Fx.Br(Fx.A(Pal.Cream, .18 * ga)), -104, -104, 208, 208); }
            // needle + hub (stays in place on success; the hub turns into the green check disc below)
            float ns = 1, na = 1;
            if (ns > .003f)
            {
                GraphicsState s2 = g.Save(); g.ScaleTransform(ns, ns);
                g.RotateTransform(135 + 270 * v);
                g.FillPolygon(Fx.Br(Fx.A(hc ? Color.White : DialNeedle, na)), new PointF[] { Pt(-14, -3.5f), Pt(80, -1), Pt(80, 1), Pt(-14, 3.5f) });
                if (hc) g.FillPolygon(Fx.Br(Fx.A(Pal.HcYellow, na)), new PointF[] { Pt(53, -2.6f), Pt(80, -1), Pt(80, 1), Pt(53, 2.6f) });
                g.Restore(s2);
                GraphicsState s3 = g.Save(); g.ScaleTransform(ns, ns);
                g.FillEllipse(Fx.Br(Fx.A(hc ? Color.Black : Pal.Deep, na)), -12, -12, 24, 24); g.DrawEllipse(Fx.Pn(Fx.A(hc ? Color.White : DialHub, na), 3, false), -12, -12, 24, 24);
                g.FillEllipse(Fx.Br(Fx.A(hc ? Color.White : DialHub, na)), -4, -4, 8, 8); g.Restore(s3);
            }
            // cracked dial (error): red rim arc + five hairline cracks, drawn in one after another
            if (err)
            {
                g.DrawPath(Fx.Pn(hc ? Pal.HcYellow : Pal.Err, 5, true), rimPath);
                for (int i = 0; i < cracks.Length; i++)
                {
                    float f = Env.Reduced ? 1 : Fx.Out((float)((e - (.38 + .09 * i)) / .16));
                    if (f <= 0) continue;
                    PointF[] pts = f >= 1 ? cracks[i] : Partial(cracks[i], crackLen[i], f);
                    if (pts.Length >= 2) g.DrawLines(Fx.Pn(hc ? Color.White : Color.FromArgb((int)(255 * .75), 0xff, 0xf3, 0xe6), Math.Max(1.9f, minw)), pts);
                }
            }
            // success (SPEC 13.15): closing halo, green hub disc with a dark check, three sparks
            if (ok)
            {
                if (!hc)
                {
                    float hk = Env.Reduced ? 1 : Fx.Clamp01((float)((e - .6) / .5));
                    if (hk > .001f) g.DrawArc(Fx.Pn(Pal.Cream, 3, true), -106, -106, 212, 212, 135, 360 * Fx.Out(hk) - .01f);
                    float dkf = Env.Reduced ? 1 : Fx.Clamp01((float)((e - .8) / .45));
                    if (dkf > 0)
                    {   // five cream dots on the upper arc, they fade in and stay
                        float[] da = { 220, 245, 270, 295, 320 }, dr = { 2.2f, 2.8f, 3.4f, 2.8f, 2.2f };
                        for (int i = 0; i < 5; i++) { double a = da[i] * Math.PI / 180; g.FillEllipse(Fx.Br(Fx.A(Pal.Cream, Fx.Out(dkf))), (float)(114 * Math.Cos(a)) - dr[i], (float)(114 * Math.Sin(a)) - dr[i], 2 * dr[i], 2 * dr[i]); }
                    }
                }                float dk = Env.Reduced ? 1 : Fx.Clamp01((float)((e - .55) / .32));
                if (dk > 0)
                {
                    float ds = .3f + .7f * (float)(1 + 1.4 * Math.Pow(dk - 1, 3) + .4 * Math.Pow(dk - 1, 2)) ; if (dk >= 1) ds = 1;   // back-out: a small overshoot
                    g.FillEllipse(Fx.Br(hc ? Color.White : Pal.Cream), -19 * ds, -19 * ds, 38 * ds, 38 * ds);
                    float ck = Env.Reduced ? 1 : Fx.Clamp01((float)((e - .8) / .28));
                    if (ck > .001f)
                    {
                        PointF[] cp = new PointF[] { Pt(-12, 1), Pt(-4, 9), Pt(13, -9) }; float[] cl2 = new float[] { Dist(cp[0], cp[1]), Dist(cp[1], cp[2]) };
                        PointF[] part = ck >= 1 ? cp : Partial(cp, cl2, ck);
                        if (part.Length >= 2) g.DrawLines(Fx.Pn(hc ? Color.Black : Fx.Rgb("#150f1e"), 5, true), part);
                    }
                }
            }
            g.Restore(st);
        }
        static float Bez0(double x) { return Fx.Bez(0f, 0f, .58f, 1f, (float)x); }
        static float Dist(PointF a, PointF b) { float dx = a.X - b.X, dy = a.Y - b.Y; return (float)Math.Sqrt(dx * dx + dy * dy); }
    }
}
