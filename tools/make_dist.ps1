# Builds the playable release: the game files from the original CD plus our d3d8.dll, launcher, settings and readme.
# Usage: pwsh -File tools/make_dist.ps1 [-Iso "path\to\disc.iso"]
# Writes dist\NewYorkRace\ and dist\New-York-Race-Revived.zip. Needs Python 3, 7-Zip and Visual Studio 2022 (C++).
param([string]$Iso = "")
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root "dist"
$game = Join-Path $dist "NewYorkRace"
$zip = Join-Path $dist "New-York-Race-Revived.zip"
$sevenZip = "$env:ProgramFiles\7-Zip\7z.exe"
if (-not (Test-Path $sevenZip)) { throw "7-Zip not found: $sevenZip" }

Remove-Item $dist -Recurse -Force -ErrorAction SilentlyContinue
$isoArgs = @()
if ($Iso) { $isoArgs += "--iso", $Iso }
python (Join-Path $root "tools\build.py") @isoArgs --out $game
if ($LASTEXITCODE) { throw "tools\build.py failed" }
$icon = Join-Path $root "launcher\build\nyrace.ico"
if (-not (Test-Path $icon)) {
    New-Item -ItemType Directory -Force (Split-Path $icon) | Out-Null
    python (Join-Path $root "tools\icon.py") (Join-Path $game "NYR.exe") $icon
}
& (Join-Path $root "build.bat")
if ($LASTEXITCODE) { throw "build failed" }
Copy-Item (Join-Path $root "wrapper\build\out\Release\d3d8.dll"), (Join-Path $root "launcher\build\Release\NYRaceRevived.exe"),
    (Join-Path $root "wrapper\NYRaceRevived.ini"), (Join-Path $root "docs\README-Revived.txt") $game

# everything the game needs must be there (its folder "Save" is made at the first start)
$needed = @("NYR.exe", "Ir50_32.dll", "d3d8.dll", "NYRaceRevived.exe", "NYRaceRevived.ini", "README-Revived.txt",
    "Data\RUNTIME.KBF", "Data\SOUND.KBF", "Data\BITMAP.KBF", "Data\INI.KBF")
$needed += 1..13 | ForEach-Object { "Data\TRACK{0:00}.KBF" -f $_ }
$needed += $needed | Where-Object { $_ -like "*.KBF" -and $_ -notlike "*TRACK13*" } | ForEach-Object { $_ -replace "KBF$", "KIX" }
$needed += "intro", "Partner", "credits", "trailer" | ForEach-Object { "Movies\$_.avi" }
$needed += "BF01_04", "BF02_08", "BF03_05", "CT01_11", "CT02_07", "CT03_03", "JS01_06", "JS02_09", "JS03_02", "MC01_01",
    "MC02_12", "MC03_10", "Menu", "Replay" | ForEach-Object { "Music\$_.wav" }
# (the disc has no TRACK13.KIX)
foreach ($f in $needed) { if (-not (Test-Path (Join-Path $game $f))) { throw "missing in the release: $f" } }

& $sevenZip a -tzip -mx=7 -mmt=8 $zip $game | Out-Null
if ($LASTEXITCODE) { throw "zip failed" }
Write-Output "$zip ($([math]::Round((Get-Item $zip).Length / 1MB)) MB)"
Write-Output "SHA-256 $((Get-FileHash $zip -Algorithm SHA256).Hash.ToLower())"
