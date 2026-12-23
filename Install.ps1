# Current-user install. No elevation, ACL changes, or vault migration.
[CmdletBinding()]
param()
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$release = Join-Path $PSScriptRoot 'out\windows\Release'
$programs = Join-Path ([Environment]::GetFolderPath('LocalApplicationData')) 'Programs'
$root = Join-Path $programs 'SecureVault'
$desktop = [Environment]::GetFolderPath('DesktopDirectory')
$shortcut = Join-Path $desktop 'SecureVault.lnk'
$files = [ordered]@{
    'SecureVault.exe' = Join-Path $release 'SecureVault.exe'
    'libsodium.dll' = Join-Path $release 'libsodium.dll'
    'libsodium-LICENSE.txt' = Join-Path $PSScriptRoot 'out\windows\vcpkg_installed\x64-windows\share\libsodium\copyright'
}
$hashes = @{}
foreach ($name in $files.Keys) {
    $hashes[$name] = (Get-FileHash -LiteralPath $files[$name] -Algorithm SHA256).Hash
}
# Each release has its own folder, so a running application is never overwritten.
$version = $hashes['SecureVault.exe'].Substring(0,12) + '-' + $hashes['libsodium.dll'].Substring(0,8)
$dest = Join-Path $root $version
$exe = Join-Path $dest 'SecureVault.exe'
$shell = New-Object -ComObject WScript.Shell
$link = $shell.CreateShortcut($shortcut)
if (Test-Path -LiteralPath $shortcut) {
    if (!(Split-Path -Parent (Split-Path -Parent $link.TargetPath)).Equals($root,[StringComparison]::OrdinalIgnoreCase) -or
        (Split-Path -Leaf $link.TargetPath) -ne 'SecureVault.exe') {
        throw "An unrelated shortcut already exists: $shortcut"
    }
}
foreach ($dir in $root,$dest) {
    if (!(Test-Path -LiteralPath $dir)) {New-Item -ItemType Directory -Path $dir | Out-Null}
    $info = Get-Item -LiteralPath $dir
    if (!$info.PSIsContainer -or ($info.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected installation path: $dir"
    }
}
foreach ($name in $files.Keys) {
    $target = Join-Path $dest $name
    if (!(Test-Path -LiteralPath $target)) {
        [IO.File]::Copy($files[$name],$target,$false)
    }
    if ((Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash -ne $hashes[$name]) {
        throw "Unexpected installed file: $target"
    }
}
$link.TargetPath = $exe
$link.WorkingDirectory = $dest
$link.IconLocation = "$exe,0"
$link.Arguments = ''
$link.Description = 'SecureVault'
$link.Save()
Write-Output "Installed: $exe"
Write-Output "Shortcut: $shortcut"
