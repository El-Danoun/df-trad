# Builds the install package for a language (nothing is published)
#
#   .\scripts\package.ps1 -Lang fr -DFHackBuild C:\dev\dfhack\build
#  .\scripts\package.ps1 -Lang fr -DFHackBuild C:\dev\dfhack\build -Llama C:\tools\llama.cpp
#
# Output: dist\trad-<lang>-<date>\ and its .zip, to copy as is into the
# Dwarf Fortress folder. Data comes from build\data\<lang> (py tools\build.py <lang>)
# The LLM cache is never put in the package: it fills up while playing
# -Llama adds llama.cpp (bin folder) and the first .gguf model of its models folder
# (several GB: no zip in that case)
param(
    [string]$Lang = 'fr',
    [Parameter(Mandatory = $true)][string]$DFHackBuild,
    [string]$Llama
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$data = Join-Path $root "build\data\$Lang"
if (-not (Test-Path (Join-Path $data 'dict.tsv'))) { throw "données absentes : lancer py tools\build.py $Lang" }
$dist = Join-Path $root ("dist\trad-$Lang-" + (Get-Date -Format 'yyyy-MM-dd'))
if (Test-Path $dist) { Remove-Item $dist -Recurse -Force }
$pkg = Join-Path $dist 'hack\trad'
New-Item -ItemType Directory -Force (Join-Path $dist 'hack\plugins'), (Join-Path $pkg $Lang), (Join-Path $pkg 'lua'),
    (Join-Path $pkg 'traces'), (Join-Path $dist 'dfhack-config\init') | Out-Null

Copy-Item (Join-Path $DFHackBuild 'plugins\external\trad\trad.plug.dll') (Join-Path $dist 'hack\plugins')
Get-ChildItem $data -File | Where-Object { $_.Name -notin 'llm_cache.tsv', 'order_dyn.tsv' } |
    Copy-Item -Destination (Join-Path $pkg $Lang)
Copy-Item (Join-Path $root 'lua\*.lua') (Join-Path $pkg 'lua')
Set-Content -Encoding ascii -NoNewline -Path (Join-Path $pkg 'language.txt') -Value $Lang
Copy-Item (Join-Path $root 'README.md'), (Join-Path $root 'LICENSE'), (Join-Path $root 'NOTICE.md') $pkg

@'
# Dwarf Fortress translation (trad plugin), see hack/trad/README.md
enable trad
# Generated texts (announcements, sheets, Legends) translated by the local LLM, if it's installed:
# trad llm on
'@ | Set-Content -Encoding utf8 (Join-Path $dist 'dfhack-config\init\dfhack_trad.init')

if ($Llama) {
    $model = Get-ChildItem (Join-Path $Llama 'models\*.gguf') | Sort-Object Name | Select-Object -First 1
    if (-not $model) { throw "aucun modèle .gguf dans $Llama\models" }
    New-Item -ItemType Directory -Force (Join-Path $pkg 'llama\models') | Out-Null
    Copy-Item (Join-Path $Llama 'bin') (Join-Path $pkg 'llama\bin') -Recurse
    Copy-Item $model.FullName (Join-Path $pkg 'llama\models')
    Write-Output "paquet : $dist (avec $($model.Name))"
} else {
    Compress-Archive -Path (Join-Path $dist '*') -DestinationPath "$dist.zip" -Force
    Write-Output "paquet : $dist"
    Write-Output "archive : $dist.zip"
}
