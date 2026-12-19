# Hot reloads the plugin in a running DF game (dev)
# The plugin has to be built already (see CONTRIBUTING.md)
#
#   .\scripts\deploy.ps1 -DFHackBuild C:\dev\dfhack\build
#  .\scripts\deploy.ps1 -DFHackBuild C:\dev\dfhack\build -DF 'D:\Games\Dwarf Fortress' -Llm
#
# -Llm turns the LLM translation back on after the reload
param(
    [Parameter(Mandatory = $true)][string]$DFHackBuild,
    [string]$DF = 'C:\Program Files (x86)\Steam\steamapps\common\Dwarf Fortress',
    [switch]$Llm
)
$ErrorActionPreference = 'Stop'
$run = Join-Path $DF 'hack\dfhack-run.exe'
$src = Join-Path $DFHackBuild 'plugins\external\trad\trad.plug.dll'
$dst = Join-Path $DF 'hack\plugins\trad.plug.dll'
if (-not (Test-Path $src)) { throw "plugin introuvable : $src" }

& $run trad llm off 2>$null | Out-Null
& $run disable trad 2>$null | Out-Null
& $run unload trad 2>$null | Out-Null
# Windows keeps the DLL open for a while after unloading: rename it instead of overwriting it
if (Test-Path "$dst.old") { Remove-Item "$dst.old" -ErrorAction SilentlyContinue }
if (Test-Path $dst) { Rename-Item $dst 'trad.plug.dll.old' }
Copy-Item $src $dst
& $run load trad
& $run enable trad
if ($Llm) { & $run trad llm on }
