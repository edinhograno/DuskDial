// The installer window scene: layout of one View in a 860x580 logical space, animation clock, painting, hit-testing and keyboard focus.
// No WinForms control logic lives here; Canvas (Win.cs) forwards input and paints the scene with Graphics.ScaleTransform(dpi scale).
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Text;

namespace DuskDial.Setup
{
    public sealed class Scene
    {
        // ---- layout constants (SPEC 13.1 / 13.4)
        public const float W = 860, Hh = 580, TopH = 60, FootTop = 540;
        public const float PadX = 38, BodyPadTop = 10, SlimHeadMax = 540, TallWrapMax = 400;

        public readonly Hero Hero = new Hero();
        public double Clock;
        public View V;
        public Action<string> OnLang; public Action OnMin, OnClose;
        public string Lang = "pt"; public string Version = "v0.1.0";
        public float SearchTarget, InstallTarget;
        float dispSearch, dispInstall; public bool Rewind;   // Rewind: a big drop of the install target is animated (undo) instead of snapped
        public bool KeyFocus = false;
        public string FocusId;
        string hoverId, pressedId;
        public Wd Hover { get { return FindById(hoverId); } }

        // laid out pieces
        readonly List<Wd> order = new List<Wd>(), chrome = new List<Wd>(), modalWd = new List<Wd>();
        Wd langPt, langEn, wMin, wClose; public bool NativeFrame;   // High Contrast: the system draws the title bar, minimise and close
        List<string> headLines = new List<string>(), subLines = new List<string>(); string sub2;
        float headSize = 56, headLh = 58, headMaxW = 794, subLh = 21, subPx = 15, headBlockH;
        float actsLeft = 822;
        List<string> modalLines = new List<string>(); RectangleF dlg;
        public readonly List<string> Violations = new List<string>();
        double age; float modalA; public double Age { get { return age; } }
        Bitmap shadow; float shadowSc; float shadowBlockH; string shadowKey;
        // top bar
        readonly Color[] tabFill = new Color[4], tabText = new Color[4];
        string[] tabLabel = new string[4]; int[] tabState = new int[4]; int tabCount; bool rmFlow;
        List<HintRun> hint = new List<HintRun>(); float hintW;
        public string Announce;   // set when the screen changes (screen readers)

        public Scene() { Hero.Intro = false; }

        public void SnapProgress(float search, float install) { SearchTarget = dispSearch = search; InstallTarget = dispInstall = install; Hero.Progress = install; }
        public float Disp(string src) { return src == "install" ? dispInstall : dispSearch; }
        public float HeroH { get { return Hero.H; } }
        float BodyTop { get { return TopH + Hero.H; } }

        // ================================================================== layout
        public void SetView(View v, bool newScreen)
        {
            Dictionary<string, Wd> old = new Dictionary<string, Wd>();
            if (V != null) foreach (Wd w in AllWd()) old[w.Id] = w;
            V = v; Violations.Clear();
            Hero.SlimTarget = v.Slim;
            if (newScreen)
            {
                age = 0; Hero.Intro = v.Intro;
                if (v.Intro) { Hero.V = 0; Hero.Vel = 0; }
                bool restart = v.Kind == "ok" || v.Kind == "err" || v.Kind == "warn";
                Hero.SetKind(v.Kind, v.Base, restart);
                if (v.Id == "x_confirm") { }
                Announce = v.Title ?? v.Head;
            }
            else Hero.SetKind(v.Kind, v.Base, false);
            LayoutAll();
            foreach (Wd w in AllWd()) { Wd o; if (old.TryGetValue(w.Id, out o)) { w.Hov = o.Hov; w.Prs = o.Prs; w.Foc = o.Foc; } }
            if (newScreen || FocusId == null || FindById(FocusId) == null) FocusId = v.FocusId ?? v.DefaultId;
            if (FindById(FocusId) == null || !FindById(FocusId).Enabled) FocusId = FirstFocusable();
            // tab capsule colour targets
            if (newScreen) { for (int i = 0; i < 4; i++) { tabFill[i] = TargetFill(i); tabText[i] = TargetText(i); } }
        }
        string FirstFocusable() { foreach (Wd w in order) if (w.Enabled && w.Tab) return w.Id; return null; }

        float BtnW(Wd w, bool slim)
        {
            Font f = Txt.F(slim ? 16 : 17, false); float pad = slim ? 24 : 30;
            return 4 + 2 * pad + Txt.W(w.Label, f) + (w.Icon != null ? 28 : 0);
        }
        void LayoutAll()
        {
            View v = V; order.Clear(); chrome.Clear(); modalWd.Clear();
            // ---- buttons (acts)
            bool slim = v.Slim; float bh = slim ? 44 : 50; float right = 822; actsLeft = 860;
            List<Wd> acts = new List<Wd>(); if (v.Ghost != null) acts.Add(v.Ghost); if (v.Primary != null) acts.Add(v.Primary);
            float total = 0; foreach (Wd w in acts) total += BtnW(w, slim); if (acts.Count > 1) total += 12 * (acts.Count - 1);
            if (acts.Count > 0 && !v.Modal) { actsLeft = right - total; float x = actsLeft; foreach (Wd w in acts) { float bw = BtnW(w, slim); w.R = new RectangleF(x, 0, bw, bh); w.Group = Grp.Acts; x += bw + 12; } }
            else if (acts.Count > 0) { float x = right - total; foreach (Wd w in acts) { float bw = BtnW(w, slim); w.R = new RectangleF(x, 0, bw, bh); w.Group = Grp.Acts; x += bw + 12; } actsLeft = 860; }
            // ---- headline fit (SPEC 13.3)
            float maxW = actsLeft - PadX - 28; if (slim) maxW = Math.Min(maxW, SlimHeadMax); headMaxW = maxW;
            float sz = slim ? 38 : 56, min = slim ? 28 : 30; string head = v.Head ?? "";
            while (Txt.TrackedW(head, Txt.F(sz, true), -.01f * sz) > maxW && sz > min) sz -= 2;
            headLines = new List<string>(); headLines.Add(head);
            if (Txt.TrackedW(head, Txt.F(sz, true), -.01f * sz) > maxW)
            {
                float wrapW = slim ? maxW : Math.Min(maxW, TallWrapMax); float w2 = sz;
                headLines = Txt.Wrap(head, Txt.F(w2, true), wrapW * .99f);
                while (headLines.Count > 2 && w2 > 24) { w2 -= 2; headLines = Txt.Wrap(head, Txt.F(w2, true), wrapW * .99f); }
                sz = w2;
                if (headLines.Count > 2) Violations.Add("headline needs " + headLines.Count + " lines");
            }
            headSize = sz; headLh = sz * 1.04f; Hero.Wrapped = headLines.Count > 1;
            subPx = slim ? 14 : 15; subLh = slim ? 19 : 21;
            subLines = string.IsNullOrEmpty(v.Sub) ? new List<string>() : Txt.Wrap(v.Sub, Txt.F(subPx, false), maxW);
            if (subLines.Count > 2) { Violations.Add("subtitle needs " + subLines.Count + " lines"); }
            headBlockH = headLines.Count * headLh + 2 + (subLines.Count > 0 ? 6 + Math.Min(2, subLines.Count) * subLh : 0);
            sub2 = string.IsNullOrEmpty(v.Sub2) ? null : Txt.MidFit(v.Sub2, Txt.Mono(13, false), maxW);
            if (sub2 != null) headBlockH += 8 + 18;
            Hero.TextTop = (v.Slim ? 170 : 360) - 24 - headBlockH;
            // ---- body blocks
            float y = 0; List<Wd> bodyW = new List<Wd>();
            foreach (Block b in v.Body)
            {
                b.Layout(W - 2 * PadX); b.Y = y; y += b.H;
                foreach (Wd w in b.Widgets()) { w.Owner = b; w.Group = Grp.Body; bodyW.Add(w); }
            }
            float avail = FootTop - (TopH + (slim ? 170 : 360)) - BodyPadTop - 14;
            if (y > avail + .5f)
            {   // like the preview (flex-shrink on the list): the list gives up height first, down to 60 px
                foreach (Block b in v.Body)
                {
                    BList l = b as BList; if (l == null || y <= avail + .5f) continue;
                    float cut = Math.Min(y - avail, Math.Max(0, l.ViewH - 60)); if (cut <= 0) continue;
                    l.MaxH = l.ViewH - cut; l.Layout(W - 2 * PadX);
                    y = 0; foreach (Block b2 in v.Body) { b2.Y = y; y += b2.H; }
                }
            }
            bodyContentH = y;
            if (y > avail + .5f) Violations.Add("body content " + Math.Round(y) + " px does not fit " + Math.Round(avail) + " px");
            foreach (Block b in v.Body) { BList l = b as BList; if (l != null && l.ViewH > 0 && b.Y + l.ViewH > avail + .5f) Violations.Add("list ends past the body area"); }
            // ---- footer
            LayoutFoot();
            // ---- chrome: language switch, minimise, close
            if (langPt == null)
            {
                langPt = new Wd("lang-pt", WK.Lang, Grp.Chrome); langPt.Label = "PT"; langPt.Name = "Português";
                langEn = new Wd("lang-en", WK.Lang, Grp.Chrome); langEn.Label = "EN"; langEn.Name = "English";
                wMin = new Wd("min", WK.Min, Grp.Chrome); wClose = new Wd("close", WK.Close, Grp.Chrome);
                langPt.Click = delegate { if (OnLang != null) OnLang("pt"); }; langEn.Click = delegate { if (OnLang != null) OnLang("en"); };
                wMin.Click = delegate { if (OnMin != null) OnMin(); }; wClose.Click = delegate { if (OnClose != null) OnClose(); };
            }
            wMin.Name = S.T("minb"); wClose.Name = S.T("closeb"); wMin.Label = wMin.Name; wClose.Label = wClose.Name;
            Font lf = Txt.F(14, false); float pw = Txt.W("PT", lf) + 28, ew = Txt.W("EN", lf) + 28;
            langPt.R = new RectangleF(675, 17, pw, 26); langEn.R = new RectangleF(675 + pw, 17, ew, 26); langPt.On = Lang == "pt"; langEn.On = Lang == "en";
            langBox = new RectangleF(672, 14, 6 + pw + ew, 32);
            wMin.R = new RectangleF(772, 0, 44, 60); wClose.R = new RectangleF(816, 0, 44, 60);   // 44x60 targets flush right; glyphs centre on y = 30, the header axis
            if (NativeFrame) chrome.AddRange(new Wd[] { langPt, langEn }); else chrome.AddRange(new Wd[] { langPt, langEn, wMin, wClose });
            // ---- tab order: body, ghost, primary, footer links, then the window chrome
            order.AddRange(bodyW); if (v.Ghost != null) order.Add(v.Ghost); if (v.Primary != null) order.Add(v.Primary);
            foreach (Wd w in v.FootLinks) order.Add(w);
            order.AddRange(chrome);
            // ---- modal dialog
            if (v.Modal)
            {
                Font h2 = Txt.F(24, true), pf = Txt.F(15, false); float dw = 580, inner = dw - 52;
                modalLines = Txt.Wrap(v.ModalText ?? "", pf, inner);
                Wd keep = v.ModalKeep, stop = v.ModalStop; float bh2 = 44, f16 = 16;
                float kw = 4 + 44 + Txt.W(keep.Label, Txt.F(f16, false)), sw = 4 + 44 + Txt.W(stop.Label, Txt.F(f16, false));
                bool stack = kw + sw + 12 > inner;
                float dh = 2 + 24 + 28 + 8 + modalLines.Count * 22 + 18 + (stack ? 2 * bh2 + 12 : bh2) + 24;
                dlg = new RectangleF((W - dw) / 2, TopH + (Hh - TopH - dh) / 2, dw, dh);
                float by = dlg.Bottom - 1 - 24 - (stack ? 2 * bh2 + 12 : bh2), rx = dlg.Right - 1 - 26;
                if (stack) { keep.R = new RectangleF(rx - kw, by + bh2 + 12, kw, bh2); stop.R = new RectangleF(rx - sw, by, sw, bh2); }
                else { keep.R = new RectangleF(rx - kw, by, kw, bh2); stop.R = new RectangleF(rx - kw - 12 - sw, by, sw, bh2); }
                keep.Group = Grp.Chrome; stop.Group = Grp.Chrome; keep.Style = "pri"; stop.Style = "sec";
                modalWd.Add(stop); modalWd.Add(keep);
            }
            tabCount = 0; BuildTabs();
        }
        float bodyContentH; RectangleF langBox;

        void LayoutFoot()
        {
            float x = PadX; footVerW = Txt.W(Version, Txt.F(13, false)); x += footVerW + 10;
            foreach (Wd w in V.FootLinks) { float lw = Txt.W(w.Label, Txt.F(13, false)) + 12; w.R = new RectangleF(x, FootTop + 10, lw, 20); w.Group = Grp.Foot; x += lw + 10; }
            footLeftEnd = x;
            hint = V.Hint ?? new List<HintRun>(); RelayHint();
        }
        float footVerW, footLeftEnd;
        public void UpdateHint(List<HintRun> h) { hint = h ?? new List<HintRun>(); RelayHint(); }
        List<HintRun> hintDraw = new List<HintRun>();
        void RelayHint()
        {
            // measure runs; the hint is right aligned inside 440 px and may end with an ellipsis (the only place allowed)
            Font f = Txt.F(13, false); float max = Math.Min(440, 860 - 32 - footLeftEnd - 16); hintDraw = new List<HintRun>(); float used = 0;
            foreach (HintRun r in hint)
            {
                float iw = r.Icon != null ? 14 + 8 : 0; string t = r.Text ?? ""; Font rf = r.Mono ? Txt.Mono(13, false) : f;
                float tw = Txt.W(t, rf);
                if (used + iw + tw > max) { t = Txt.Ellipsize(t, rf, Math.Max(0, max - used - iw)); tw = Txt.W(t, rf); hintDraw.Add(new HintRun(t, r.Bold, r.Icon) { Mono = r.Mono }); used += iw + tw; break; }
                hintDraw.Add(new HintRun(t, r.Bold, r.Icon) { Mono = r.Mono }); used += iw + tw;
            }
            hintW = used;
        }

        // ---- top bar tabs
        void BuildTabs()
        {
            View v = V; string k = v.Kind; rmFlow = false;
            for (int i = 0; i < 4; i++) { tabLabel[i] = null; tabState[i] = 0; }
            if (v.Step < 0)
            {
                rmFlow = false; tabCount = 1;   // every uninstall screen gets the capsule (plain "Remover" = the active cream pill)
                tabLabel[0] = k == "ok" ? S.T(V.Id == "u_done" && V.Head == S.T("ud_h1") ? "c_rst" : "c_rmd") : k == "err" ? S.T("c_err") : k == "warn" ? S.T("c_warn") : S.T("c_rm");
                tabState[0] = k == "ok" ? 2 : k == "err" ? 3 : k == "warn" ? 4 : 1;   // 1 on, 2 done, 3 err, 4 warn, 5 plain
            }
            else if (v.Step > 0)
            {
                tabCount = 4;
                for (int i = 1; i <= 4; i++)
                {
                    int st = i < v.Step ? 2 : i == v.Step ? 1 : 0; string lab = S.T("nv" + i);
                    if (i == v.Step && k == "err") { st = 3; lab = S.T("c_err"); } else if (i == v.Step && k == "warn") { st = 4; lab = S.T("c_warn"); } else if (i == v.Step && k == "ok") st = 2;
                    tabLabel[i - 1] = lab; tabState[i - 1] = st;
                }
            }
            else tabCount = 0;
        }
        Color TargetFill(int i)
        {
            int st = tabState[i];
            bool solo = st == 2 && tabCount == 1;   // "Removido" / "Restaurado": a cream pill with a dark disc holding the green check (SPEC 13.16)
            if (Env.HC) return st == 1 || solo ? Color.White : Color.Transparent;
            return st == 1 || solo ? Pal.Cream : st == 3 ? Pal.Err : st == 4 ? Pal.Warn : Color.FromArgb(0, 255, 244, 232);
        }
        Color TargetText(int i)
        {
            int st = tabState[i];
            bool solo = st == 2 && tabCount == 1;
            if (Env.HC) return st == 1 || solo ? Color.Black : (st == 3 || st == 4) ? Pal.HcYellow : Color.White;
            return st == 1 || solo ? Pal.Plum : st == 2 ? (rmFlow ? Pal.Ok : Fx.Rgb("#d9c6ee")) : (st == 3 || st == 4) ? Pal.Deep : Color.White;
        }

        // ================================================================== animation
        public bool Tick(float dt, double clock)
        {
            Clock = clock; if (dt > .05f) dt = .05f;
            bool busy = Hero.Update(dt, clock);
            age += dt;
            float entDur = Env.Reduced ? .12f : .28f;
            if (age < entDur + .02) busy = true;
            float mt = V != null && V.Modal ? 1 : 0; float mstep = Env.Reduced ? 1 : Math.Min(1, dt / .2f);
            if (Math.Abs(modalA - mt) > .002f) { modalA += (mt - modalA) * mstep; busy = true; } else modalA = mt;
            // progress smoothing: pv += (target - pv) * (1 - exp(-10 dt)), never backwards
            float k = Env.Reduced ? 1 : (float)(1 - Math.Exp(-10 * dt));
            float ds = dispSearch + (SearchTarget - dispSearch) * k, di = dispInstall + (InstallTarget - dispInstall) * k;
            if (SearchTarget < dispSearch - 30) ds = SearchTarget; if (InstallTarget < dispInstall - 30 && !Rewind) di = InstallTarget;
            if (Math.Abs(ds - dispSearch) > .05f || Math.Abs(di - dispInstall) > .05f) busy = true;
            dispSearch = ds; dispInstall = di; Hero.Progress = dispInstall;
            // widget hover / press / focus easing (140 / 120 / 120 ms)
            foreach (Wd w in AllWd())
            {
                float th = (w.Id == hoverId && w.Enabled) ? 1 : 0, tp = (w.Id == pressedId && w.Enabled) ? 1 : 0, tf = (w.Id == FocusId && KeyFocus) ? 1 : 0;
                w.Hov = Step(w.Hov, th, dt, .14f); w.Prs = Step(w.Prs, tp, dt, .12f); w.Foc = Step(w.Foc, tf, dt, .12f);
                if (Math.Abs(w.Hov - th) > .01f || Math.Abs(w.Prs - tp) > .01f || Math.Abs(w.Foc - tf) > .01f) busy = true;
            }
            // tab capsule colours (200 ms)
            float tk = Env.Reduced ? 1 : Math.Min(1, dt / .07f);
            for (int i = 0; i < 4; i++)
            {
                Color tf2 = TargetFill(i), tt = TargetText(i);
                if (tabFill[i] != tf2 || tabText[i] != tt) { tabFill[i] = Fx.Mix(tabFill[i], tf2, tk); tabText[i] = Fx.Mix(tabText[i], tt, tk); if (Math.Abs(tabFill[i].A - tf2.A) + Math.Abs(tabFill[i].R - tf2.R) < 3) { tabFill[i] = tf2; tabText[i] = tt; } busy = true; }
            }
            return busy || Hero.KindAnimating || Hero.NeedleMoving;
        }
        static float Step(float cur, float target, float dt, float dur)
        {
            if (Env.Reduced) return target;
            float d = dt / dur; if (cur < target) return Math.Min(target, cur + d); return Math.Max(target, cur - d);
        }
        IEnumerable<Wd> AllWd() { foreach (Wd w in order) yield return w; foreach (Wd w in modalWd) yield return w; }
        public bool NeedsIdleFrames { get { return !Env.Reduced; } }

        // ================================================================== geometry helpers
        public RectangleF Abs(Wd w)
        {
            RectangleF r = w.R;
            switch (w.Group)
            {
                case Grp.Body:
                    r.X += PadX; r.Y += BodyTop + BodyPadTop + (w.Owner != null ? w.Owner.Y : 0) - (w.Host != null ? w.Host.Scroll : 0); break;
                case Grp.Acts: r.Y += TopH + Hero.H - (V.Slim ? 70 : 76); break;
                case Grp.Foot: break;
                default: break;
            }
            return r;
        }
        public bool Visible(Wd w)
        {
            if (w.Host == null) return true;
            RectangleF r = Abs(w); float top = BodyTop + BodyPadTop + w.Owner.Y, bot = top + w.Host.ViewH;
            return r.Bottom > top + 1 && r.Top < bot - 1;
        }
        Wd FindById(string id) { if (id == null) return null; foreach (Wd w in AllWd()) if (w.Id == id) return w; return null; }

        // ================================================================== painting
        public void Paint(Graphics g, float sc, RectangleF clip)
        {
            View v = V; if (v == null) return;
            g.SmoothingMode = SmoothingMode.AntiAlias; g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAlias;
            g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.PixelOffsetMode = PixelOffsetMode.HighQuality;
            g.ScaleTransform(sc, sc);
            g.FillRectangle(Fx.Br(Pal.Bg), 0, 0, W, Hh);
            float ent = Env.Reduced ? 1 : Fx.Out((float)(age / .28)), dim = 1 - .88f * modalA;
            // ---- top bar
            DrawTopBar(g, sc);
            // ---- hero art + headline block
            Hero.Draw(g, sc);
            if (modalA > .01f) g.FillRectangle(Fx.Br(Color.FromArgb((int)(255 * .5 * modalA), 0, 0, 0)), 0, TopH, W, Hero.H);
            DrawHead(g, sc, ent * dim, (1 - ent) * 14);
            // ---- body (clipped to the body area)
            GraphicsState st = g.Save();
            g.SetClip(new RectangleF(0, BodyTop, W, FootTop - BodyTop), CombineMode.Intersect);
            g.TranslateTransform(PadX, BodyTop + BodyPadTop + (1 - ent) * 14);
            foreach (Block b in v.Body)
            {
                GraphicsState bs = g.Save(); g.TranslateTransform(0, b.Y); b.Draw(this, g, ent * dim); g.Restore(bs);
            }
            g.Restore(st);
            // focus rings and links of the body
            st = g.Save(); g.SetClip(new RectangleF(0, BodyTop, W, FootTop - BodyTop), CombineMode.Intersect);
            foreach (Block b in v.Body) foreach (Wd w in b.Widgets()) { if (!Visible(w)) continue; RectangleF r = Abs(w); r.Y += (1 - ent) * 14; if (w.Kind == WK.Link) DrawLink(g, w, r, ent * dim); if (w.Foc > .01f) DrawRing(g, r, w.Kind == WK.Check || w.Kind == WK.Row ? 10 : 6, w.Foc * ent, false); }
            g.Restore(st);
            // ---- acts (ghost + primary)
            float ea = ent * (v.Modal ? dim : 1);
            if (v.Ghost != null) DrawButton(g, v.Ghost, ea, (1 - ent) * 12, v.Slim);
            if (v.Primary != null) DrawButton(g, v.Primary, ea, (1 - ent) * 12, v.Slim);
            // ---- footer
            DrawFoot(g, dim);
            // ---- modal
            if (modalA > .01f && V.ModalStop != null && V.ModalKeep != null) DrawModal(g);   // the dialog fades out AFTER the view changed (stop chosen): its buttons are gone then
            // ---- window chrome (language, minimise, close)
            DrawChrome(g);
        }

        void DrawTopBar(Graphics g, float sc)
        {
            if (Env.HC) { g.FillRectangle(Fx.Br(Color.Black), 0, 0, W, TopH); g.DrawLine(Fx.Pn(Color.White, 2, false), 0, TopH - 1, W, TopH - 1); }
            else using (LinearGradientBrush b = new LinearGradientBrush(new RectangleF(0, 0, W, TopH), Pal.TopA, Pal.TopB, LinearGradientMode.Horizontal)) g.FillRectangle(b, 0, 0, W, TopH);
            Bitmap lk = Lockup(sc);
            if (lk != null) { InterpolationMode im = g.InterpolationMode; g.InterpolationMode = InterpolationMode.HighQualityBicubic; g.DrawImage(lk, new RectangleF(22, 16, 108, 28)); g.InterpolationMode = im; }
            if (tabCount == 0) return;
            // capsule: x 236, y 10, h 40, padding 4, pills h 32
            Font tf = Txt.F(15, false); float x = 240; float[] wid = new float[tabCount];
            float total = 8;
            for (int i = 0; i < tabCount; i++)
            {
                bool done = tabState[i] == 2; float pad = rmFlow ? 8 : done ? 14 : 13;
                wid[i] = pad * 2 + Txt.W(tabLabel[i], tf) + (done ? (tabCount == 1 ? 24 : 20) : 0); total += wid[i] + (i > 0 ? 2 : 0);
            }
            total = Math.Min(total, 470);   // 4 pills with a tick on the last one need ~430: a 410 cap cut the right padding of the last pill (success screen)
            if (!rmFlow) { using (GraphicsPath cp = Fx.Pill(236, 10, total, 40)) { g.FillPath(Fx.Br(Env.HC ? Color.Black : Pal.Plum), cp); if (Env.HC) g.DrawPath(Fx.Pn(Color.White, 2, false), cp); } }
            for (int i = 0; i < tabCount; i++)
            {
                bool done = tabState[i] == 2; float pad = rmFlow ? 8 : done ? 14 : 13;
                if (tabFill[i].A > 2) using (GraphicsPath pp = Fx.Pill(x, 14, wid[i], 32)) g.FillPath(Fx.Br(tabFill[i]), pp);
                if (Env.HC && (tabState[i] == 3 || tabState[i] == 4)) using (GraphicsPath pp = Fx.Pill(x + 1, 15, wid[i] - 2, 30)) g.DrawPath(Fx.Pn(Pal.HcYellow, 2, false), pp);
                float tx = x + pad;
                if (done && tabCount == 1)
                {   // dark disc 18 px with the green check inside, left of the word
                    g.FillEllipse(Fx.Br(Env.HC ? Color.Black : Fx.Rgb("#2a1240")), tx, 21, 18, 18);
                    Icons.Check(g, tx + 3, 24, 12, Env.HC ? Color.White : Pal.Ok, 2f); tx += 24;
                }
                else if (done) { Icons.Check(g, tx, 14 + 9, 14, Env.HC ? Pal.HcYellow : Pal.Ok, 2f); tx += 20; }
                Txt.Draw(g, tabLabel[i], tf, tabText[i], tx, 14, 32);
                x += wid[i] + 2;
            }
        }
        Bitmap lockup; float lockupSc; bool lockupHc;
        Bitmap Lockup(float sc)
        {
            if (lockup != null && lockupSc == sc && lockupHc == Env.HC) return lockup;
            if (lockup != null) lockup.Dispose();
            float need = 28 * sc; string h = need <= 28.5f ? "h28" : need <= 56.5f ? "h56" : "h84";
            lockup = Brand.Art((Env.HC ? "lockup-white-" : "lockup-dark-") + h); lockupSc = sc; lockupHc = Env.HC; return lockup;
        }

        void DrawHead(Graphics g, float sc, float alpha, float dy)
        {
            if (alpha < .01f) return;
            float hb = TopH + Hero.H - 24; float top = hb - headBlockH + dy; float x = PadX;
            Font hf = Txt.F(headSize, true), sf = Txt.F(subPx, false);
            if (!Env.HC) DrawShadow(g, sc, x, top, alpha);
            float y = top;
            foreach (string l in headLines) { Txt.DrawTracked(g, l, hf, Fx.A(Color.White, alpha), x, y, headLh, -.01f * headSize); y += headLh; }
            y += 2;
            if (subLines.Count > 0)
            {
                y += 6;
                for (int i = 0; i < subLines.Count && i < 2; i++) { Txt.Draw(g, subLines[i], sf, Fx.A(Env.HC ? Color.White : Pal.Cream, alpha), x, y, subLh); y += subLh; }
            }
            if (sub2 != null) Txt.Draw(g, sub2, Txt.Mono(13, false), Fx.A(Color.White, alpha), x, y + 8, 18);
        }
        void DrawShadow(Graphics g, float sc, float x, float top, float alpha)
        {
            string key = string.Join("|", headLines.ToArray()) + "#" + string.Join("|", subLines.ToArray()) + headSize;
            if (shadow == null || shadowSc != sc || shadowKey != key)
            {
                if (shadow != null) shadow.Dispose();
                float pad = 36, bw = headMaxW + pad * 2, bh = headBlockH + pad * 2; float k = 1f / 4f;
                int pw = Math.Max(2, (int)(bw * sc * k)), ph = Math.Max(2, (int)(bh * sc * k));
                Bitmap small = new Bitmap(pw, ph, PixelFormat.Format32bppPArgb);
                using (Graphics sg = Graphics.FromImage(small))
                {
                    sg.SmoothingMode = SmoothingMode.AntiAlias; sg.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAlias; sg.ScaleTransform(sc * k, sc * k);
                    Font hf = Txt.F(headSize, true), sf = Txt.F(subPx, false); float y = pad + 2;
                    foreach (string l in headLines) { Txt.DrawTracked(sg, l, hf, Color.Black, pad, y, headLh, -.01f * headSize); y += headLh; }
                    y += 8; foreach (string l in subLines) { Txt.Draw(sg, l, sf, Color.Black, pad, y - 1, subLh); y += subLh; }
                }
                // second blur pass: shrink again then stretch back (soft, wide falloff like a 18 px CSS blur)
                Bitmap tiny = new Bitmap(Math.Max(2, pw / 2), Math.Max(2, ph / 2), PixelFormat.Format32bppPArgb);
                using (Graphics tg = Graphics.FromImage(tiny)) { tg.InterpolationMode = InterpolationMode.HighQualityBilinear; tg.DrawImage(small, new Rectangle(0, 0, tiny.Width, tiny.Height)); }
                small.Dispose(); shadow = tiny; shadowSc = sc; shadowKey = key; shadowBlockH = bh;
            }
            float pd = 36; InterpolationMode im = g.InterpolationMode; g.InterpolationMode = InterpolationMode.HighQualityBilinear;
            ColorMatrix cm = new ColorMatrix(); cm.Matrix33 = .55f * alpha; using (ImageAttributes ia = new ImageAttributes())
            {
                ia.SetColorMatrix(cm); ia.SetWrapMode(WrapMode.Clamp);
                g.DrawImage(shadow, new Rectangle((int)Math.Round(x - pd), (int)Math.Round(top - pd), (int)Math.Round(headMaxW + pd * 2), (int)Math.Round(shadowBlockH)), 0, 0, shadow.Width, shadow.Height, GraphicsUnit.Pixel, ia);
            }
            g.InterpolationMode = im;
        }

        // ---- widgets
        public static void DrawSelect(Graphics g, float x, float y, bool on, bool square, float a)
        {
            float r = square ? 8 : 12;
            Color fill = on ? (Env.HC ? Pal.HcYellow : Pal.Cream) : Color.Transparent, bord = Env.HC ? (on ? Pal.HcYellow : Color.White) : on ? Pal.Cream : Pal.Lav;
            if (on) Fx.FillRound(g, Fx.Br(Fx.A(fill, a)), x, y, 24, 24, r);
            Fx.StrokeRound(g, Fx.Pn(Fx.A(bord, a), 2, false), x + 1, y + 1, 22, 22, r - 1);
            if (on) Icons.Check(g, x + 5, y + 5, 14, Fx.A(Env.HC ? Color.Black : Pal.Plum, a), 2.4f);
        }
        void DrawRing(Graphics g, RectangleF r, float rad, float a, bool inset)
        {
            if (a < .01f) return;
            if (inset)
            {
                Color w = Env.HC ? Color.Black : Color.White, p = Env.HC ? Pal.HcYellow : Pal.Pink;
                Fx.StrokeRound(g, Fx.Pn(Fx.A(w, a), 2, false), r.X + 1, r.Y + 1, r.Width - 2, r.Height - 2, rad - 1);
                Fx.StrokeRound(g, Fx.Pn(Fx.A(p, a), 2, false), r.X + 3, r.Y + 3, r.Width - 6, r.Height - 6, rad - 3);
                return;
            }
            if (Env.HC) { Fx.StrokeRound(g, Fx.Pn(Fx.A(Color.Black, a), 3, false), r.X - 1.5f, r.Y - 1.5f, r.Width + 3, r.Height + 3, rad + 1.5f); Fx.StrokeRound(g, Fx.Pn(Fx.A(Pal.HcYellow, a), 3, false), r.X - 4.5f, r.Y - 4.5f, r.Width + 9, r.Height + 9, rad + 4.5f); return; }
            Fx.StrokeRound(g, Fx.Pn(Fx.A(Pal.Plum, a), 2, false), r.X - 1, r.Y - 1, r.Width + 2, r.Height + 2, rad + 1);
            Fx.StrokeRound(g, Fx.Pn(Fx.A(Color.White, a), 2, false), r.X - 3, r.Y - 3, r.Width + 6, r.Height + 6, rad + 3);
            Fx.StrokeRound(g, Fx.Pn(Fx.A(Pal.Pink, a), 3, false), r.X - 5.5f, r.Y - 5.5f, r.Width + 11, r.Height + 11, rad + 5.5f);
        }
        void DrawLink(Graphics g, Wd w, RectangleF r, float a)
        {
            Font f = Txt.F(13, false); Color c = Fx.Mix(Env.HC ? Color.White : Pal.Lav, Color.White, w.Hov);
            if (!w.Enabled) a *= .4f;
            Txt.Draw(g, w.Label, f, Fx.A(c, a), r.X + 6, r.Y, 20);
            float base_ = Txt.Top(f, r.Y, 20) + Txt.Asc(f); float tw = Txt.W(w.Label, f);
            g.DrawLine(Fx.Pn(Fx.A(c, a), 1, false), r.X + 6, base_ + 3.5f, r.X + 6 + tw, base_ + 3.5f);
        }
        void DrawButton(Graphics g, Wd w, float a, float dx, bool slim) { DrawButton(g, w, a, dx, slim, slim ? 24 : 30); }
        void DrawButton(Graphics g, Wd w, float a, float dx, bool slim, float pad)
        {
            RectangleF r = Abs(w); r.X += dx;
            bool pri = w.Style == "pri" || w.Style == "dng";
            float lift = pri ? -w.Hov : 0, sc2 = 1 - .02f * w.Prs;
            if (!w.Enabled) a *= .4f;
            float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2;
            GraphicsState st = g.Save(); g.TranslateTransform(cx, cy + lift); g.ScaleTransform(sc2, sc2); g.TranslateTransform(-cx, -cy);
            float rad = r.Height / 2;
            if (pri)
            {
                if (!Env.HC && a > .05f) for (int i = 6; i >= 1; i--) Fx.FillRound(g, Fx.Br(Fx.A(Pal.Pink, .055 * a)), r.X - i * 1.6f, r.Y + 4 - i * 1.6f, r.Width + i * 3.2f, r.Height + i * 3.2f, rad + i * 1.6f);
                Color fill = Env.HC ? Color.White : Fx.Mix(Pal.Cream, Color.White, w.Hov);
                Fx.FillRound(g, Fx.Br(Fx.A(fill, a)), r.X, r.Y, r.Width, r.Height, rad);
            }
            else
            {
                if (Env.HC) Fx.FillRound(g, Fx.Br(Fx.A(Color.Black, a)), r.X, r.Y, r.Width, r.Height, rad);
                else Fx.FillRound(g, Fx.Br(Fx.A(Color.FromArgb(42, 16, 72), (.35 + .25 * w.Hov) * a)), r.X, r.Y, r.Width, r.Height, rad);
                Color bc = Env.HC ? Color.White : Fx.Mix(Color.FromArgb(140, 255, 255, 255), Color.White, w.Hov);
                Fx.StrokeRound(g, Fx.Pn(Fx.A(bc, a), 2, false), r.X + 1, r.Y + 1, r.Width - 2, r.Height - 2, rad - 1);
            }
            Font f = Txt.F(slim ? 16 : 17, false); float tw = Txt.W(w.Label, f);
            Color tc = pri ? (Env.HC ? Color.Black : Pal.Plum) : Color.White;
            Txt.Draw(g, w.Label, f, Fx.A(tc, a), r.X + 2 + pad, r.Y + (r.Height - 20) / 2f, 20);
            if (w.Icon != null)
            {
                float ix = r.X + 2 + pad + tw + 10, iy = r.Y + (r.Height - 18) / 2f; Color ic = Fx.A(Env.HC ? Color.Black : Pal.Plum, a);
                if (w.Icon == "arrow") Icons.Arrow(g, ix, iy, 18, ic); else if (w.Icon == "retry") Icons.Retry(g, ix, iy, 18, ic); else if (w.Icon == "trash") Icons.Trash(g, ix, iy, 18, ic);
            }
            g.Restore(st);
            if (w.Foc > .01f) DrawRing(g, r, rad, w.Foc * a, false);
        }
        void DrawFoot(Graphics g, float dim)
        {
            Font f = Txt.F(13, false); float a = Env.Reduced ? 1 : Fx.Out((float)(age / .28));
            a *= dim; if (a < .01f) return;
            Txt.Draw(g, Version, f, Fx.A(Color.White, a), PadX, FootTop, 40);
            foreach (Wd w in V.FootLinks) { RectangleF r = w.R; DrawLink(g, w, r, a); if (w.Foc > .01f) DrawRing(g, r, 6, w.Foc * a, false); }
            float x = 860 - 32 - hintW;
            foreach (HintRun r in hintDraw)
            {
                if (r.Icon == "lock") { Icons.Lock(g, x, FootTop + 12, Fx.A(Pal.Lav, a)); x += 22; }
                Font rf = r.Mono ? Txt.Mono(13, false) : f; Txt.Draw(g, r.Text, rf, Fx.A(r.Bold ? Color.White : Pal.Lav, a), x, FootTop, 40); x += Txt.W(r.Text, rf);
            }
        }
        void DrawModal(Graphics g)
        {
            float m = modalA;
            g.FillRectangle(Fx.Br(Env.HC ? Color.FromArgb((int)(255 * .78 * m), 0, 0, 0) : Color.FromArgb((int)(255 * .78 * m), 14, 4, 28)), 0, TopH, W, Hh - TopH);   // HC: pure black scrim
            using (GraphicsPath dp = Fx.Round(dlg.X, dlg.Y, dlg.Width, dlg.Height, 20))
            {
                if (!Env.HC) for (int i = 8; i >= 1; i--) using (GraphicsPath sp = Fx.Round(dlg.X - i * 2, dlg.Y + 20 - i * 2, dlg.Width + i * 4, dlg.Height + i * 4, 20 + i * 2)) g.FillPath(Fx.Br(Color.FromArgb((int)(8 * m), 5, 0, 15)), sp);
                g.FillPath(Fx.Br(Fx.A(Env.HC ? Color.Black : Pal.Plum, m)), dp);
                g.DrawPath(Fx.Pn(Fx.A(Color.White, (Env.HC ? 1 : .14) * m), Env.HC ? 2 : 1, false), dp);
            }
            float x = dlg.X + 1 + 26, y = dlg.Y + 1 + 24;
            Txt.Draw(g, V.ModalTitle, Txt.F(24, true), Fx.A(Color.White, m), x, y, 28); y += 28 + 8;
            foreach (string l in modalLines) { Txt.Draw(g, l, Txt.F(15, false), Fx.A(Pal.Lav, m), x, y, 22); y += 22; }
            DrawButton(g, V.ModalStop, m, 0, true, 22); DrawButton(g, V.ModalKeep, m, 0, true, 22);
        }
        void DrawChrome(Graphics g)
        {
            // language switch
            using (GraphicsPath lp = Fx.Pill(langBox.X, langBox.Y, langBox.Width, langBox.Height)) { g.FillPath(Fx.Br(Env.HC ? Color.Black : Pal.Plum), lp); if (Env.HC) g.DrawPath(Fx.Pn(Color.White, 2, false), lp); }
            Font lf = Txt.F(14, false);
            foreach (Wd w in new Wd[] { langPt, langEn })
            {
                RectangleF r = w.R;
                if (w.On) using (GraphicsPath pp = Fx.Pill(r.X, r.Y, r.Width, r.Height)) g.FillPath(Fx.Br(Env.HC ? Color.White : Pal.Cream), pp);
                else if (w.Hov > .01f) using (GraphicsPath pp = Fx.Pill(r.X, r.Y, r.Width, r.Height)) g.FillPath(Fx.Br(Fx.A(Color.White, .08 * w.Hov)), pp);
                Txt.Draw(g, w.Label, lf, w.On ? (Env.HC ? Color.Black : Pal.Plum) : Color.White, r.X + 14, r.Y, 26);
                if (w.Foc > .01f) DrawRing(g, r, 13, w.Foc, true);
            }
            // window buttons
            if (NativeFrame) return;
            RectangleF m = wMin.R, c = wClose.R;
            if (wMin.Hov > .01f || wMin.Prs > .01f) g.FillRectangle(Fx.Br(Color.FromArgb((int)(255 * (.12 * wMin.Hov + .10 * wMin.Prs)), 255, 255, 255)), m);
            Color cbase = Color.FromArgb(255, 0xff, 0x5a, 0x6e), cprs = Color.FromArgb(255, 0xc9, 0x45, 0x55);
            if (Env.HC && wClose.Hov > .01f) g.FillRectangle(Fx.Br(Fx.A(Color.White, wClose.Hov)), c);
            else if (wClose.Hov > .01f) g.FillRectangle(Fx.Br(Fx.Mix(Color.FromArgb(0, 0xff, 0x5a, 0x6e), Fx.Mix(cbase, cprs, wClose.Prs), wClose.Hov)), c);
            Color gm = Color.White, gc = Fx.Mix(Color.White, Env.HC ? Color.Black : Color.FromArgb(255, 21, 15, 30), Math.Min(1, wClose.Hov));
            using (Pen pm = new Pen(gm, 1.6f), pc = new Pen(gc, 1.35f))
            {
                pm.StartCap = pm.EndCap = pc.StartCap = pc.EndCap = System.Drawing.Drawing2D.LineCap.Round;
                float mx = m.X + m.Width / 2, my = m.Y + 30, cx2 = c.X + c.Width / 2;
                g.DrawLine(pm, mx - 6, my, mx + 6, my);                                   // dash 12 wide, same stroke as the X
                g.DrawLine(pc, cx2 - 6, my - 6, cx2 + 6, my + 6); g.DrawLine(pc, cx2 + 6, my - 6, cx2 - 6, my + 6);   // X 12x12
            }            if (wMin.Foc > .01f) DrawRing(g, m, 0, wMin.Foc, true);
            if (wClose.Foc > .01f) DrawRing(g, c, 0, wClose.Foc, true);
        }

        // ================================================================== input
        public Wd HitTest(float x, float y)
        {
            if (V == null) return null;
            if (V.Modal) { foreach (Wd w in modalWd) if (w.Enabled && Abs(w).Contains(x, y)) return w; return null; }
            foreach (Wd w in chrome) if (Abs(w).Contains(x, y)) return w;
            for (int i = order.Count - 1; i >= 0; i--)
            {
                Wd w = order[i]; if (w.Group == Grp.Chrome) continue;
                if (!Visible(w)) continue;
                if (w.Group == Grp.Body) { float top = BodyTop, bot = FootTop; RectangleF ar = Abs(w); if (ar.Bottom < top || ar.Top > bot) continue; }
                if (Abs(w).Contains(x, y)) return w;
            }
            return null;
        }
        public bool IsDragArea(float x, float y)
        {
            if (y > TopH) return false;
            foreach (Wd w in chrome) if (Abs(w).Contains(x, y)) return false;
            return !langBox.Contains(x, y);
        }
        public bool MouseMove(float x, float y) { Wd h = HitTest(x, y); hoverId = h != null ? h.Id : null; return h != null && h.Enabled; }
        public void MouseLeave() { hoverId = null; pressedId = null; }
        public void MouseDown(float x, float y)
        {
            KeyFocus = false; Wd h = HitTest(x, y); pressedId = h != null ? h.Id : null;
            if (h != null && h.Enabled && h.Tab) FocusId = h.Id;
        }
        public void MouseUp(float x, float y)
        {
            Wd h = HitTest(x, y); string p = pressedId; pressedId = null;
            if (h != null && h.Id == p && h.Enabled && h.Click != null) h.Click();
        }
        public void Wheel(float x, float y, int delta)
        {
            if (V == null) return;
            foreach (Block b in V.Body)
            {
                BList l = b as BList; float by = BodyTop + BodyPadTop + b.Y;
                if (l != null && y >= by && y <= by + l.ViewH + 12 && l.TryScroll(delta)) return;
                BPairs p = b as BPairs; if (p != null && p.TryScroll(x - PadX, y - by, delta)) return;
            }
        }
        List<Wd> FocusOrder()
        {
            List<Wd> o = new List<Wd>(); IEnumerable<Wd> src = V.Modal ? (IEnumerable<Wd>)modalWd : order;
            foreach (Wd w in src) if (w.Enabled && w.Tab && (V.Modal || Visible(w))) o.Add(w);
            return o;
        }
        public void MoveFocus(bool back)
        {
            if (!KeyFocus)
            {   // first keyboard use: start from the screen's own initial focus (the primary button), never from a stale or chrome widget
                Wd init = FindById(V.FocusId ?? V.DefaultId); if (init != null && init.Enabled && init.Group != Grp.Chrome) { FocusId = init.Id; if (!back) { KeyFocus = true; EnsureVisible(init); return; } }   // first Tab only shows the ring on the primary button
            }
            KeyFocus = true; List<Wd> o = FocusOrder(); if (o.Count == 0) return;
            int i = o.FindIndex(delegate(Wd w) { return w.Id == FocusId; });
            i = i < 0 ? (back ? o.Count - 1 : 0) : (back ? (i - 1 + o.Count) % o.Count : (i + 1) % o.Count);
            FocusId = o[i].Id; EnsureVisible(o[i]);
        }
        void EnsureVisible(Wd w) { if (w.Host != null) w.Host.ScrollTo(new RectangleF(0, w.R.Y, 1, w.R.Height)); }
        // arrows move between rows of one list
        public bool MoveRow(bool down)
        {
            KeyFocus = true; Wd f = FindById(FocusId); if (f == null || f.Kind != WK.Row) return false;
            List<Wd> rows = new List<Wd>(); foreach (Wd w in order) if (w.Kind == WK.Row && w.Host == f.Host && w.Enabled) rows.Add(w);
            int i = rows.IndexOf(f); i += down ? 1 : -1; if (i < 0 || i >= rows.Count) return true;
            FocusId = rows[i].Id; EnsureVisible(rows[i]); return true;
        }
        // capture helper: force one chrome button into a state (normal / hover / pressed / focus)
        public void ForceChrome(string id, string mode)
        {
            hoverId = mode == "hover" || mode == "pressed" ? id : null; pressedId = mode == "pressed" ? id : null;
            if (mode == "focus") { FocusId = id; KeyFocus = true; } else if (FocusId == id) KeyFocus = false;
        }
        public Wd Focused { get { return FindById(FocusId); } }
        public string FocusDump() { List<string> l = new List<string>(); foreach (Wd w in FocusOrder()) l.Add(w.Id); return string.Join(",", l.ToArray()); }
        // Enter: the focused button / link, otherwise the screen's default button
        public void Enter()
        {
            bool ring = KeyFocus; KeyFocus = true; Wd f = Focused;
            // Enter before any Tab / arrow press always means the default button, even if some widget holds a stale focus id
            if (!ring && f != null && (f.Group == Grp.Chrome || f.Kind == WK.Lang)) f = null;
            if (f != null && f.Enabled && (f.Kind == WK.Button || f.Kind == WK.Link || f.Kind == WK.Lang || f.Kind == WK.Min || f.Kind == WK.Close)) { if (f.Click != null) f.Click(); return; }
            Wd d = FindById(V.Modal ? (V.ModalKeep != null ? V.ModalKeep.Id : null) : V.DefaultId);
            if (d != null && d.Enabled && d.Click != null) d.Click();
        }
        public void Space() { KeyFocus = true; Wd f = Focused; if (f != null && f.Enabled && f.Click != null) f.Click(); }
        public void Esc() { KeyFocus = true; if (V != null && V.Esc != null) V.Esc(); }
        public IEnumerable<Wd> FocusableWidgets() { return FocusOrder(); }
        public RectangleF AbsOf(Wd w) { return Abs(w); }

        // SPEC 13.14: 4.5:1 for every headline / subtitle line against the WORST pixel of the hero art behind it (scrim included, text shadow ignored).
        static double Lum(Color c) { Func<int, double> f = delegate(int v) { double s = v / 255.0; return s <= .03928 ? s / 12.92 : Math.Pow((s + .055) / 1.055, 2.4); }; return .2126 * f(c.R) + .7152 * f(c.G) + .0722 * f(c.B); }
        void ContrastCheck(List<string> bad, float bottom, float top)
        {
            float H = V.Slim ? 170 : 360;
            using (Bitmap bmp = new Bitmap((int)W, (int)(TopH + H) + 1, System.Drawing.Imaging.PixelFormat.Format32bppArgb))
            {
                using (Graphics g = Graphics.FromImage(bmp)) { g.Clear(Pal.Bg); g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias; Hero.Draw(g, 1); }
                Font hf = Txt.F(headSize, true), sf = Txt.F(subPx, false); float y = top;
                for (int i = 0; i < headLines.Count; i++) { Rect1(bmp, bad, "headline", PadX, y, Txt.TrackedW(headLines[i], hf, -.01f * headSize), headLh, Color.White); y += headLh; }
                y += 2 + 6;
                for (int i = 0; i < subLines.Count && i < 2; i++) { Rect1(bmp, bad, "subtitle", PadX, y, Txt.W(subLines[i], sf), subLh, Pal.Cream); y += subLh; }
            }
        }
        static void Rect1(Bitmap bmp, List<string> bad, string what, float x, float y, float w, float h, Color text)
        {
            int x0 = Math.Max(0, (int)x), x1 = Math.Min(bmp.Width - 1, (int)(x + w)), y0 = Math.Max(0, (int)y), y1 = Math.Min(bmp.Height - 1, (int)(y + h)); double worst = 0;
            for (int yy = y0; yy <= y1; yy += 2) for (int xx = x0; xx <= x1; xx += 2) worst = Math.Max(worst, Lum(bmp.GetPixel(xx, yy)));
            double ratio = (Lum(text) + .05) / (worst + .05);
            if (ratio < 4.5) bad.Add(what + " contrast " + ratio.ToString("0.0", System.Globalization.CultureInfo.InvariantCulture) + ":1 (needs 4.5)");
        }
        // ================================================================== self-audit (layout assertions of SPEC 13.14)
        public void Audit(StringBuilder log, string label)
        {
            View v = V; float H = v.Slim ? 170 : 360, yh = v.Slim ? 92 : 224, R = v.Slim ? 36 : 92, cx = v.Slim ? 650 : 580;
            float bottom = TopH + H - 24, top = bottom - headBlockH; float tw = 0;
            Font hf = Txt.F(headSize, true), sf = Txt.F(subPx, false);
            foreach (string l in headLines) tw = Math.Max(tw, Txt.TrackedW(l, hf, -.01f * headSize));
            foreach (string l in subLines) tw = Math.Max(tw, Txt.W(l, sf));
            RectangleF text = new RectangleF(PadX, top, tw, headBlockH);
            List<string> bad = new List<string>(Violations);
            foreach (Wd w in new Wd[] { v.Ghost, v.Primary })
            {
                if (w == null || v.Modal) continue; RectangleF b = Abs(w);
                RectangleF tb = RectangleF.Inflate(text, 24, 0);   // 24 px of air to the left edge of the buttons
                if (tb.IntersectsWith(b) && !(text.Bottom + 16 <= b.Top)) bad.Add("headline block is " + Math.Round(b.Left - text.Right) + " px from button '" + w.Label + "' (needs 24)");
            }
            float dy = TopH + yh - R; RectangleF dial = new RectangleF(cx - R - 8, dy - R - 8, 2 * R + 16, 2 * R + 16);
            if (dial.IntersectsWith(text)) bad.Add("headline block is closer than 8 px to the dial");
            if (!Env.HC) ContrastCheck(bad, bottom, top);
            if (bodyContentH > FootTop - (TopH + H) - BodyPadTop - 14 + .5f) bad.Add("body text closer than 8 px to the footer");
            log.AppendLine((bad.Count == 0 ? "OK   " : "FAIL ") + label + "  head=" + headSize + "px/" + headLines.Count + "L sub=" + subLines.Count + "L body=" + Math.Round(bodyContentH) + "px" + (bad.Count == 0 ? "" : "  <- " + string.Join("; ", bad.ToArray())));
        }
    }
}
