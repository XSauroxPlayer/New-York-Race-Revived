# Background test run of game\NYR.exe: a framed window behind the others that is never activated, no sound, the real
# mouse and keyboard unused (wrapper/src/test.c), so the PC stays usable. The port saves the picture it shows every
# -Frames seconds in scratch\frames; a contact sheet goes to scratch\sheet.png. Prints the end of the run, any crash,
# the port's log, and checks that nothing was written to the registry or to the user's folders.
# Usage: pwsh -File tools/run_test.ps1 [-Seconds 60] [-Frames 3] [-Events "10:key:esc 15:click"] [-Level 2]
#        [-Set "display.max_fps=30"] [-Grep regex] [-GameArgs "..."] [-GameDir dist\x] [-Fullscreen] [-Fresh]
# -Fresh: the player's data (Save, registry.ini) set aside for the run and put back afterwards.
# -Events: see wrapper/src/test.c (key, down, up, type, move, at, focus).
# -Set: "section.key=value ..." written to NYRaceRevived.ini for this run only (restored afterwards).
# -Sliver: the window's last 2 pixels stay on the monitor, so that waiting for its refresh works as when playing.
# -WhilePlaying: start even if the person at the PC has a game open; only when they said so.
# -Tag name: runs in its own copy of the game (hard links, scratch\run_name; the port's files and Save are real copies),
#   with its own scratch\frames_name and scratch\sheet_name.png, so that runs with different tags go side by side.
# -Shots 20,30: at those seconds the game's windows are listed and pictured (tools/winshot.py) into scratch\shots.
param([int]$Seconds = 60, [double]$Frames = 3, [string]$Events = "", [int]$Level = 2, [string]$Set = "",
      [string]$Grep = "", [string]$GameArgs = "", [string]$GameDir = "", [switch]$Fullscreen, [switch]$Fresh,
      [string]$Shots = "", [switch]$Sliver, [switch]$WhilePlaying, [string]$Tag = "")
$root = Split-Path -Parent $PSScriptRoot
$game = if ($GameDir) { (Resolve-Path $GameDir).Path } else { Join-Path $root "game" }
$suffix = ""
if ($Tag) {
    $suffix = "_$Tag"
    $source = $game
    $game = Join-Path $root "scratch\run$suffix"
    New-Item -ItemType Directory -Force $game | Out-Null
    foreach ($f in Get-ChildItem $source -Recurse -File) {
        $rel = $f.FullName.Substring($source.Length + 1)
        if ($f.Extension -eq ".log") { continue }
        $dst = Join-Path $game $rel
        New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null
        if ($rel -match '^(Data|Movies|Music)\\') { if (!(Test-Path $dst)) { New-Item -ItemType HardLink -Path $dst -Target $f.FullName | Out-Null } }
        else { Copy-Item $f.FullName $dst -Force }
    }
}
$exe = Join-Path $game "NYR.exe"
$ini = Join-Path $game "NYRaceRevived.ini"
$log = Join-Path $game "NYRaceRevived.log"
$frameDir = Join-Path $root "scratch\frames$suffix"
if (Get-Process NYR -ErrorAction SilentlyContinue | Where-Object { $_.Path -notlike (Join-Path $root "scratch\run_*") -or $_.Path -eq $exe }) { "NYR.exe is already running (the user may be playing): not starting"; exit 1 }
# Never while the person at the PC plays: a known game open (also behind other windows), or a full-screen program in front
# (SHQueryUserNotificationState 2: full screen, 3: exclusive Direct3D).
$playing = Get-Process W40k, DarkCrusade, Soulstorm, DOW2 -ErrorAction SilentlyContinue
Add-Type -Namespace W -Name S -MemberDefinition '[DllImport("shell32.dll")] public static extern int SHQueryUserNotificationState(out int state);'
$state = 0
[W.S]::SHQueryUserNotificationState([ref]$state) | Out-Null
if (!$WhilePlaying -and ($playing -or $state -in 2, 3)) { "a game or a full-screen program is open ($($playing.Name -join ', '), state $state): not starting"; exit 1 }

$saved = if (Test-Path $ini) { Get-Content $ini -Raw } else { $null }
if ($Set) {
    Add-Type -Namespace W -Name P -MemberDefinition '[DllImport("kernel32.dll")] public static extern bool WritePrivateProfileString(string s, string k, string v, string f);'
    foreach ($kv in ($Set -split " " | Where-Object { $_ })) {
        $k, $v = $kv -split "=", 2
        $sec, $key = $k -split "\.", 2
        [W.P]::WritePrivateProfileString($sec, $key, $v, $ini) | Out-Null
    }
}
$playerData = @("Save", "registry.ini")
$aside = Join-Path $root "scratch\player_aside$suffix"
if ($Fresh) {
    if (Test-Path $aside) { throw "$aside exists: an earlier run did not put the player's data back" }
    New-Item -ItemType Directory $aside | Out-Null
    foreach ($n in $playerData) {
        $src = Join-Path $game $n
        if (Test-Path $src) { $dst = Join-Path $aside $n; New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null; Move-Item $src $dst }
    }
}

# what Windows would get from the game if the port let it through
$regKeys = @("HKCU\Software\Kalisto", "HKLM\Software\Kalisto", "HKCU\Software\Classes\VirtualStore\MACHINE\SOFTWARE\WOW6432Node\Kalisto")
$diKey = "HKCU\System\CurrentControlSet\Control\MediaProperties\PrivateProperties\DirectInput"
$regBefore = @{}
foreach ($k in $regKeys) { $regBefore[$k] = [bool](reg.exe query $k 2>$null) }
$diBefore = (reg.exe query $diKey /s 2>$null | Select-String -SimpleMatch "NYR.EXE").Count
$valueChecks = @{
    "Direct3D's MostRecentApplication" = { (Get-ItemProperty "HKCU:\Software\Classes\VirtualStore\MACHINE\SOFTWARE\WOW6432Node\Microsoft\Direct3D\MostRecentApplication" -ErrorAction SilentlyContinue).Name }
    "compatibility layers (HKCU)" = { ((Get-ItemProperty "HKCU:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers" -ErrorAction SilentlyContinue).PSObject.Properties.Name | Where-Object { $_ -like "$game\*" }) -join ";" }
    "compatibility layers (HKLM)" = { ((Get-ItemProperty "HKLM:\Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers" -ErrorAction SilentlyContinue).PSObject.Properties.Name | Where-Object { $_ -like "$game\*" }) -join ";" }
}
$valuesBefore = @{}
foreach ($n in $valueChecks.Keys) { $valuesBefore[$n] = & $valueChecks[$n] }

$env:NYR_TEST_BACKGROUND = "1"
$env:NYR_TEST_FULLSCREEN = if ($Fullscreen) { "1" } else { "0" }
$env:NYR_TEST_MUTE = "1"
$env:NYR_INPUT = $Events
$env:NYR_LOG_LEVEL = $Level
$env:NYR_FRAMES = $Frames.ToString([cultureinfo]::InvariantCulture)   # not "0,5"
$env:NYR_FRAMES_DIR = $frameDir
$env:NYR_WATCHDOG = "1"
$env:NYR_TEST_SLIVER = if ($Sliver) { "1" } else { "0" }
Remove-Item $frameDir -Recurse -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force $frameDir | Out-Null
Remove-Item $log -ErrorAction SilentlyContinue
$t0 = Get-Date
$psi = [System.Diagnostics.ProcessStartInfo]::new($exe, $GameArgs)
$psi.WorkingDirectory = $game
$psi.UseShellExecute = $false
$p = [System.Diagnostics.Process]::Start($psi)
$shotDir = Join-Path $root "scratch\shots$suffix"
# a string: pwsh -File passes "20,35" as text (an [int[]] would read it as 2035 in an Italian locale)
$shotTimes = @($Shots -split '[,; ]+' | Where-Object { $_ } | ForEach-Object { [int]$_ } | Sort-Object)
if ($shotTimes.Count) { Remove-Item $shotDir -Recurse -ErrorAction SilentlyContinue }
foreach ($t in $shotTimes) {
    $wait = $t * 1000 - ((Get-Date) - $t0).TotalMilliseconds
    if ($wait -gt 0 -and $p.WaitForExit([int]$wait)) { break }
    "---- windows at $t s"
    python (Join-Path $PSScriptRoot "winshot.py") $p.Id $shotDir "t$t"
}
$left = $Seconds * 1000 - ((Get-Date) - $t0).TotalMilliseconds
if ($left -lt 0) { $left = 0 }
if (-not $p.WaitForExit([int]$left)) {
    $p.Refresh(); "game still running after $Seconds s ({0:n1} s of CPU): closing it" -f $p.TotalProcessorTime.TotalSeconds
    Stop-Process -Id $p.Id -Force
} else { "game exited after {0:n1} s with code 0x{1:X8}" -f ((Get-Date) - $t0).TotalSeconds, $p.ExitCode }
Start-Sleep -Seconds 1
if ($null -ne $saved) { Set-Content -Path $ini -Value $saved -NoNewline }
if ($Fresh) {
    $runData = Join-Path $root "scratch\last_run_data$suffix"
    Remove-Item $runData -Recurse -Force -ErrorAction SilentlyContinue
    New-Item -ItemType Directory $runData | Out-Null
    foreach ($n in $playerData) {
        $src = Join-Path $game $n
        if (Test-Path $src) { $dst = Join-Path $runData $n; New-Item -ItemType Directory -Force (Split-Path $dst) | Out-Null; Move-Item $src $dst }
        $back = Join-Path $aside $n
        if (Test-Path $back) { Move-Item $back $src }
    }
    Remove-Item $aside -Recurse -Force
    "the run's player data is in $runData"
}

Get-WinEvent -FilterHashtable @{ LogName = 'Application'; Id = 1000; StartTime = $t0 } -ErrorAction SilentlyContinue |
    Where-Object { $_.Message -match 'NYR.exe' } | ForEach-Object { "CRASH: " + (($_.Message -split "`n")[0..6] -join " | ") }
python (Join-Path $PSScriptRoot "sheet.py") (Join-Path $root "scratch\sheet$suffix.png") 5 $frameDir 2>$null

"---- registry and user folders"
$written = $false
foreach ($k in $regKeys) {
    if (-not $regBefore[$k] -and (reg.exe query $k 2>$null)) { "WRITTEN: $k"; $written = $true }
}
$diAfter = (reg.exe query $diKey /s 2>$null | Select-String -SimpleMatch "NYR.EXE").Count
if ($diAfter -gt $diBefore) { "WRITTEN: DirectInput's MediaProperties entry for NYR.EXE"; $written = $true }
foreach ($n in $valueChecks.Keys) {
    $now = & $valueChecks[$n]
    if ("$now" -ne "$($valuesBefore[$n])") { "WRITTEN: $n = $now"; $written = $true }
}
if (-not $written) { "nothing written" }

if (Test-Path $log) {
    "---- $(Split-Path -Leaf $log)"
    $lines = Get-Content $log
    if ($Grep) { $lines = $lines | Select-String $Grep }
    $lines | Select-Object -First 250
}
