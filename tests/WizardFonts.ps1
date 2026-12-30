# 以不同字号编译独立的向导压力测试版本，不替换正式安装包，也不更改系统设置。
[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Compiler,[int[]]$Points=@(11,14,18))
$ErrorActionPreference='Stop'
$compilerPath=(Resolve-Path -LiteralPath $Compiler).Path
$project=Split-Path $PSScriptRoot
$script=Get-Content -LiteralPath (Join-Path $project Setup.iss) -Raw -Encoding UTF8
foreach($pt in $Points) {
    $title=[int][math]::Round(14*$pt/9)
    $dir=New-Item -ItemType Directory -Path (Join-Path $project ('out\fonts-'+$pt+'-'+[guid]::NewGuid().ToString('N')))
    $path=Join-Path $dir.FullName 'Wizard.iss'
    $src=$script.Replace('[Setup]',"[Setup]$([Environment]::NewLine)SourceDir=$project")
    $src+=[Environment]::NewLine+"[LangOptions]"+[Environment]::NewLine+"DialogFontSize=$pt"+[Environment]::NewLine+"WelcomeFontSize=$title"+[Environment]::NewLine
    Set-Content -LiteralPath $path -Value $src -Encoding utf8BOM
    & $compilerPath /Q "/O$($dir.FullName)" /FWizardTrial $path
    if($LASTEXITCODE){throw 'Compiler failed'}
    Write-Output "Testing $pt pt"
    & (Join-Path $PSScriptRoot 'Installer.ps1') -Setup (Join-Path $dir.FullName 'WizardTrial.exe') -Wizard
}
