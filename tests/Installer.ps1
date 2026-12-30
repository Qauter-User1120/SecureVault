[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Setup,[switch]$Wizard,[switch]$Custom)
if($Custom){$Wizard=$true}
$ErrorActionPreference='Stop'
$exe=(Resolve-Path -LiteralPath $Setup).Path
$repo=Split-Path $PSScriptRoot
$driver=Join-Path $repo 'out\windows\Release\sv_gui.exe'
if(!(Test-Path -LiteralPath $driver)){throw 'Build the tests first.'}
$key='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\SecureVault.Desktop.x64_is1'
if(Get-Item -Path ($key.Replace('SecureVault.Desktop','SecureVault.*Desktop')) -ErrorAction SilentlyContinue){
    throw 'Existing SecureVault installation. Test requires a clean profile.'
}
$shortcuts=@(foreach($loc in 'Programs','DesktopDirectory'){
    Join-Path ([Environment]::GetFolderPath($loc)) 'SecureVault 文件保险箱.lnk'
})
foreach ($path in (@($key)+$shortcuts)){
    if(Test-Path -LiteralPath $path){throw 'Existing installation or shortcut. Test requires a clean profile.'}
}
$stage=(New-Item -ItemType Directory -Path (Join-Path $env:TEMP ('sv-setup-'+[guid]::NewGuid().ToString('N')))).FullName
# 在普通临时目录模拟解压后的安装环境，逐个校验同一构建的文件。
foreach ($file in @($exe,$driver,(Join-Path (Split-Path $driver) 'libsodium.dll'))) {
    $target=Join-Path $stage (Split-Path -Leaf $file)
    Copy-Item -LiteralPath $file -Destination $target
    if((Get-FileHash -LiteralPath $file).Hash -ne (Get-FileHash -LiteralPath $target).Hash){throw 'Staging mismatch'}
}
$exe=Join-Path $stage (Split-Path -Leaf $exe)
$driver=Join-Path $stage 'sv_gui.exe'
$dest=Join-Path $stage 'program'
if($Custom){$dest=Join-Path $stage '自定义 位置\SecureVault 测试'}
$app=Join-Path $dest 'SecureVault.exe'
$uninstaller=Join-Path $dest 'unins000.exe'
function Invoke-SilentInstaller([string]$File,[string[]]$Options) {
    $argsLine=(@('/VERYSILENT','/SUPPRESSMSGBOXES','/NORESTART','/NOCLOSEAPPLICATIONS')+$Options) -join ' '
    $info=[Diagnostics.ProcessStartInfo]::new($File,$argsLine)
    $info.UseShellExecute=$false
    $info.WindowStyle='Hidden'
    $info.EnvironmentVariables['TEMP']=$stage
    $info.EnvironmentVariables['TMP']=$stage
    $process=[Diagnostics.Process]::Start($info)
    if(!$process.WaitForExit(60000)){throw 'Installer timeout'}
    if ($process.ExitCode -ne 0) {throw "Installer exit $($process.ExitCode)"}
}
Push-Location $stage
try {
    if ($Wizard) {
        . (Join-Path $PSScriptRoot 'Wizard.ps1')
        Invoke-WizardFlow $exe $dest
    } else {
        Invoke-SilentInstaller $exe @("/DIR=""$dest""",'/TASKS=starticon,desktopicon',"/LOG=""$stage\install.log""")
    }
    if($Custom -and (Get-ChildItem -LiteralPath $stage -Directory -Filter 'sv-*')){throw 'Temporary setup folder left behind'}
    if($Custom){
        if((Test-Path $key) -or !(Test-Path $uninstaller)){throw 'Expected local uninstaller without registration'}
    } elseif ((Get-ItemProperty -LiteralPath $key).InstallLocation.TrimEnd('\') -ne $dest){throw 'Unexpected install path'}
    foreach($file in Get-ChildItem (Join-Path $repo bin) -File) {
        $copy=Join-Path $dest $file.Name
        if((Get-FileHash -LiteralPath $file.FullName).Hash -ne (Get-FileHash -LiteralPath $copy).Hash){throw "Payload mismatch $copy"}
    }
    $shell=New-Object -ComObject WScript.Shell
    foreach($shortcut in $shortcuts) {
        if($Custom){
            if(Test-Path -LiteralPath $shortcut){throw 'Unexpected optional shortcut'}
            continue
        }
        if($shell.CreateShortcut($shortcut).TargetPath -ne $app){throw 'Unexpected shortcut'}
    }
    & $driver $app
    if($LASTEXITCODE){throw 'Installed GUI failed'}
} finally {
    Pop-Location
    if((Test-Path -LiteralPath $uninstaller) -and ($Custom -or ((Test-Path -LiteralPath $key) -and
        (Get-ItemProperty -LiteralPath $key).InstallLocation.TrimEnd('\') -eq $dest))){
        Invoke-SilentInstaller $uninstaller @("/LOG=""$stage\uninstall.log""")
    }
}
for($i=0;$i -lt 50 -and (Test-Path -LiteralPath $uninstaller);$i++){Start-Sleep -Milliseconds 100}
foreach($path in (@($key,$app,$uninstaller)+$shortcuts)){
    if(Test-Path -LiteralPath $path){throw "Uninstall left $path"}
}
Write-Output 'PASS: install, payload, shortcut selection, installed GUI, uninstall'
