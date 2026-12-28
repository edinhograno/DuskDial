// Window copy (PT / EN). Source: installer SPEC sections 9, 11, 12, 13 and preview-v5 (strings verbatim, placeholders as {0}/{1}).
using System;

namespace DuskDial.Setup
{
    public static partial class S
    {
        static void LoadUi()
        {
            A("app", "Instalador do DuskDial", "DuskDial Installer");
            // top bar
            A("nv1", "Buscar", "Find"); A("nv2", "Confirmar", "Confirm"); A("nv3", "Instalar", "Install"); A("nv4", "Pronto", "Done");
            A("c_err", "Erro", "Error"); A("c_warn", "Atenção", "Heads up"); A("c_rm", "Remover", "Remove"); A("c_rmd", "Removido", "Removed"); A("c_rst", "Restaurado", "Restored");
            A("minb", "Minimizar", "Minimize"); A("closeb", "Fechar", "Close"); A("langb", "Idioma / Language", "Idioma / Language");
            // welcome
            A("w_title", "Bem-vindo ao DuskDial", "Welcome to DuskDial");
            A("w_text", "Instala o velocímetro no seu GTA VI em poucos cliques. Seu jogo e seus ajustes ficam protegidos.", "Adds the speedometer to your GTA VI in a few clicks. Your game and your settings stay protected.");
            A("w_note", "Não precisa de administrador.", "No administrator needed.");
            A("disc", "Projeto fã não oficial e sem fins lucrativos. Não é afiliado, endossado nem patrocinado pela Rockstar Games, pela Take-Two Interactive, pelo VODKA nem pelo ViceHook. Nenhum arquivo do jogo é distribuído.",
                      "Unofficial, free fan project. Not affiliated with, endorsed by or sponsored by Rockstar Games, Take-Two Interactive, VODKA or ViceHook. No game files are distributed.");
            A("install", "Instalar", "Install"); A("uninstall", "Desinstalar...", "Uninstall...");
            A("cancel", "Cancelar", "Cancel"); A("back", "Voltar", "Back"); A("next", "Continuar", "Continue"); A("close", "Fechar", "Close");
            // search
            A("s_title", "Procurando seu jogo...", "Looking for your game...");
            A("s_text", "Isso é automático: você não precisa fazer nada.", "This is automatic: you don't need to do anything.");
            A("L1", "Jogos abertos agora", "Games running now"); A("L2", "Atalhos e launchers", "Shortcuts and launchers");
            A("L3", "Pastas dos seus discos", "Folders on your drives"); A("L4", "Conferindo a pasta dos mods", "Checking the mods folder");
            A("looking", "Olhando:", "Looking at:");
            A("us_title", "Procurando o DuskDial...", "Looking for DuskDial...");
            // choose / confirm
            A("c_text1", "Confira se \u00e9 este jogo. O ViceHook \u00e9 o arquivo que permite usar mods.", "Check that this is your game. ViceHook is the file that allows mods.");
            A("nofolder", "N\u00e3o encontrei essa pasta. Ela pode ter sido movida ou apagada.", "I could not find that folder. It may have been moved or deleted.");
            A("undo_t", "Desfazendo...", "Undoing..."); A("undo_l", "Voltando ao que estava antes", "Putting everything back as it was"); A("undo_x", "É só um instante.", "Just a moment.");
            A("paintfail", "Algo deu errado ao desenhar esta tela. Feche e abra o instalador de novo.", "Something went wrong drawing this screen. Close and reopen the installer."); A("c_title", "Encontramos estes jogos", "We found these games"); A("c_title1", "Encontramos um jogo", "We found a game");
            A("c_text", "Marcamos o mais provável. O ViceHook é o arquivo que permite usar mods.", "We marked the most likely one. ViceHook is the file that allows mods.");
            A("all", "Instalar em todos", "Install on all"); A("manual", "Escolher pasta manualmente...", "Choose folder manually...");
            A("already", "Já instalado: será atualizado", "Already installed: will be updated");
            A("sure", "Encontrado com certeza", "Found for sure"); A("maybe", "Parece ser este, confira", "Looks like this one, please check");
            A("found", "Encontramos o {0}. Os mods ficam em:", "We found {0}. Mods go in:"); A("found_t", "Encontramos o seu {0}", "We found your {0}");
            A("notthis", "Não é este? Escolher outro", "Not this one? Choose another");
            A("foundnote", "Usaremos a subpasta “mods” que encontramos dentro da pasta escolhida.", "We will use the “mods” subfolder we found inside the folder you picked.");
            A("pickhint", "Marque pelo menos um jogo para continuar.", "Select at least one game to continue.");
            A("k_title", "Tudo certo para instalar?", "Ready to install?"); A("upd", "Atualizar agora", "Update now"); A("installnow", "Instalar agora", "Install now"); A("others", "Outros resultados ({0})", "Other results ({0})"); A("fewer", "Mostrar só os melhores", "Show only the best"); A("k_updt", "Vamos atualizar o DuskDial", "Let's update DuskDial");
            A("k_where", "Onde", "Where"); A("k_copy", "O que vamos copiar", "What we will copy"); A("k_keep", "O que fica protegido", "What stays protected");
            A("k_c1", "DuskDial.asi para a pasta do jogo", "DuskDial.asi into the game folder");
            A("k_k1", "Uma cópia de segurança da versão que já estiver lá", "A backup of the version already there");
            A("k_k2", "Seus ajustes (DuskDial.ini) não serão trocados", "Your settings (DuskDial.ini) will not be replaced");
            A("k_k3", "Nenhum outro arquivo do jogo é alterado", "No other game file is changed");
            // mods_ask / none_ask / pick_bad / w_vh / pre_run
            A("m_t", "Encontramos o jogo, mas não a pasta dos mods", "We found the game, but not the mods folder");
            A("m_x", "Procure a pasta que tem o arquivo ViceHook.dll dentro. Quase sempre ela se chama “mods” e fica dentro da pasta do jogo.", "Look for the folder that has the file ViceHook.dll inside. It is almost always called “mods” and sits inside the game folder.");
            A("m_btn", "Escolher pasta dos mods...", "Choose mods folder..."); A("m_game", "Jogo encontrado:", "Game found:");
            A("n_t", "Não encontramos nenhum jogo", "We could not find any game");
            A("n_x", "Procuramos nos jogos abertos, nos atalhos e nos seus discos. Escolha a pasta onde o jogo está instalado: a pasta dos mods nós encontramos automaticamente.", "We looked in running games, shortcuts and on your drives. Choose the folder where the game is installed: we find the mods folder automatically.");
            A("n_btn", "Escolher pasta do jogo...", "Choose game folder...");
            A("pk_game", "Escolha a pasta onde o jogo está instalado.", "Choose the folder where the game is installed.");
            A("pk_mods", "Escolha a pasta dos mods (a que tem o ViceHook.dll).", "Choose the mods folder (the one with ViceHook.dll).");
            A("pb_t", "Esta pasta não serve", "This folder will not work");
            A("pb_x", "Não encontramos o ViceHook.dll aqui, nem uma pasta “mods” dentro dela. Escolha a pasta onde o jogo está instalado, ou a pasta “mods” que tem o ViceHook.dll.", "We did not find ViceHook.dll here, nor a “mods” folder inside it. Choose the folder where the game is installed, or the “mods” folder that has ViceHook.dll.");
            A("pb_btn", "Escolher outra pasta...", "Choose another folder...");
            A("pd_t", "Esta pasta “mods” não tem o ViceHook", "This “mods” folder has no ViceHook");
            A("pd_x", "Encontramos uma pasta “mods”, mas sem o ViceHook.dll dentro. Sem ele o DuskDial não carrega. Escolha a pasta “mods” certa, ou use esta mesmo assim.", "We found a “mods” folder, but without ViceHook.dll inside. Without it DuskDial does not load. Choose the right “mods” folder, or use this one anyway.");
            A("pd_use", "Usar mesmo assim", "Use it anyway");
            A("w_t", "Não achamos o ViceHook nesta pasta", "We could not find ViceHook in this folder");
            A("w_x", "Sem o ViceHook (ViceHook.dll) o DuskDial não carrega. Confira se esta é mesmo a pasta do jogo.", "Without ViceHook (ViceHook.dll) DuskDial does not load. Check this is really the game folder.");
            A("anyway", "Instalar mesmo assim", "Install anyway");
            A("pr_t", "O jogo está aberto", "The game is open");
            A("pr_x", "Feche o jogo. Continuamos automaticamente assim que ele fechar.", "Close the game. We will continue automatically as soon as it closes.");
            A("pr_wait", "Esperando o jogo fechar...", "Waiting for the game to close...");
            // install
            A("i_title", "Instalando o DuskDial...", "Installing DuskDial..."); A("i_note", "Não feche esta janela.", "Do not close this window.");
            A("st1", "Guardando uma cópia de segurança", "Saving a backup"); A("st2", "Copiando o DuskDial", "Copying DuskDial");
            A("st3", "Conferindo se o arquivo está íntegro", "Checking the file is intact"); A("st4", "Deixando o Windows confiar no arquivo", "Letting Windows trust the file");
            A("gn", "Jogo {0} de {1}: ", "Game {0} of {1}: ");
            A("x_t", "Parar a instalação?", "Stop the installation?");
            A("x_x", "Se você parar agora, os jogos já feitos continuam instalados e o jogo atual volta como estava.", "If you stop now, games already done stay installed and the current game goes back to how it was.");
            A("x_keep", "Continuar instalando", "Keep installing"); A("x_stop", "Parar e desfazer este jogo", "Stop and undo this game");
            // success / partial
            A("ok_title", "Pronto! Abra o jogo e aperte Page Up", "Done! Open the game and press Page Up");
            A("ok_text", "O painel do DuskDial abre com a tecla Page Up (a tecla padrão). Lá você ajusta cores, tamanho e posição.", "The DuskDial panel opens with the Page Up key (the default key). There you can adjust colors, size and position.");
            A("ok_n", "Instalado em:", "Installed in:"); A("openf", "Abrir pasta", "Open folder"); A("hint_ok", "abre o painel no jogo", "opens the panel in the game");
            A("p_t", "Instalado em parte", "Partly installed");
            A("p_x", "Alguns jogos não foram atualizados. Os que falharam continuam como estavam.", "Some games were not updated. The ones that failed stay as they were.");
            A("p_retry", "Tentar só os que falharam", "Try only the failed ones"); A("failed", "Não instalado", "Not installed"); A("okdone", "Instalado", "Installed");
            A("r_run", "O jogo está aberto", "The game is open"); A("r_write", "Sem permissão para gravar na pasta", "No permission to write in the folder");
            A("r_hash", "O arquivo copiado não confere", "The copied file does not match"); A("r_other", "Algo deu errado", "Something went wrong");
            // errors
            A("e1_t", "O jogo está aberto", "The game is open");
            A("e1_x", "Feche o jogo e tente de novo. O Windows não deixa trocar arquivos enquanto ele roda.", "Close the game and try again. Windows does not let files be replaced while it runs.");
            A("retry", "Tentar de novo", "Try again");
            A("e2_t", "O arquivo copiado não confere", "The copied file does not match");
            A("e2_x", "Por segurança, nenhum arquivo do seu jogo foi trocado. Baixe o instalador de novo e tente outra vez.", "For safety, no file in your game was replaced. Download the installer again and retry.");
            A("copyd", "Copiar detalhes", "Copy details"); A("copied", "Detalhes copiados.", "Details copied.");
            A("e3_t", "Sem permissão para gravar nesta pasta", "No permission to write in this folder");
            A("e3_x", "O Windows não deixou salvar arquivos em", "Windows did not allow saving files in");
            A("e3_h", "Escolha outra pasta ou mova o jogo para fora de “Arquivos de Programas”.", "Choose another folder or move the game out of “Program Files”.");
            A("other", "Escolher outra pasta...", "Choose another folder...");
            A("e4_t", "Algo deu errado", "Something went wrong");
            A("e4_x", "Nada foi alterado no seu jogo. Tente de novo; se continuar, use “Copiar detalhes” e envie para quem te passou o DuskDial.", "Nothing was changed in your game. Try again; if it keeps happening, use “Copy details” and send it to whoever gave you DuskDial.");
            // uninstall
            A("up_t", "Qual jogo remover?", "Which game to remove?");
            A("up_x", "O DuskDial está instalado nestes jogos. Marque de onde quer remover.", "DuskDial is installed in these games. Select where to remove it.");
            A("u_title", "Remover o DuskDial?", "Remove DuskDial?");
            A("u_text", "Vamos restaurar a versão que estava no seu jogo antes do DuskDial.", "We will restore the version that was in your game before DuskDial.");
            A("u_text0", "Vamos apagar o DuskDial.asi deste jogo.", "We will delete DuskDial.asi from this game.");
            A("u_wipe", "Apagar também minhas configurações e backups", "Also delete my settings and backups");
            A("remove", "Remover", "Remove");
            A("ud_h1", "Voltamos à versão anterior", "Back to the previous version"); A("ud_h0", "O DuskDial saiu do seu jogo", "DuskDial is out of your game");
            A("ud_sub1", "O arquivo original voltou para o lugar.", "The original file is back in place.");
            A("ud_sub0", "Não havia versão anterior para restaurar.", "There was no previous version to restore.");
            A("ud_keep", "Suas configurações ficaram guardadas.", "Your settings were kept.");
            A("ud_gone", "Suas configurações e backups também foram apagados.", "Your settings and backups were also deleted.");
            A("ud_stay_l", "Ficaram no jogo", "Kept in the game");
            A("un_t", "Não encontramos o DuskDial instalado", "We could not find DuskDial installed");
            A("un_x", "Nenhum dos jogos conhecidos tem o DuskDial. Se você instalou em outra pasta, escolha-a.", "None of the known games has DuskDial. If you installed it elsewhere, choose that folder.");
            A("ur_t", "Não deu para remover: o jogo está aberto", "Could not remove: the game is open");
            A("ur_x", "Feche o jogo e tente de novo.", "Close the game and try again.");
            A("uw_t", "Não deu para remover", "Could not remove");
            A("uw_x", "Nada foi quebrado. Tente de novo; se continuar, use “Copiar detalhes”.", "Nothing was broken. Try again; if it keeps happening, use “Copy details”.");
            // folder dialogs / tooltips
            A("dlg_game", "Escolha a pasta onde o jogo está instalado.", "Choose the folder where the game is installed.");
            A("dlg_mods", "Escolha a pasta dos mods (a que tem o ViceHook.dll).", "Choose the mods folder (the one with ViceHook.dll).");
            A("unnamed", "Pasta escolhida", "Chosen folder");
        }
    }
}
