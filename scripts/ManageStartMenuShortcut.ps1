param(
    [switch]$Uninstall,
    [string]$ExePath = (Join-Path (Split-Path $PSScriptRoot -Parent) "build\DesktopSnow.exe")
)

$shortcutDir = Join-Path $env:APPDATA "Microsoft\Windows\Start Menu\Programs"
$shortcutPath = Join-Path $shortcutDir "DesktopSnow.lnk"

if ($Uninstall) {
    if (Test-Path $shortcutPath) {
        Remove-Item $shortcutPath -Force
        Write-Host "Removed Start Menu shortcut: $shortcutPath"
    } else {
        Write-Host "No shortcut found at: $shortcutPath"
    }
    exit 0
}

$resolvedExe = (Resolve-Path $ExePath -ErrorAction Stop).Path
$wsh = New-Object -ComObject WScript.Shell
$lnk = $wsh.CreateShortcut($shortcutPath)
$lnk.TargetPath = $resolvedExe
$lnk.WorkingDirectory = Split-Path $resolvedExe -Parent
$lnk.Description = "DesktopSnow - Interactive Desktop Snowfall & Snowman Simulator"
$lnk.IconLocation = "$resolvedExe,0"
$lnk.Save()

Write-Host "Installed Start Menu shortcut (searchable from Windows Search bar):"
Write-Host "  $shortcutPath -> $resolvedExe"
