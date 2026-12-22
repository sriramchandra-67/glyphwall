# Explicit opt-in only. Run on a Windows test account with no existing installation.
param(
    [Parameter(Mandatory)][string] $Installer,
    [switch] $AllowTemporaryInstall
)
$ErrorActionPreference = 'Stop'
if (-not $AllowTemporaryInstall) { throw 'Requires -AllowTemporaryInstall' }
$setup = (Resolve-Path -LiteralPath $Installer).Path
$dest = Join-Path $env:LOCALAPPDATA 'Programs\Glyphfall'
$entry = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\Glyphfall'
$shortcut = Join-Path ([Environment]::GetFolderPath('Programs')) 'Glyphfall.lnk'
$exitShortcut = Join-Path ([Environment]::GetFolderPath('Programs')) 'Exit Glyphfall.lnk'
$startup = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
$gui = Join-Path $dest 'glyphfall-gui.exe'
$uninstall = Join-Path $dest 'Uninstall.exe'
foreach ($item in @($dest, $entry, $shortcut, $exitShortcut)) {
    if (Test-Path -LiteralPath $item) { throw "Existing Glyphfall item at $item" }
}
if (Get-ItemProperty -LiteralPath $startup -Name Glyphfall -ErrorAction SilentlyContinue) {
    throw 'Existing startup entry'
}
if (Get-Process -Name glyphfall,glyphfall-gui -ErrorAction SilentlyContinue) { throw 'Glyphfall is in use' }
$testDir = Join-Path $PSScriptRoot ("..\build-logs\install-" + [guid]::NewGuid())
$env:GF_TEST_HOME = (New-Item -ItemType Directory -Path $testDir).FullName
$env:Path = "$env:SystemRoot\System32;$env:SystemRoot"
$env:GLYPHFALL_ROOT = $null
$env:QT_PLUGIN_PATH = $null
$env:QML_IMPORT_PATH = $null
$env:QT_QPA_PLATFORM = $null
$sample = Join-Path $env:GF_TEST_HOME 'config.json'
Set-Content -Encoding ascii -LiteralPath $sample -Value '{"fps":41}'
$hash = (Get-FileHash $sample).Hash
function Invoke-GlyphfallSetup([string] $file) {
    $proc = Start-Process -WindowStyle Hidden -FilePath $file -ArgumentList '/S' -PassThru -Wait
    if ($proc.ExitCode -ne 0) { throw "Setup exited with $($proc.ExitCode)" }
}
function Test-GlyphfallRegistration {
    $registration = Get-ItemProperty -LiteralPath $entry
    if ($registration.InstallLocation -ne $dest -or !(Test-Path -LiteralPath $shortcut)) {
        throw 'Incomplete registration'
    }
    $link = (New-Object -ComObject WScript.Shell).CreateShortcut($exitShortcut)
    if ($link.TargetPath -ne $gui -or $link.Arguments -ne '--shutdown') {
        throw 'Missing or invalid Exit Glyphfall shortcut'
    }
    if ((Get-FileHash $sample).Hash -ne $hash) { throw 'User settings changed' }
    Write-Output "Registered $($registration.DisplayVersion), settings intact"
}
try {
    Invoke-GlyphfallSetup $setup
    Test-GlyphfallRegistration
    $picker = Start-Process -FilePath $gui -WorkingDirectory $env:GF_TEST_HOME -PassThru
    if (!$picker.WaitForInputIdle(15000)) { throw 'Picker startup timed out' }
    Start-Sleep -Seconds 3
    $picker.Refresh()
    if ($picker.HasExited -or !$picker.MainWindowHandle) { throw 'Picker unavailable' }
    Write-Output 'Installed picker opened without developer PATH'
    Invoke-GlyphfallSetup $setup
    if (!$picker.WaitForExit(8000)) { throw 'Picker did not exit on upgrade' }
    Test-GlyphfallRegistration
    Write-Output 'Same-version upgrade passed'
} finally {
    if (Test-Path -LiteralPath $uninstall) {
        Invoke-GlyphfallSetup $uninstall
        for ($i=0; $i -lt 40 -and (Test-Path -LiteralPath $dest); $i++) {
            Start-Sleep -Milliseconds 250
        }
    }
    foreach ($item in @($dest, $entry, $shortcut, $exitShortcut)) {
        if (Test-Path -LiteralPath $item) { throw "Residual item at $item" }
    }
    if (Get-ItemProperty -LiteralPath $startup -Name Glyphfall -ErrorAction SilentlyContinue) {
        throw 'Unexpected startup entry'
    }
    if ((Get-FileHash $sample).Hash -ne $hash) { throw 'Settings lost on uninstall' }
    Write-Output 'Uninstall verified, registration and shortcut removed, test settings retained'
}
