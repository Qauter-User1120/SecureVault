[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Compiler)
$ErrorActionPreference='Stop'
$compilerPath=(Resolve-Path -LiteralPath $Compiler).Path
Push-Location $PSScriptRoot
try {
    $stage=New-Item -ItemType Directory -Force -Path out/custom-setup
    & $compilerPath /Q /DCustomPath "/O$($stage.FullName)" /FInner Setup.iss
    if($LASTEXITCODE){throw 'Inno Setup failed'}
    $csc=Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
    & $csc /nologo /target:winexe /platform:x64 /codepage:65001 /optimize+ /win32icon:src/vault.ico /resource:out/custom-setup/Inner.exe,Setup.exe /out:../SecureVault-Custom-Setup-2.1.1-x64.exe src\CustomSetup.cs
    if($LASTEXITCODE){throw 'Custom setup failed'}
} finally { Pop-Location }
