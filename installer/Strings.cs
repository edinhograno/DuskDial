// PT/EN strings. Window copy comes from installer SPEC section 9 / 12.3 verbatim (plural/neutral voice).
using System;
using System.Collections.Generic;

namespace DuskDial.Setup
{
    public static partial class S
    {
        public static string Lang = "pt";
        static readonly Dictionary<string, string[]> D = new Dictionary<string, string[]>();   // key -> { pt, en }
        static void A(string k, string pt, string en) { D[k] = new string[] { pt, en }; }

        public static string T(string key, params object[] args)
        {
            string[] v;
            if (!D.TryGetValue(key, out v)) return key;
            string s = v[Lang == "en" ? 1 : 0];
            return args != null && args.Length > 0 ? string.Format(s, args) : s;
        }

        static S()
        {
            // ---- command line (console) messages
            A("cli_help", "DuskDial-Setup.exe [--folder <pasta>]... [--yes] [--dry-run] [--uninstall] [--remove-ini] [--remove-backups] [--all] [--isolated] [--lang pt|en] [--detect] [--log <arquivo>]\r\n  Sem opções abre a janela. --yes/--dry-run/--detect rodam sem janela (para testes e scripts).\r\n  Códigos de saída: 0 ok, 1 erro, 2 nada feito, 3 pasta inválida, 4 vários jogos, 5 jogo aberto, 6 arquivo não confere.",
                          "DuskDial-Setup.exe [--folder <folder>]... [--yes] [--dry-run] [--uninstall] [--remove-ini] [--remove-backups] [--all] [--isolated] [--lang pt|en] [--detect] [--log <file>]\r\n  With no options the window opens. --yes/--dry-run/--detect run without a window (tests and scripts).\r\n  Exit codes: 0 ok, 1 error, 2 nothing done, 3 invalid folder, 4 several games, 5 game running, 6 file mismatch.");
            A("cli_bad_folder", "Pasta inválida (sem ViceHook.dll nem pasta mods dentro): {0}", "Invalid folder (no ViceHook.dll and no mods folder inside): {0}");
            A("cli_no_hook", "A pasta {0} não tem ViceHook.dll. Use --allow-no-vicehook para instalar mesmo assim.", "The folder {0} has no ViceHook.dll. Use --allow-no-vicehook to install anyway.");
            A("cli_inside", "Usando a subpasta encontrada dentro da pasta escolhida: {0}", "Using the subfolder found inside the chosen folder: {0}");
            A("cli_none", "Não encontramos nenhum jogo.", "We could not find any game.");
            A("cli_ambiguous", "Vários jogos encontrados; use --folder <pasta> ou --all:", "Several games found; use --folder <folder> or --all:");
            A("cli_target", "Pasta do jogo: {0}", "Game folder: {0}");
            A("cli_noasi", "Este instalador não contém o DuskDial.asi.", "This installer does not contain DuskDial.asi.");
            A("cli_running", "O jogo está aberto ({0}). Feche o jogo e tente de novo.", "The game is open ({0}). Close the game and try again.");
            A("cli_dry_ok", "[SIMULAÇÃO] Instalaria o DuskDial em: {0}", "[DRY RUN] Would install DuskDial in: {0}");
            A("cli_ok", "Pronto! DuskDial instalado em: {0}", "Done! DuskDial installed in: {0}");
            A("cli_backup", "Cópia de segurança: {0}", "Backup: {0}");
            A("cli_ini_kept", "DuskDial.ini mantido.", "DuskDial.ini kept.");
            A("cli_would_restore", "Voltaríamos à versão anterior (restauraríamos {0}).", "Would go back to the previous version (would restore {0}).");
            A("cli_restored", "Voltamos à versão anterior (restaurada de {0}).", "Went back to the previous version (restored from {0}).");
            A("cli_kept", "Mantido:", "Kept:");
            A("cli_detail", "Detalhe técnico: {0}", "Technical detail: {0}");
            A("cli_fail_running", "Não deu para mexer no DuskDial em {0}: o jogo está aberto. Feche o jogo e tente de novo. Nada foi quebrado.", "Could not change DuskDial in {0}: the game is open. Close the game and try again. Nothing was broken.");
            A("cli_fail_write", "O Windows não deixou gravar em {0}. Escolha outra pasta. Nada foi alterado.", "Windows did not allow writing in {0}. Choose another folder. Nothing was changed.");
            A("cli_fail_hash", "O arquivo copiado não confere com o original; por segurança nada foi trocado em {0}. Baixe o instalador de novo.", "The copied file does not match the original; for safety nothing was replaced in {0}. Download the installer again.");
            A("cli_fail_other", "Algo deu errado em {0}. Nada foi alterado.", "Something went wrong in {0}. Nothing was changed.");
            A("cli_fail_cancelled", "Cancelado em {0}. Nada foi alterado.", "Cancelled in {0}. Nothing was changed.");
            A("cli_fail_none", "Algo deu errado em {0}.", "Something went wrong in {0}.");
            A("cli_fail", "Falhou em {0}: {1} {2}", "Failed in {0}: {1} {2}");
            A("cli_would_remove", "[SIMULAÇÃO] removeria", "[DRY RUN] would remove");
            A("cli_removed", "Removido:", "Removed:");
            A("cli_nothing", "Nada do DuskDial em {0}.", "Nothing of DuskDial in {0}.");
            LoadUi();
        }
    }
}
