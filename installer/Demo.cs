// Demo states: every screen and sub-state with fake data. Used by --ui-shots (screenshots) and --ui-audit (layout assertions). Never touches the disk.
using System;
using System.Collections.Generic;

namespace DuskDial.Setup
{
    public sealed partial class Flow
    {
        public static readonly string[] DemoStates = {
            "welcome", "search", "u_search", "choose", "choose-none", "confirm", "confirm-update", "confirm-many", "mods_ask", "none_ask", "pick_bad", "pick_bad-decoy", "w_vh", "pre_run",
            "install", "install-modal", "install-multi", "success", "success-multi", "partial", "e_run", "e_hash", "e_write", "e_generic",
            "choose-single-maybe", "success-nofolder", "u_pick", "u_confirm", "u_confirm-noorig", "u_done", "u_done-noorig", "u_done-wipe", "u_run", "u_fail", "u_none" };

        static List<Game> DemoGames()
        {
            List<Game> l = new List<Game>();
            l.Add(new Game { Name = "VODKA Continued", Root = @"E:\Jogos\VODKA Continued", Mods = @"E:\Jogos\VODKA Continued\mods", Vh = true, Installed = true, Sure = true });
            l.Add(new Game { Name = "Suspect", Root = @"E:\Jogos\Suspect", Mods = @"E:\Jogos\Suspect\mods", Vh = true, Installed = true, Sure = true });
            l.Add(new Game { Name = "GTA6 Port Test", Root = @"E:\Downloads\gta6-port-final-versao-nova", Mods = @"E:\Downloads\gta6-port-final-versao-nova\mods", Vh = false, Installed = false, Sure = false });
            return l;
        }
        public void Demo(string st)
        {
            games = DemoGames(); showOthers = false; stopping = false; Scene.Rewind = false; Scene.Hero.Rewind = false; sel = new HashSet<int>(); singleAuto = false; subNote = false; stopDlg = false; pickBadDecoy = false; wipe = false; orig = true;
            uGames = DemoGames().GetRange(0, 2); uSel = new HashSet<int>(); uSel.Add(0); keptNames = new List<string>(new string[] { "DuskDial.ini" });
            installList = new List<Game>(); errPath = games[0].Mods; errReason = FailReason.None;
            Scene.SnapProgress(0, 0); string screen = st;
            Func<int, List<Game>> take = delegate(int n) { return games.GetRange(0, n); };
            switch (st)
            {
                case "search": case "u_search": Scene.SnapProgress(52, 0); sPath = @"E:\Jogos\Suspect\mods"; break;
                case "choose": sel.Add(0); break;
                case "choose-none": screen = "choose"; break;
                case "choose-others": screen = "choose"; sel.Add(0); showOthers = true; break;   // not in DemoStates: only on request (--state choose-others)
                case "confirm": games = take(1); games[0].Installed = false; sel.Add(0); singleAuto = true; screen = "confirm"; break;
                case "confirm-update": games = take(1); sel.Add(0); singleAuto = true; screen = "confirm"; break;
                case "confirm-many": sel.Add(0); sel.Add(1); sel.Add(2); screen = "confirm"; break;
                case "mods_ask": pendingMods = games[0]; break;
                case "pick_bad-decoy": pickBadDecoy = true; decoy = games[2]; screen = "pick_bad"; break;
                case "w_vh": sel.Add(2); wvhBack = "choose"; break;
                case "pre_run": sel.Add(0); runFor = take(1); break;
                case "install": installList = take(1); Scene.SnapProgress(0, 46); screen = "install"; break;
                case "install-undo": installList = take(1); Scene.SnapProgress(0, 46); Scene.Hero.V = .46f; Scene.Hero.Vel = 0; stopping = true; Scene.Rewind = !Env.Reduced; Scene.Hero.Rewind = !Env.Reduced; Scene.InstallTarget = 0; screen = "install"; break;   // "Desfazendo..." (bar and needle rewind from 46 to 0) (only on request, not in DemoStates)
                case "install-modal": installList = take(1); Scene.SnapProgress(0, 46); stopDlg = true; screen = "install"; break;
                case "install-multi": installList = take(3); Scene.SnapProgress(0, 52); screen = "install"; break;
                case "success": installList = take(1); screen = "success"; break;
                case "choose-single-maybe": games = DemoGames().GetRange(2, 1); sel.Add(0); screen = "choose"; break;   // one doubtful candidate: subtitle must not claim we marked it
                case "success-nofolder": installList = take(1); screen = "success"; break;   // after "Abrir pasta" on a folder that no longer exists
                case "success-multi": installList = take(3); screen = "success"; break;
                case "partial": installList = take(3); installList[0].Result = new OpResult { Ok = true }; installList[1].Result = new OpResult { Reason = FailReason.Running }; installList[2].Result = new OpResult { Reason = FailReason.Write }; break;
                case "e_write": errPath = games[2].Mods; installList = take(3); break;
                case "u_confirm-noorig": orig = false; screen = "u_confirm"; break;
                case "u_done-noorig": orig = false; screen = "u_done"; break;
                case "u_done-wipe": wipe = true; screen = "u_done"; break;
            }
            if (st == "success" || st == "success-multi") foreach (Game g in installList) g.Result = new OpResult { Ok = true };
            bool modal = stopDlg; Go(screen); if (modal) { stopDlg = true; Refresh(); }
            if (st == "success-nofolder") { openMsg = S.T("nofolder"); Refresh(); }
        }
    }
}
