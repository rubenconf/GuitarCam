# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# Checks the Windows installer from end to end, silently, in a temporary folder:
#   powershell -NoProfile -ExecutionPolicy Bypass -File tools/check-installer.ps1 <setup.exe> <the ZIP of the same version>
# It installs, compares every installed file with the ZIP (same files, same bytes, licences included), installs again over
# it (an update), checks that an open GuitarCam stops it, and uninstalls. The installer is for the user who runs it: its
# Start menu and desktop shortcuts and its entry in Settings > Apps are created and removed too, so install the real copy
# after this check, not before. The user's settings and takes are never touched by the installer.

param(
    [Parameter(Mandatory)] [string] $Setup,
    [Parameter(Mandatory)] [string] $Zip
)

$ErrorActionPreference = 'Stop'
$failures = [System.Collections.Generic.List[string]]::new()
function Assert-True([bool] $condition, [string] $what) {
    if ($condition) { Write-Output "ok    $what" } else { Write-Output "FAIL  $what"; $failures.Add($what) }
}

$work = Join-Path ([System.IO.Path]::GetTempPath()) ("gc-installer-" + [guid]::NewGuid())
$target = Join-Path $work 'GuitarCam'
$expected = Join-Path $work 'zip'
$uninstallKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\GuitarCam'
$startMenu = Join-Path ([Environment]::GetFolderPath('Programs')) 'GuitarCam.lnk'
$desktop = Join-Path ([Environment]::GetFolderPath('Desktop')) 'GuitarCam.lnk'

function Invoke-Setup {
    (Start-Process -FilePath $Setup -ArgumentList '/S', "/D=$target" -Wait -PassThru).ExitCode
}
function Get-Files([string] $root) {
    Get-ChildItem -LiteralPath $root -Recurse -File | ForEach-Object {
        [pscustomobject]@{ Path = $_.FullName.Substring($root.Length + 1); Hash = (Get-FileHash -LiteralPath $_.FullName).Hash }
    } | Sort-Object Path
}

try {
    New-Item -ItemType Directory -Path $work | Out-Null
    Expand-Archive -LiteralPath $Zip -DestinationPath $expected
    $expectedRoot = (Get-ChildItem -LiteralPath $expected -Directory | Select-Object -First 1).FullName

    Assert-True ((Invoke-Setup) -eq 0) 'the installer ends without error'
    $installed = Get-Files $target
    $fromZip = Get-Files $expectedRoot
    $extra = @('Uninstall.exe', 'licenses\NSIS-LICENSE.txt')
    $installedApp = $installed | Where-Object { $extra -notcontains $_.Path }
    $difference = Compare-Object $fromZip $installedApp -Property Path, Hash
    Assert-True ($null -eq $difference) "the same $($fromZip.Count) files as the ZIP, byte for byte"
    if ($difference) { $difference | Format-Table | Out-String | Write-Output }
    foreach ($file in $extra) { Assert-True (Test-Path -LiteralPath (Join-Path $target $file)) "it adds $file" }
    foreach ($licence in 'GuitarCam-LICENSE.txt', 'GuitarCam-NOTICE.txt', 'THIRD_PARTY_NOTICES.txt',
        'FFmpeg-libraries-LICENSE.txt', 'ffmpeg-exe-LICENSE.txt', 'FFmpeg-source.zip',
        'MinGW-w64-runtime\COPYING.MinGW-w64-runtime.txt') {
        Assert-True (Test-Path -LiteralPath (Join-Path $target "licenses\$licence")) "licence: $licence"
    }
    Assert-True (Test-Path -LiteralPath $startMenu) 'Start menu shortcut'
    Assert-True (Test-Path -LiteralPath $desktop) 'desktop shortcut'
    $entry = Get-ItemProperty -LiteralPath $uninstallKey -ErrorAction SilentlyContinue
    Assert-True ($null -ne $entry -and $entry.InstallLocation -eq $target) 'listed in Settings > Apps'
    $version = (Get-Item -LiteralPath $Setup).BaseName -replace '^GuitarCam-([0-9.]+)-.*$', '$1'
    Assert-True ($null -ne $entry -and $entry.DisplayVersion -eq $version) "with version $version"

    $mine = Join-Path $target 'my notes.txt' # something of the user's in the folder
    Set-Content -LiteralPath $mine -Value 'keep'
    Assert-True ((Invoke-Setup) -eq 0) 'an update over it ends without error'
    $again = Get-Files $target | Where-Object { $_.Path -ne 'my notes.txt' }
    Assert-True ($null -eq (Compare-Object $installed $again -Property Path, Hash)) 'after the update, the same files'

    $open = [System.IO.File]::Open((Join-Path $target 'GuitarCam.exe'), 'Open', 'Read', 'Read') # as while it runs
    try {
        Assert-True ((Invoke-Setup) -eq 2) 'while GuitarCam is open, it stops (exit code 2)'
        $still = Get-Files $target | Where-Object { $_.Path -ne 'my notes.txt' }
        Assert-True ($null -eq (Compare-Object $installed $still -Property Path, Hash)) '...and changes nothing'
    } finally {
        $open.Dispose()
    }

    $uninstall = Start-Process -FilePath (Join-Path $target 'Uninstall.exe') -ArgumentList '/S' -Wait -PassThru
    Start-Sleep -Seconds 2 # the uninstaller finishes from a copy of itself
    Assert-True ($uninstall.ExitCode -eq 0) 'the uninstaller ends without error'
    $left = @(Get-ChildItem -LiteralPath $target -Recurse -File -ErrorAction SilentlyContinue | ForEach-Object { $_.Name })
    Assert-True ($left.Count -eq 1 -and $left[0] -eq 'my notes.txt') "it removes its files and only them (left: $($left -join ', '))"
    Assert-True (-not (Test-Path -LiteralPath $startMenu)) 'Start menu shortcut removed'
    Assert-True (-not (Test-Path -LiteralPath $desktop)) 'desktop shortcut removed'
    Assert-True (-not (Test-Path -LiteralPath $uninstallKey)) 'no longer listed in Settings > Apps'
} finally {
    Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}

if ($failures.Count -gt 0) {
    Write-Output "check-installer: $($failures.Count) failed"
    exit 1
}
Write-Output 'check-installer: OK'
