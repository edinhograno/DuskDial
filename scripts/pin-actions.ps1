# Prints the commit SHA of a tag for an action, to update pinned `uses:` lines.  Usage: .\pin-actions.ps1 actions/checkout v4.2.2
param([Parameter(Mandatory)][string]$Repo, [Parameter(Mandatory)][string]$Tag)
$r = Invoke-RestMethod "https://api.github.com/repos/$Repo/git/ref/tags/$Tag"
if ($r.object.type -eq 'tag') { $r = Invoke-RestMethod $r.object.url; }
"$Repo@$($r.object.sha)  # $Tag"
