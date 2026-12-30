[CmdletBinding()]
param([switch]$ContractOnly)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$oldPath = $env:Path
$oldTemp = $env:TEMP
$oldTmp = $env:TMP
$oldRoot = $env:VCPKG_ROOT
$oldDownloads = $env:VCPKG_DOWNLOADS
Push-Location -LiteralPath $PSScriptRoot
try {
    $preset = if ($ContractOnly) { 'contract' } else { 'windows' }
    $vswhere = Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    $installations = @()
    if (Test-Path -LiteralPath $vswhere) {
        $installations = @(& $vswhere -products '*' -version '[17.0,18.0)' -property installationPath)
    }
    $options = @()
    foreach ($vs in ($installations | Sort-Object { $_ -like "*BuildTools" })) {
        if (!$options -and (Test-Path "$vs\VC\Tools\MSVC")) {
            $options += "-DCMAKE_GENERATOR_INSTANCE=$vs"
            $env:Path = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;$env:Path"
        }
        $cmakeDir = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
        if (!(Get-Command cmake.exe -ErrorAction SilentlyContinue) -and
            (Test-Path -LiteralPath (Join-Path $cmakeDir 'cmake.exe'))) {
            $env:Path = "$cmakeDir;$env:Path"
        }
        if (!$env:VCPKG_ROOT -and (Test-Path -LiteralPath (Join-Path $vs 'VC\vcpkg\scripts\buildsystems\vcpkg.cmake'))) {
            $env:VCPKG_ROOT = Join-Path $vs 'VC\vcpkg'
        }
    }
    if (!(Get-Command cmake.exe -ErrorAction SilentlyContinue)) {
        throw 'Install CMake 3.21+ or Visual Studio 2022 C++ CMake tools.'
    }
    if (!$ContractOnly) {
        foreach ($name in 'main','console','vault','crypto','storage','codec') {
            if (!(Test-Path -LiteralPath "src\$name.cpp" -PathType Leaf)) {
                throw "Missing src/$name.cpp. Check project files."
            }
        }
        if (!$env:VCPKG_ROOT -or !(Test-Path -LiteralPath (Join-Path $env:VCPKG_ROOT 'scripts\buildsystems\vcpkg.cmake'))) {
            throw 'Set VCPKG_ROOT to the directory containing scripts/buildsystems/vcpkg.cmake.'
        }
    }
    # Use a short build path for vcpkg ports, retaining installed packages under out/.
    if (!$ContractOnly) {
        # 与其他项目缓存的工具版本隔离；保留调用者显式指定的下载目录。
        if (!$oldDownloads -and $env:LOCALAPPDATA) {
            $env:VCPKG_DOWNLOADS = (New-Item -ItemType Directory -Force -Path (
                Join-Path $env:LOCALAPPDATA 'SecureVaultBuild\downloads')).FullName
        }
        $scratch = Join-Path $oldTemp ("sv-" + [guid]::NewGuid().ToString("N").Substring(0,10))
        $options += "-DVCPKG_MANIFEST_INSTALL=ON"
        $options += "-DVCPKG_INSTALL_OPTIONS=--x-buildtrees-root=$scratch/b;--x-packages-root=$scratch/p"
    }
    # vcpkg 的编译器探测也使用 TEMP，避免带中文的工程路径引发 MSVC D8050。
    $tempPath = if ($ContractOnly) { "out/tmp" } else { Join-Path $scratch 'tmp' }
    $env:TEMP = (New-Item -ItemType Directory -Force -Path $tempPath).FullName
    $env:TMP = $env:TEMP
    # Some 3.31 builds crash while re-reading the cache on non-ASCII paths.
    $version = (& cmake.exe --version)[0].Split(" ")[2].Split("-")[0]
    if ([version]$version -ge [version]"3.24") { $options += "--fresh" }
    & cmake.exe --preset $preset @options
    if ($LASTEXITCODE -ne 0) { throw 'Configure failed.' }
    & cmake.exe --build --preset $preset -- /m:1 /nr:false
    if ($LASTEXITCODE -ne 0) { throw 'Build failed.' }
    # 测试样本限定在工程目录，避免临时构建目录的权限影响测试程序。
    $env:TEMP = (New-Item -ItemType Directory -Force -Path "out/tmp").FullName
    $env:TMP = $env:TEMP
    & ctest.exe --preset $preset --output-on-failure -V
    if ($LASTEXITCODE -ne 0) { throw 'CTest failed.' }
    if ($ContractOnly) {
        Write-Output 'Layout checked. No vault implementation or crypto was tested.'
    } else {
        $app = Join-Path $PSScriptRoot 'out\windows\Release\SecureVault.exe'
        if (!(Test-Path -LiteralPath $app -PathType Leaf)) { throw 'Application binary missing.' }
        Write-Output "Application: $app"
    }
} finally {
    Pop-Location
    $env:TEMP = $oldTemp
    $env:TMP = $oldTmp
    $env:Path = $oldPath
    $env:VCPKG_ROOT = $oldRoot
    $env:VCPKG_DOWNLOADS = $oldDownloads
}
