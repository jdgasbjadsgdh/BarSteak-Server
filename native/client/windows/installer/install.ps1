# BarSteak for the Windows StarBreak client: install or uninstall.
#   INSTALL.cmd [SBPE folder]     UNINSTALL.cmd
#   install.ps1 -Dest <folder> -NoSteam   (tests: another folder, and Steam's
#                                          and SBPE's settings left alone)
# Installs to %LOCALAPPDATA%\BarSteak (no administrator rights). Never writes
# into the StarBreak game folder. The client (module, launcher logic,
# Singleplayer server) goes to versions\<serial>\, which BarSteakLaunch.exe
# then keeps up to date from the BarSteak server (signed updates,
# research/docs/CLIENT_UPDATES.md). Steam's Launch Options are set only while
# Steam is closed (with backups); otherwise the line to paste is printed and
# copied to the clipboard.
param([switch]$Uninstall, [string]$Sbpe = '', [string]$Dest = '', [switch]$NoSteam)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$dest = if ($Dest) { $Dest } else { Join-Path $env:LOCALAPPDATA 'BarSteak' }
$pinned = '704846172eefa3d91c94d184df927533a54b55c4dce2ebaf37b50439825807f6'
$launcher = Join-Path $dest 'BarSteakLaunch.exe'
$launchLine = '"' + $launcher + '" %command%'

function Find-SbpeRoots {
    $roots = @()
    if ($Sbpe) { $roots += $Sbpe.Trim('"') }
    else {
        $places = @([Environment]::GetFolderPath('Desktop'), (Join-Path $env:USERPROFILE 'Downloads'), [Environment]::GetFolderPath('MyDocuments'))
        foreach ($place in $places) {
            if (-not (Test-Path $place)) { continue }
            Get-ChildItem $place -Recurse -Depth 2 -Filter manager.py -ErrorAction SilentlyContinue | ForEach-Object {
                $root = $_.DirectoryName
                if ((Test-Path (Join-Path $root 'plugins')) -and (Test-Path (Join-Path $root 'pypy')) -and ($root -notmatch 'backup')) { $roots += $root }
            }
        }
    }
    return $roots | Select-Object -Unique
}

# Windows Security (Microsoft Defender) can wrongly flag the unsigned
# BarSteakLaunch.exe and quarantine it (USER-REPORTED 2026-11-10: a player's
# install stopped with "the file contains a virus or potentially unwanted
# software", and the file was gone on the next run). Say so plainly.
function Show-SecurityHelp([string]$file) {
    Write-Host ''
    Write-Host "Windows Security blocked or removed $file." -ForegroundColor Red
    Write-Host 'BarSteak is not malware. Its launcher starts StarBreak and loads the BarSteak module into it, which antivirus' -ForegroundColor Yellow
    Write-Host 'programs sometimes mistake for an attack. To restore just this file (leave Windows Security switched on):' -ForegroundColor Yellow
    Write-Host '  1. Open Windows Security > Virus & threat protection > Protection history.'
    Write-Host '  2. Click the BarSteak entry (it names BarSteakLaunch.exe), then Actions > Allow on device (or Restore).'
    Write-Host '  3. If the file was deleted, unzip the BarSteak ZIP again.'
    Write-Host '  4. Run INSTALL.cmd again.'
    Write-Host 'The BarSteak README.txt has the same steps.'
}
function Test-PackageFiles([string[]]$names, [string]$root) {
    foreach ($name in $names) {
        $path = Join-Path $root $name
        if (-not (Test-Path $path)) { Show-SecurityHelp $path; exit 1 }
    }
}

function Run-SteamSetup([string]$mode) {
    if ($NoSteam) { Write-Host '  Left alone (-NoSteam).'; return 0 }
    if (-not (Test-Path $launcher)) { return 4 }
    try { $process = Start-Process -FilePath $launcher -ArgumentList $mode -Wait -PassThru }
    catch {
        if ("$_" -match 'virus|unwanted') { Show-SecurityHelp $launcher; exit 1 }
        Write-Host "  Could not start BarSteakLaunch.exe: $_" -ForegroundColor Yellow
        return 4
    }
    $summary = Join-Path $dest 'steam-setup.txt'
    if (Test-Path $summary) { Get-Content $summary | ForEach-Object { Write-Host "  $_" } }
    return $process.ExitCode
}

function Find-Game {
    $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
    if (-not $steam) { return $null }
    $libraries = @($steam)
    $vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
    if (Test-Path $vdf) { $libraries += (Select-String -Path $vdf -Pattern '"path"\s+"([^"]+)"' | ForEach-Object { $_.Matches[0].Groups[1].Value -replace '\\\\', '\' }) }
    foreach ($library in $libraries) {
        $game = Join-Path $library 'steamapps\common\StarBreak\mvmmoclient.exe'
        if (Test-Path $game) { return (Resolve-Path $game).Path }
    }
    return $null
}

if (Get-Process mvmmoclient -ErrorAction SilentlyContinue) {
    Write-Host 'StarBreak is running. Close it and run this again.' -ForegroundColor Red
    exit 1
}

if ($Uninstall) {
    Write-Host 'Removing BarSteak for Windows StarBreak...'
    $code = Run-SteamSetup '--steam-undo'
    if ($code -eq 3) { Write-Host '  Quit Steam and run UNINSTALL.cmd again to restore its Launch Options, or clear them in Steam > StarBreak > Properties.' -ForegroundColor Yellow }
    $ours = Join-Path $here 'plugins\barsteak.py'
    if (-not (Test-Path $ours)) { $ours = Join-Path $dest 'plugins\barsteak.py' }
    # -NoSteam (tests) leaves SBPE alone here too, as the install does.
    $sbpeRoots = if ($NoSteam) { @() } else { @(Find-SbpeRoots) }
    foreach ($root in $sbpeRoots) {
        $plugin = Join-Path $root 'plugins\barsteak.py'
        if ((Test-Path $plugin) -and (Test-Path $ours) -and ((Get-FileHash $plugin).Hash -eq (Get-FileHash $ours).Hash)) {
            Remove-Item $plugin
            Write-Host "  SBPE plugin removed: $root"
        }
    }
    if ($code -ne 3) {
        foreach ($name in 'barsteak_client.dll', 'BarSteakLaunch.exe', 'BarSteakLaunch.old.exe', 'BarSteakLaunch.new.exe', 'README.txt', 'plugins', 'server', 'versions', 'update', 'VERSION') {
            $path = Join-Path $dest $name
            if (Test-Path $path) { Remove-Item $path -Recurse -Force }
        }
        Write-Host "  Program files removed. Settings, Singleplayer saves (saves\) and logs remain in $dest."
    }
    Write-Host 'Done.'
    exit 0
}

Write-Host 'Installing BarSteak for Windows StarBreak...'
# A file missing from the unzipped package was most likely quarantined.
Test-PackageFiles @('BarSteakLaunch.exe', 'app\BarSteakLaunch.exe', 'app\barsteak_client.dll') $here
New-Item -ItemType Directory -Force -Path (Join-Path $dest 'plugins') | Out-Null
foreach ($name in 'BarSteakLaunch.exe', 'README.txt', 'VERSION') { Copy-Item (Join-Path $here $name) $dest -Force }
# The client version: versions\<serial>, whole, named by update\state (a new
# state: earlier automatic updates, rollbacks and downloads are reset).
$serial = (Get-Content (Join-Path $here 'SERIAL') -Raw).Trim()
if ($serial -notmatch '^[0-9]+$') { Write-Host 'This package is incomplete (SERIAL).' -ForegroundColor Red; exit 1 }
$versions = Join-Path $dest 'versions'
New-Item -ItemType Directory -Force -Path $versions, (Join-Path $dest 'update') | Out-Null
$staging = Join-Path $versions '.installing'
if (Test-Path $staging) { Remove-Item $staging -Recurse -Force }
Copy-Item (Join-Path $here 'app') $staging -Recurse -Force
Copy-Item (Join-Path $here 'manifest') (Join-Path $staging '.barsteak-manifest') -Force
$target = Join-Path $versions $serial
if (Test-Path $target) { Remove-Item $target -Recurse -Force }
Rename-Item $staging $serial
# Real-time protection can remove a file right after it is written.
Start-Sleep -Milliseconds 500
Test-PackageFiles @('BarSteakLaunch.exe') $dest
Test-PackageFiles @('BarSteakLaunch.exe', 'barsteak_client.dll') $target
$state = "# BarSteak client updates (research/docs/CLIENT_UPDATES.md). current = the version that runs.`ncurrent=$serial`nhighest=$serial`n"
[IO.File]::WriteAllText((Join-Path $dest 'update\state.new'), $state)
Move-Item (Join-Path $dest 'update\state.new') (Join-Path $dest 'update\state') -Force
Get-ChildItem $versions -Directory | Where-Object { $_.Name -ne $serial } | ForEach-Object { Remove-Item $_.FullName -Recurse -Force -ErrorAction SilentlyContinue }
foreach ($name in 'update\cache', 'update\pending-manifest', 'update\pending-manifest.sig', 'barsteak_client.dll', 'server', 'BarSteakLaunch.old.exe') {
    $path = Join-Path $dest $name
    if (Test-Path $path) { Remove-Item $path -Recurse -Force -ErrorAction SilentlyContinue }
}
Write-Host "  Version: $((Get-Content (Join-Path $here 'VERSION') -Raw).Trim()) (updates itself from the BarSteak server)"
if (Test-Path (Join-Path $target 'server\BarSteakServer.exe')) { Write-Host '  Singleplayer server: installed' }
else { Write-Host '  Singleplayer server: not in this package' -ForegroundColor Yellow }
Copy-Item (Join-Path $here 'plugins\barsteak.py') (Join-Path $dest 'plugins') -Force
$ini = Join-Path $dest 'barsteak.ini'
if (-not (Test-Path $ini)) { Copy-Item (Join-Path $here 'barsteak.ini') $ini }
# The server moved to a reserved address (2026-11-10). An ini that still names
# the old default follows it; any other address is the player's and stays.
$iniText = Get-Content $ini -Raw
if ($iniText -match '(?m)^multiplayer=150\.136\.45\.125:2048[ \t]*\r?$') {
    $iniText = [regex]::Replace($iniText, '(?m)^multiplayer=150\.136\.45\.125:2048', 'multiplayer=193.122.239.245:2048')
    Set-Content -Path $ini -Value $iniText -NoNewline -Encoding ASCII
    Write-Host '  MULTIPLAYER server address updated to 193.122.239.245:2048'
}
Write-Host "  Files: $dest"

$game = Find-Game
if ($game) {
    $hash = (Get-FileHash $game -Algorithm SHA256).Hash.ToLower()
    if ($hash -eq $pinned) { Write-Host "  StarBreak: $game (supported version)" }
    else { Write-Host "  StarBreak: $game is a version BarSteak does not know yet. It still starts, without the BarSteak buttons." -ForegroundColor Yellow }
    $text = Get-Content $ini -Raw
    $line = 'game=' + $game
    if ($text -notmatch [regex]::Escape($line)) {
        $text = [regex]::Replace($text, '(?m)^game=.*$', $line.Replace('$', '$$'))
        Set-Content -Path $ini -Value $text -NoNewline -Encoding ASCII
    }
} else {
    Write-Host '  StarBreak was not found in the Steam libraries. Set game= in barsteak.ini.' -ForegroundColor Yellow
}

Write-Host 'Steam:'
$code = Run-SteamSetup '--steam-setup'
if ($code -ne 0) {
    try { Set-Clipboard -Value $launchLine } catch {}
    Write-Host '  Set it by hand: Steam > Library > StarBreak > right-click > Properties > General > Launch Options, paste:' -ForegroundColor Yellow
    Write-Host "    $launchLine"
    Write-Host '  (copied to the clipboard)'
}

Write-Host 'SBPE:'
$roots = if ($NoSteam) { @() } else { @(Find-SbpeRoots) }
if ($roots.Count -eq 0) { Write-Host '  No SBPE folder found. To add BarSteak to SBPE, drag its folder onto INSTALL.cmd.' }
foreach ($root in $roots) {
    if (-not (Test-Path (Join-Path $root 'manager.py'))) { Write-Host "  Not an SBPE folder: $root" -ForegroundColor Yellow; continue }
    Copy-Item (Join-Path $here 'plugins\barsteak.py') (Join-Path $root 'plugins') -Force
    Write-Host "  Plugin added: $root (launch with its run.bat)"
}
Write-Host ''
Write-Host 'Done. Launch StarBreak from Steam (or SBPE): the title shows PLAY, SINGLEPLAYER and MULTIPLAYER.' -ForegroundColor Green
Write-Host "Logs: $dest\client.log and launcher.log"
