# 在独立目录逐页验证真实安装程序，前置检查与清理由 Installer.ps1 负责。
function Invoke-WizardFlow([string]$installer,[string]$folder) {
    Add-Type -AssemblyName System.Drawing
    Add-Type -Path (Join-Path $PSScriptRoot 'WizardUI.cs')
    $tag='svwiz'+[guid]::NewGuid().ToString('N').Substring(0,8)
    $shots=(New-Item -ItemType Directory -Path (Join-Path $repo "out\$tag")).FullName
    $setupFile=Join-Path $stage "$tag.exe"
    Copy-Item -LiteralPath $installer -Destination $setupFile
    function Save-Page([string]$name) {
        $r=New-Object WizardUI+Box
        [void][WizardUI]::GetWindowRect($root,[ref]$r)
        $bmp=[Drawing.Bitmap]::new(($r.Right-$r.Left),($r.Bottom-$r.Top))
        $g=[Drawing.Graphics]::FromImage($bmp)
        $dc=$g.GetHdc()
        try {$ok=[WizardUI]::PrintWindow($root,$dc,2)}
        finally {$g.ReleaseHdc($dc);$g.Dispose()}
        try {
            if(!$ok){throw "PrintWindow failed: $name"}
            $painted=$false
            $base=$bmp.GetPixel(0,0)
            for($y=12;$y -lt $bmp.Height -and !$painted;$y+=20){
                for($x=12;$x -lt $bmp.Width;$x+=20){
                    if($bmp.GetPixel($x,$y) -ne $base){$painted=$true;break}
                }
            }
            if(!$painted){throw "Blank wizard capture: $name"}
            $bmp.Save((Join-Path $shots "$name.png"),[Drawing.Imaging.ImageFormat]::Png)
            [pscustomobject]@{Page=$name; Width=$bmp.Width; Height=$bmp.Height; DPI=[WizardUI]::GetDpiForWindow($root)} |
                Export-Csv (Join-Path $shots dimensions.csv) -Append
        } finally {$bmp.Dispose()}
    }
    function Read-Page {
        foreach ($w in [WizardUI]::Children($root)){
            [pscustomobject]@{H=$w;Class=[WizardUI]::Class($w);Text=[WizardUI]::Text($w);Enabled=[WizardUI]::IsWindowEnabled($w)}
        }
    }
    function Invoke-WizardButton([string]$caption) {
        $button=@(Read-Page | Where-Object {$_.Class -like '*Button*' -and $_.Enabled -and $_.Text.StartsWith($caption)})
        if($button.Count -ne 1){throw "Button not unique: $caption"}
        if(![WizardUI]::PostMessage($button[0].H,245,0,0)){throw 'Click failed'}
    }
    function Confirm-Page([string]$name,[string]$needle) {
        for($i=0;$i -lt 36;$i++){
            $rows=@(Read-Page)
            if(($rows.Text -join ' ').Contains($needle)){break}
            Start-Sleep -Milliseconds 100
        }
        Start-Sleep -Milliseconds 220
        Save-Page $name
        $rows=@(Read-Page)
        $window=New-Object WizardUI+Box
        [void][WizardUI]::GetWindowRect($root,[ref]$window)
        foreach($row in $rows){
            if($row.Class -notmatch 'Button|StaticText|Edit|Memo|CheckListBox'){continue}
            $box=New-Object WizardUI+Box
            if(![WizardUI]::GetWindowRect($row.H,[ref]$box) -or
               $box.Left -lt $window.Left -or $box.Top -lt $window.Top -or
               $box.Right -gt $window.Right -or $box.Bottom -gt $window.Bottom){
                throw "Control outside wizard on $name ($($row.Class))"
            }
        }
        $rows | Format-Table -Wrap | Out-String -Width 200 | Set-Content (Join-Path $shots "$name.txt")
        if(!($rows.Text -join ' ').Contains($needle)){throw "Unexpected page $name"}
        Write-Output "PASS $name"
    }
    $previous=[WizardUI]::SetThreadDpiAwarenessContext(-4)
    $root=[IntPtr]::Zero
    Write-Output $shots
    try{
        if($Custom){
            $bad=Join-Path $stage 'blocked.tmp'
            [IO.File]::WriteAllText($bad,'Not a directory')
            $setupProc=Start-Process -FilePath $setupFile -Environment @{TEMP=$bad;TMP=$bad} -WindowStyle Hidden -PassThru
            for($i=0;$i -lt 50;$i++){
                Start-Sleep -Milliseconds 150
                $setupProc.Refresh()
                $root=[WizardUI]::CustomForm($setupProc.Id)
                if($root -ne [IntPtr]::Zero){break}
            }
            if($root -eq [IntPtr]::Zero){throw 'Missing custom path dialog'}
            Save-Page '00-custom'
            $edit=@(Read-Page | Where-Object Class -like '*EDIT*')
            if($edit.Count -ne 1){throw 'Path input missing'}
            [void][WizardUI]::SendMessage($edit[0].H,12,[IntPtr]::Zero,'relative')
            Invoke-WizardButton '继续安装'
            Start-Sleep -Milliseconds 350
            if(!((Read-Page).Text -join ' ').Contains('请输入本地完整路径')){throw 'Relative path was not rejected'}
            $box=New-Item -ItemType Directory -Path (Join-Path $stage 'synthetic-vault')
            [IO.File]::WriteAllText((Join-Path $box.FullName 'vault.meta'),'test')
            [void][WizardUI]::SendMessage($edit[0].H,12,[IntPtr]::Zero,(Join-Path $box.FullName 'nested'))
            Invoke-WizardButton '继续安装'
            Start-Sleep -Milliseconds 350
            if(!((Read-Page).Text -join ' ').Contains('不能安装到保险箱')){throw 'Nested vault path was not rejected'}
            Write-Output 'PASS nested vault rejected'
            [void][WizardUI]::SendMessage($edit[0].H,12,[IntPtr]::Zero,$folder)
            Invoke-WizardButton '继续安装'
            $root=[IntPtr]::Zero
            Write-Output 'PASS custom path, invalid path and unavailable TEMP/TMP'
        } else {
        $setupProc=Start-Process -FilePath $setupFile -ArgumentList @("/DIR=""$folder""",'/TASKS=starticon,desktopicon','/NORESTART','/NOCLOSEAPPLICATIONS',"/LOG=""$stage\setup.log""") -WindowStyle Hidden -PassThru
        }
        for($i=0;$i -lt 50 -and $root -eq [IntPtr]::Zero;$i++){
            Start-Sleep -Milliseconds 200
            foreach($p in @(Get-Process -Name "$tag.tmp" -ErrorAction SilentlyContinue)){
                $root=[WizardUI]::Find($p.Id,'TWizardForm')
                if($root -ne [IntPtr]::Zero){break}
            }
        }
        if($root -eq [IntPtr]::Zero){throw "Wizard window missing $tag"}
        Write-Output "DPI: $([WizardUI]::GetDpiForWindow($root))"
        Confirm-Page '01-welcome' '将文件保存在本地保险箱'
        Invoke-WizardButton '下一步'
        Confirm-Page '02-folder' $folder
        Invoke-WizardButton '下一步'
        Confirm-Page '03-tasks' '选择打开 SecureVault'
        Invoke-WizardButton '上一步'
        Confirm-Page '02-back' $folder
        Invoke-WizardButton '下一步'
        Confirm-Page '03-again' '选择打开 SecureVault'
        Invoke-WizardButton '下一步'
        Confirm-Page '04-ready' '准备安装'
        if(!((Read-Page).Text -join ' ').Contains($folder)){throw 'Destination mismatch'}
        Invoke-WizardButton '安装'
        $progress=$false
        for($i=0;$i -lt 300;$i++){
            $controls=[WizardUI]::Children($root)
            if(!$progress -and ($controls | Where-Object {[WizardUI]::Class($_) -like '*ProgressBar*'})) {
                Save-Page '05-progress'
                $progress=$true
            }
            if($Custom){
                if($progress -and !($controls | Where-Object {[WizardUI]::Class($_) -like '*ProgressBar*'})){break}
            } elseif(Test-Path -LiteralPath $key){break}
            Start-Sleep -Milliseconds 15
        }
        Confirm-Page '06-finish' 'SecureVault 已安装'
        Invoke-WizardButton '完成'
        if(!$setupProc.WaitForExit(15000) -or $setupProc.ExitCode){throw 'Setup failure'}
        Start-Sleep -Seconds 2
        $launched=@(Get-Process -Name SecureVault -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq (Join-Path $folder 'SecureVault.exe')})
        if(!$launched.Count){throw 'Finish page launch missing'}
        foreach($p in $launched){if(!$p.CloseMainWindow() -or !$p.WaitForExit(8000)){throw 'App close failed'}}
        if(!$progress){throw 'Progress page not captured'}
        Write-Output 'PASS progress and finished-page launch'
    } finally {
        [void][WizardUI]::SetThreadDpiAwarenessContext($previous)
        if($setupProc -and !$setupProc.HasExited -and $root -ne [IntPtr]::Zero){
            [void][WizardUI]::PostMessage($root,16,0,0)
            Start-Sleep -Milliseconds 500
            if(!$setupProc.HasExited -and !(Test-Path $key)){
                foreach($p in @(Get-Process -Name "$tag.tmp" -ErrorAction SilentlyContinue)){
                    $popup=[WizardUI]::Find($p.Id,'#32770')
                    if($popup -ne [IntPtr]::Zero){[void][WizardUI]::PostMessage($popup,273,6,0)}
                }
            }
        }
    }
}
