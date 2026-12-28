// One View per screen (SPEC 13.9 + preview-v5 MET table): headline, subtitle, body blocks, buttons, footer links, Esc/Enter behaviour.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Text.RegularExpressions;

namespace DuskDial.Setup
{
    public sealed partial class Flow
    {
        static string[] Sp1(string s)
        {
            Match m = Regex.Match(s ?? "", @"^(.+?[.!?])\s+([\s\S]+)$");
            return m.Success ? new string[] { m.Groups[1].Value, m.Groups[2].Value } : new string[] { s ?? "", "" };
        }
        static Wd Btn(string id, string label, string style, string icon, Action click, bool enabled)
        { Wd w = new Wd(id, WK.Button, Grp.Acts); w.Label = label; w.Name = label; w.Style = style; w.Icon = icon; w.Click = click; w.Enabled = enabled; return w; }
        static Wd Lnk(string id, string label, Action click)
        { Wd w = new Wd(id, WK.Link, Grp.Foot); w.Label = label; w.Name = label; w.Click = click; return w; }
        List<Game> Selected() { List<Game> l = new List<Game>(); for (int i = 0; i < games.Count; i++) if (sel.Contains(i)) l.Add(games[i]); return l; }
        List<Game> USelected() { List<Game> l = new List<Game>(); for (int i = 0; i < uGames.Count; i++) if (uSel.Contains(i)) l.Add(uGames[i]); return l; }
        string wvhBack = "choose"; bool showOthers;

        BPara Rest(string t, float mb) { BPara p = new BPara(t); p.Mb = mb; return p; }
        Cell Pair(string label, string value) { Cell c = new Cell(); c.Label = label; c.Value = value; return c; }
        Cell Layer(string glyph, string text) { Cell c = new Cell(); c.Glyph = glyph; c.Value = text; c.Pend = glyph == "pend"; c.Done = glyph == "done"; return c; }

        RowData Row(Game g, int i, bool selected, HashSet<int> set, string prefix, bool status)
        {
            int idx = i; Wd w = new Wd(prefix + i, WK.Row, Grp.Body); w.On = selected; w.Name = g.Name + ", " + g.Mods;
            w.Click = delegate { if (set.Contains(idx)) set.Remove(idx); else set.Add(idx); Refresh(); };
            RowData r = new RowData(); r.Name = g.Name; r.Path = Txt.MidPath(g.Mods, 46); r.Wd = w;
            if (status) { r.Status = g.Sure ? S.T("sure") : S.T("maybe"); r.StatusCol = g.Sure ? Pal.Ok : Pal.Warn; r.StatusCheck = g.Sure; if (g.Installed) r.Ins = S.T("already"); }
            return r;
        }
        Wd Check(string id, string text, bool on, Action click)
        { Wd w = new Wd(id, WK.Check, Grp.Body); w.On = on; w.Label = text; w.Name = text; w.Click = click; return w; }

        // ------------------------------------------------------------------ the table
        View Build(string s)
        {
            View v = new View(); v.Id = s;
            bool slim = false; string kind = "idle"; float bas = .5f; int step = 0;
            switch (s)
            {
                case "welcome": kind = "idle"; bas = .72f; v.Intro = true; break;
                case "search": kind = "sweep"; step = 1; break;
                case "u_search": kind = "sweep"; step = -1; break;
                case "choose": slim = true; bas = .3f; step = 1; break;
                case "mods_ask": case "none_ask": kind = "warn"; bas = 1; step = 1; break;
                case "pick_bad": kind = pickBadDecoy ? "warn" : "err"; bas = 1; step = 1; break;
                case "w_vh": case "pre_run": kind = "warn"; bas = 1; step = 2; break;
                case "confirm": slim = true; bas = .5f; step = 2; break;
                case "install": kind = "prog"; step = 3; break;
                case "success": kind = "ok"; bas = 1; step = 4; break;
                case "partial": slim = true; kind = "warn"; bas = 1; step = 3; break;
                case "e_run": case "e_hash": case "e_write": case "e_generic": kind = "err"; bas = 1; step = 3; break;
                case "u_pick": slim = true; bas = .35f; step = -1; break;
                case "u_confirm": bas = .35f; step = -1; break;
                case "u_done": kind = "ok"; bas = 1; step = -1; break;
                case "u_run": case "u_fail": kind = "err"; bas = 1; step = -1; break;
                case "u_none": kind = "warn"; bas = 1; step = -1; break;
            }
            v.Slim = slim; v.Kind = kind; v.Base = bas; v.Step = step;
            switch (s)
            {
                case "welcome": Welcome(v); break;
                case "search": case "u_search": SearchView(v, s == "u_search"); break;
                case "choose": ChooseView(v); break;
                case "confirm": ConfirmView(v); break;
                case "mods_ask": ModsAsk(v); break;
                case "none_ask": NoneAsk(v); break;
                case "pick_bad": PickBad(v); break;
                case "w_vh": WarnVh(v); break;
                case "pre_run": PreRun(v); break;
                case "install": InstallView(v); break;
                case "success": SuccessView(v); break;
                case "partial": PartialView(v); break;
                case "e_run": ErrView(v, "e1_t", "e1_x", null, true); break;
                case "e_hash": ErrView(v, "e2_t", "e2_x", null, false); break;
                case "e_write": ErrView(v, "e3_t", "e3_x", "e3_h", false); break;
                case "e_generic": ErrView(v, "e4_t", "e4_x", null, false); break;
                case "u_pick": UPick(v); break;
                case "u_confirm": UConfirm(v); break;
                case "u_done": UDone(v); break;
                case "u_run": URun(v, "ur_t", "ur_x"); break;
                case "u_fail": URun(v, "uw_t", "uw_x"); break;
                case "u_none": UNone(v); break;
            }
            v.Title = v.Head;
            return v;
        }

        // ------------------------------------------------------------------ install side
        void Welcome(View v)
        {
            string[] t = Sp1(S.T("w_text")); v.Head = S.T("w_title"); v.Sub = t[0];
            v.Body.Add(Rest(t[1], 12));
            BPara note = BPara.Cap(S.T("w_note"), 13, 18, 784); note.Icon = "check"; v.Body.Add(note);
            v.Body.Add(new BGap(8));
            v.Body.Add(BPara.Cap(S.T("disc"), 13, 18, 784));
            v.Primary = Btn("pri", S.T("install"), "pri", "arrow", delegate { Go("search"); }, true);
            v.FootLinks.Add(Lnk("lnk-un", S.T("uninstall"), delegate { Go("u_search"); }));
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { if (CloseApp != null) CloseApp(); };
        }
        void SearchView(View v, bool un)
        {
            int li = Math.Min(3, (int)(Scene.Disp("search") / 25));
            v.Head = S.T(un ? "us_title" : "s_title"); v.Sub = S.T("s_text");
            v.Body.Add(new BBar("search"));
            BPairs p = new BPairs();
            for (int i = 0; i < 4; i++) { Cell c = Layer(i < li ? "done" : i == li ? "on" : "pend", S.T("L" + (i + 1))); c.Flex = Txt.W(c.Value, Txt.F(15, false)) + 34; p.Cells.Add(c); }
            v.Body.Add(p);
            string path; lock (sync) { path = sPath; }
            v.Hint = SearchHint(path);
            v.Ghost = Btn("gho", S.T("cancel"), "sec", null, delegate { searchCancel = true; Go("welcome"); }, true);
            v.DefaultId = "gho"; v.FocusId = "gho"; v.Esc = delegate { searchCancel = true; Go("welcome"); };
        }
        void ChooseView(View v)
        {
            string[] t = Sp1(S.T(games.Count == 1 && !(games[0].Sure && games[0].Vh) ? "c_text1" : "c_text"));   // one doubtful candidate: nothing is marked, so do not say we marked it
            v.Head = games.Count == 1 ? (games[0].Sure && games[0].Vh ? S.T("found_t", games[0].Name) : S.T("c_title1")) : S.T("c_title"); v.Sub = t[0];
            if (t[1].Length > 0) v.Body.Add(Rest(t[1], 6));
            // a certain result hides the doubtful ones behind "Outros resultados"
            List<int> vis = new List<int>(); bool anySure = games.Exists(delegate(Game g) { return g.Sure && g.Vh; });
            for (int i = 0; i < games.Count; i++) if (showOthers || !anySure || (games[i].Sure && games[i].Vh)) vis.Add(i);
            int hidden = games.Count - vis.Count;
            BList l = new BList(); foreach (int i in vis) l.Rows.Add(Row(games[i], i, sel.Contains(i), sel, "g", true));
            v.Body.Add(l);
            List<int> vv = vis;
            if (vis.Count > 1) v.Body.Add(new BCheck(Check("chk-all", S.T("all"), vv.TrueForAll(delegate(int i) { return sel.Contains(i); }), delegate { bool allOn = vv.TrueForAll(delegate(int i) { return sel.Contains(i); }); foreach (int i in vv) { if (allOn) sel.Remove(i); else sel.Add(i); } Refresh(); }), S.T("all")));
            bool none = sel.Count == 0;
            v.Ghost = Btn("gho", S.T("back"), "sec", null, delegate { Go("welcome"); }, true);
            v.Primary = Btn("pri", S.T("next"), "pri", "arrow", delegate
            {
                List<Game> sg = Selected(); if (sg.Count == 0) return; singleAuto = false;
                bool bad = sg.Exists(delegate(Game g) { return !g.Vh; }); if (bad) { wvhBack = "choose"; Go("w_vh"); } else Go("confirm");
            }, !none);
            v.FootLinks.Add(Lnk("lnk-man", S.T("manual"), delegate { pickFor = "game"; pickBack = "choose"; PickFolder(); }));
            if (anySure && (hidden > 0 || showOthers)) v.FootLinks.Add(Lnk("lnk-oth", showOthers ? S.T("fewer") : S.T("others", hidden), delegate { showOthers = !showOthers; Refresh(); }));
            if (none) v.Hint.Add(new HintRun(S.T("pickhint"), false, null));
            v.DefaultId = "pri"; v.FocusId = games.Count > 0 ? "g0" : "pri"; v.Esc = delegate { Go("welcome"); };
        }
        void ConfirmView(View v)
        {
            List<Game> gs = Selected(); bool upd = gs.Exists(delegate(Game g) { return g.Installed; }); bool one = gs.Count == 1 && gs[0].Sure;
            v.Head = upd ? S.T("k_updt") : one ? S.T("found_t", gs[0].Name) : S.T("k_title");
            v.Sub = subNote ? S.T("foundnote") : one ? S.T("found", gs[0].Name) : "";
            BPairs p = new BPairs(); Cell where = new Cell(); where.Label = S.T("k_where"); where.Flex = 1.5f; where.Items = new List<string[]>(); where.MaxH = 21 + 250;
            foreach (Game g in gs) where.Items.Add(new string[] { g.Name, g.Installed && !gs.TrueForAll(delegate(Game x) { return x.Installed; }) ? S.T("already") : null, Txt.MidPath(g.Mods, 56) });
            p.Cells.Add(where);
            Cell copy = Pair(S.T("k_copy"), S.T("k_c1")); copy.Lite = true; p.Cells.Add(copy);
            Cell keep = Pair(S.T("k_keep"), S.T("k_k1") + "\n" + S.T("k_k2") + "\n" + S.T("k_k3")); keep.Lite = true; keep.Flex = 1.4f; p.Cells.Add(keep);
            v.Body.Add(p);
            string back = singleAuto ? "welcome" : "choose";
            v.Ghost = Btn("gho", S.T("back"), "sec", null, delegate { Go(back); }, true);
            v.Primary = Btn("pri", upd ? S.T("upd") : S.T("installnow"), "pri", "arrow", delegate { BeginInstall(Selected()); }, !checking);
            v.FootLinks.Add(Lnk("lnk-not", S.T("notthis"), delegate { if (games.Count > 1) Go("choose"); else { pickFor = "game"; pickBack = "confirm"; PickFolder(); } }));
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { Go(back); };
        }
        void ModsAsk(View v)
        {
            Game g = pendingMods ?? (games.Count > 0 ? games[0] : new Game { Name = "?", Root = "?" });
            string[] t = Sp1(S.T("m_x")); v.Head = S.T("m_t"); v.Sub = t[0];
            v.Body.Add(Rest(t[1], 12));
            BPairs p = new BPairs(); Cell a = Pair(S.T("m_game"), g.Name); a.Small = Txt.MidPath(g.Root, 60); a.Flex = 1; p.Cells.Add(a);
            Cell b = Pair("ViceHook.dll", g.Name + "\\mods\\ViceHook.dll"); b.Mono = true; b.Flex = 1; p.Cells.Add(b);
            v.Body.Add(p);
            v.Ghost = Btn("gho", S.T("back"), "sec", null, delegate { Go("welcome"); }, true);
            v.Primary = Btn("pri", S.T("m_btn"), "pri", "arrow", delegate { pickFor = "mods"; pickBack = "mods_ask"; PickFolder(); }, true);
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { Go("welcome"); };
        }
        void NoneAsk(View v)
        {
            string[] t = Sp1(S.T("n_x")); v.Head = S.T("n_t"); v.Sub = t[0]; v.Body.Add(Rest(t[1], 12));
            v.Ghost = Btn("gho", S.T("back"), "sec", null, delegate { Go("welcome"); }, true);
            v.Primary = Btn("pri", S.T("n_btn"), "pri", null, delegate { pickFor = "game"; pickBack = "none_ask"; PickFolder(); }, true);
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { Go("welcome"); };
        }
        void PickBad(View v)
        {
            string[] t = Sp1(S.T(pickBadDecoy ? "pd_x" : "pb_x")); v.Head = S.T(pickBadDecoy ? "pd_t" : "pb_t"); v.Sub = t[0]; v.Body.Add(Rest(t[1], 12));
            string back = pickBack ?? "welcome";
            v.Ghost = Btn("gho", S.T("cancel"), "sec", null, delegate { Go(back == "pick_bad" ? "welcome" : back); }, true);
            v.Primary = Btn("pri", S.T("pb_btn"), "pri", null, delegate { PickFolder(); }, true);
            if (pickBadDecoy && decoy != null) v.FootLinks.Add(Lnk("lnk-use", S.T("pd_use"), delegate { games.Clear(); games.Add(decoy); sel.Clear(); sel.Add(0); singleAuto = false; wvhBack = "pick_bad"; Go("w_vh"); }));
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { Go(back == "pick_bad" ? "welcome" : back); };
        }
        void WarnVh(View v)
        {
            string[] t = Sp1(S.T("w_x")); v.Head = S.T("w_t"); v.Sub = t[0]; v.Body.Add(Rest(t[1], 12));
            BPairs p = new BPairs(); p.Gap = 36;
            foreach (Game g in Selected()) if (!g.Vh) { Cell c = Pair(null, g.Name); c.Small = Txt.MidPath(g.Mods, 70); c.Auto = true; c.MaxW = 600; p.Cells.Add(c); }
            v.Body.Add(p);
            string back = wvhBack;
            v.Primary = Btn("pri", S.T("back"), "pri", null, delegate { Go(back); }, true);
            v.Ghost = Btn("gho", S.T("anyway"), "sec", null, delegate { singleAuto = false; Go("confirm"); }, true);
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { Go(back); };
        }
        void PreRun(View v)
        {
            string[] t = Sp1(S.T("pr_x")); v.Head = S.T("pr_t"); v.Sub = t[0]; v.Body.Add(Rest(t[1], 12)); v.Body.Add(new BSpin(S.T("pr_wait")));
            v.Ghost = Btn("gho", S.T("cancel"), "sec", null, delegate { checking = false; Go("confirm"); }, true);
            v.Primary = Btn("pri", S.T("next"), "pri", "arrow", delegate { }, false);
            v.DefaultId = "gho"; v.FocusId = "gho"; v.Esc = delegate { checking = false; Go("confirm"); };
        }
        void InstallView(View v)
        {
            int n = Math.Max(1, installList.Count); float d = Scene.Disp("install"); float seg = 100f / n;
            int gi = Math.Min(n - 1, (int)(d / seg)); int st = Math.Min(3, (int)(((d % seg) / seg) * 4)); if (d >= 99.5f) { gi = n - 1; st = 4; }
            v.Head = stopping ? S.T("undo_t") : S.T("i_title"); v.Sub = stopping ? S.T("undo_x") : (n > 1 ? S.T("gn", gi + 1, n) : "") + (installList.Count > gi ? installList[gi].Name : "");
            v.Body.Add(new BBar("install"));
            BPairs p = new BPairs(); string[] keys = { "st1", "st2", "st3", "st4" };
            for (int i = 0; i < 4; i++) { Cell c = Layer(i < st ? "done" : i == st ? "on" : "pend", S.T(keys[i])); c.Flex = Txt.W(c.Value, Txt.F(15, false)) + 34; p.Cells.Add(c); }
            if (stopping) { BPairs one = new BPairs(); Cell oc = Layer("", S.T("undo_l")); oc.Flex = 1; one.Cells.Add(oc); v.Body.Add(one); v.Step = 0; }   // undoing: ONE calm line, no step list, no spinner, no active "Instalar" tab
            else v.Body.Add(p);
            HintRun lk = new HintRun(S.T("i_note"), false, "lock"); v.Hint.Add(lk);
            v.Modal = stopDlg;
            if (stopDlg)
            {
                v.ModalTitle = S.T("x_t"); v.ModalText = S.T("x_x");
                v.ModalKeep = Btn("x-keep", S.T("x_keep"), "pri", null, delegate { stopDlg = false; Refresh(); }, true);
                v.ModalStop = Btn("x-stop", S.T("x_stop"), "sec", null, delegate { StopChosen(); }, true);
                v.FocusId = "x-keep"; v.Esc = delegate { stopDlg = false; Refresh(); };
            }
            else v.Esc = delegate { if (stopping) return; stopDlg = true; Refresh(); Scene.FocusId = "x-keep"; };
        }
        void SuccessView(View v)
        {
            string[] ok = Regex.Split(S.T("ok_title"), @"[!.]\s+", RegexOptions.None); string h0 = ok[0]; string s0 = ok.Length > 1 ? ok[1] : S.T("ok_text");
            v.Head = h0; v.Sub = s0; v.Hint.Add(new HintRun(Key, true, null)); v.Hint.Add(new HintRun(" " + S.T("hint_ok"), false, null));
            BPairs p = new BPairs(); int i = 0;
            foreach (Game g in installList)
            {
                if (i >= 3) break;
                Cell c = Pair(i == 0 ? S.T("ok_n") : " ", g.Name); string mods = g.Mods;
                Wd lk = new Wd("open" + i, WK.Link, Grp.Body); lk.Label = S.T("openf"); lk.Name = S.T("openf") + ": " + g.Name; lk.Click = delegate { OpenFolder(mods); };
                c.Link = lk; p.Cells.Add(c); i++;
            }
            v.Body.Add(p);
            if (openMsg != null) v.Body.Add(Rest(openMsg, 6));
            v.Primary = Btn("pri", S.T("close"), "pri", null, delegate { if (CloseApp != null) CloseApp(); }, true);
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { if (CloseApp != null) CloseApp(); };
        }
        void PartialView(View v)
        {
            string[] t = Sp1(S.T("p_x")); v.Head = S.T("p_t"); v.Sub = t[0]; v.Body.Add(Rest(t[1], 6));
            BList l = new BList(); l.Selectable = false;
            foreach (Game g in installList)
            {
                RowData r = new RowData(); r.Name = g.Name; r.Path = Txt.MidPath(g.Mods, 46); bool ok = g.Result != null && g.Result.Ok;
                if (ok) { r.Status = S.T("okdone"); r.StatusCol = Pal.Ok; r.StatusCheck = true; }
                else
                {
                    r.Status = S.T("failed"); r.StatusCol = Pal.Err; FailReason fr = g.Result != null ? g.Result.Reason : FailReason.Other;
                    r.Ins = S.T(fr == FailReason.Running ? "r_run" : fr == FailReason.Write ? "r_write" : fr == FailReason.Hash ? "r_hash" : "r_other"); r.InsCol = Pal.Err;
                }
                l.Rows.Add(r);
            }
            v.Body.Add(l);
            v.Ghost = Btn("gho", S.T("close"), "sec", null, delegate { if (CloseApp != null) CloseApp(); }, true);
            v.Primary = Btn("pri", S.T("p_retry"), "pri", "arrow", delegate { Retry(); }, true);
            v.FootLinks.Add(Lnk("lnk-copy", S.T("copyd"), delegate { CopyDetails(); }));
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { if (CloseApp != null) CloseApp(); };
        }
        void ErrView(View v, string tk, string xk, string hk, bool run)
        {
            string[] t = Sp1(S.T(xk));
            v.Head = S.T(tk);
            if (hk != null)
            {   // permission error: the folder path (mono, white) and the hint
                v.Sub = S.T(xk); v.Sub2 = errPath ?? (installList.Count > 0 ? installList[0].Mods : ""); v.Body.Add(Rest(S.T(hk), 12));
            }
            else { v.Sub = t[0]; v.Body.Add(Rest(t[1], 12)); }
            v.Primary = Btn("pri", S.T("retry"), "pri", "retry", delegate { Retry(); }, true);
            if (run) v.Ghost = Btn("gho", S.T("cancel"), "sec", null, delegate { Go("welcome"); }, true);
            else
            {
                v.Ghost = Btn("gho", S.T(hk != null ? "cancel" : "close"), "sec", null, delegate { if (hk != null) Go("welcome"); else if (CloseApp != null) CloseApp(); }, true);
                if (hk != null) v.FootLinks.Add(Lnk("lnk-other", S.T("other"), delegate { pickFor = "game"; pickBack = "choose"; Go(games.Count > 0 ? "choose" : "none_ask"); }));
                else v.FootLinks.Add(Lnk("lnk-copy", S.T("copyd"), delegate { CopyDetails(); }));
            }
            v.DefaultId = "pri"; v.FocusId = "pri";
            bool toWelcome = run || hk != null; v.Esc = delegate { if (toWelcome) Go("welcome"); else if (CloseApp != null) CloseApp(); };
        }

        // ------------------------------------------------------------------ uninstall side
        void UPick(View v)
        {
            string[] t = Sp1(S.T("up_x")); v.Head = S.T("up_t"); v.Sub = t[0];
            v.Body.Add(Rest(t[1], 6));
            BList l = new BList(); l.MaxH = 150; for (int i = 0; i < uGames.Count; i++) l.Rows.Add(Row(uGames[i], i, uSel.Contains(i), uSel, "u", false));
            v.Body.Add(l);
            v.Body.Add(new BCheck(Check("chk-wipe", S.T("u_wipe"), wipe, delegate { wipe = !wipe; Refresh(); }), S.T("u_wipe")));
            bool none = uSel.Count == 0;
            v.Ghost = Btn("gho", S.T("cancel"), "sec", null, delegate { Go("welcome"); }, true);
            v.Primary = Btn("pri", S.T("remove"), "pri", "trash", delegate { BeginUninstall(USelected()); }, !none && !working);
            if (none) v.Hint.Add(new HintRun(S.T("pickhint"), false, null));
            v.DefaultId = "gho"; v.FocusId = "gho"; v.Esc = delegate { Go("welcome"); };
        }
        void BeginUninstall(List<Game> list)
        {
            if (list.Count == 0) return; unRun = list; orig = list.Exists(delegate(Game g) { return Setup.FindOriginal(g.Mods) != null; });
            checking = true; StartRunCheck(list, "uninstall"); Refresh();
        }
        void UConfirm(View v)
        {
            Game g = uGames.Count > 0 ? uGames[0] : new Game { Name = "?", Mods = "?" };
            v.Head = S.T("u_title"); v.Sub = S.T(orig ? "u_text" : "u_text0");
            BPairs p = new BPairs(); Cell c = Pair(g.Name, Txt.MidPath(g.Mods, 64)); c.Mono = true; c.WhiteMono = false; p.Cells.Add(c); p.Mb = 14; v.Body.Add(p);
            v.Body.Add(new BCheck(Check("chk-wipe", S.T("u_wipe"), wipe, delegate { wipe = !wipe; Refresh(); }), S.T("u_wipe")));
            v.Ghost = Btn("gho", S.T("cancel"), "sec", null, delegate { Go("welcome"); }, true);
            v.Primary = Btn("pri", S.T("remove"), "pri", "trash", delegate { BeginUninstall(uGames.Count > 0 ? new List<Game>(new Game[] { uGames[0] }) : new List<Game>()); }, !(checking || working));
            v.DefaultId = "gho"; v.FocusId = "gho"; v.Esc = delegate { Go("welcome"); };
        }
        void UDone(View v)
        {
            v.Head = S.T(orig ? "ud_h1" : "ud_h0"); v.Sub = S.T(orig ? "ud_sub1" : "ud_sub0");
            v.Body.Add(Rest(S.T(wipe ? "ud_gone" : "ud_keep"), 12));
            if (!wipe && keptNames.Count > 0)
            {
                BPairs p = new BPairs(); for (int i = 0; i < keptNames.Count && i < 3; i++) { Cell c = Pair(i == 0 ? S.T("ud_stay_l") : " ", keptNames[i]); c.Auto = true; c.MaxW = 360; p.Cells.Add(c); }
                v.Body.Add(p);
            }
            v.Primary = Btn("pri", S.T("close"), "pri", null, delegate { if (CloseApp != null) CloseApp(); }, true);
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { if (CloseApp != null) CloseApp(); };
        }
        void URun(View v, string tk, string xk)
        {
            string[] t = Sp1(S.T(xk)); v.Head = S.T(tk); v.Sub = t[0]; if (t[1].Length > 0) v.Body.Add(Rest(t[1], 12));
            v.Ghost = Btn("gho", S.T("cancel"), "sec", null, delegate { Go("welcome"); }, true);
            v.Primary = Btn("pri", S.T("retry"), "pri", "retry", delegate { BeginUninstall(unRun ?? USelected()); }, true);
            if (tk == "uw_t") v.FootLinks.Add(Lnk("lnk-copy", S.T("copyd"), delegate { CopyDetails(); }));
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { Go("welcome"); };
        }
        void UNone(View v)
        {
            string[] t = Sp1(S.T("un_x")); v.Head = S.T("un_t"); v.Sub = t[0]; if (t[1].Length > 0) v.Body.Add(Rest(t[1], 12));
            v.Ghost = Btn("gho", S.T("manual"), "sec", null, delegate { pickFor = "game"; pickBack = "u_none"; PickFolder(); }, true);
            v.Primary = Btn("pri", S.T("close"), "pri", null, delegate { Go("welcome"); }, true);
            v.DefaultId = "pri"; v.FocusId = "pri"; v.Esc = delegate { Go("welcome"); };
        }
    }
}
