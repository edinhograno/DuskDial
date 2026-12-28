# O que falta fazer (pt-BR)

O repositório já existe: https://github.com/edinhograno/DuskDial (público); `origin` local aponta para ele via SSH. `<OWNER>`=`edinhograno` e `<REPO>`=`DuskDial` já estão preenchidos.

## 1. Primeiro push
Feito: a branch `main` já está no GitHub (o push foi feito depois do `scripts\privacy-scan.ps1`).

## 2. Ligar o GitHub Actions
Aba **Actions** do repositório. Se aparecer "I understand my workflows, go ahead and enable them", clique.

## 3. Chave de assinatura (obrigatória: o release recusa sair sem assinatura)
1. Gere a chave offline e preencha `DD_PUBKEY_0` (comandos em `docs/RELEASING.md`, "Signing key").
2. Settings → **Environments** → New environment `release`; em "Required reviewers" coloque você; em "Deployment branches and tags" deixe só tags `v*`.
3. Nesse environment crie o secret `DUSKDIAL_SIGNING_KEY` com o conteúdo do `.pem`. Guarde o `.pem` fora do repositório.

## 4. Ajustes do repositório
Lista completa em `docs/RELEASING.md`, "Owner TODO": proteger `main`, regra de tags `v*`, **Immutable releases**, secret scanning + push protection, 2FA.

## 5. Primeiro release
```
git tag v0.1.0
git push origin v0.1.0
```
Acompanhe em Actions → **release**, aprove o job `publish`. Resultado: página Releases com `DuskDial-Setup-v0.1.0.exe` (instalador), `DuskDial-v0.1.0.zip`, `SHA256SUMS.txt` e `SHA256SUMS.txt.sig`.

## 6. Screenshots
Salve capturas em `docs/img/screenshot-dial.png` e `docs/img/screenshot-panel.png` (sem pastas pessoais na imagem) e faça commit.

## Antes de cada push
`powershell scripts\privacy-scan.ps1` precisa passar (repo público: nada de nome real, e-mail, usuário do Windows ou caminhos locais).
