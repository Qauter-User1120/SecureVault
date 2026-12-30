# PowerShell 7。只报告文件名，避免把疑似凭据打印到终端。
[CmdletBinding()]
param()
$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
    $expected=@{}
    foreach($row in Get-Content -LiteralPath docs/bin-sha256.txt -Encoding utf8){
        if($row -notmatch '^([A-F0-9]{64})  (bin/[^/\\]+)$'){throw 'Invalid checksum record'}
        $file=$Matches[2]
        if($expected.ContainsKey($file)){throw "Duplicate: $file"}
        $expected[$file]=$Matches[1]
        if((Get-FileHash -LiteralPath $file).Hash -ne $expected[$file]){throw "Checksum mismatch: $file"}
    }
    $actual=@(Get-ChildItem -LiteralPath bin -Force | ForEach-Object {'bin/'+$_.Name})
    if($expected.Count -ne 7 -or (Compare-Object @($expected.Keys) $actual)){throw 'Unexpected bin content'}
    if(Test-Path .git){
        $files=@(git -c core.quotepath=false ls-files --cached --others --exclude-standard)
        if($LASTEXITCODE){throw 'Cannot enumerate repository'}
    }else{
        $files=@(Get-ChildItem -Force -Recurse -File | ForEach-Object {
            [IO.Path]::GetRelativePath($pwd.Path,$_.FullName).Replace('\','/')
        })
    }
    $bad=@()
    foreach($file in $files){
        if($file -match '(^|/)(vault\.meta|\.env(?!\.example$).*|credentials\.json|id_rsa|id_ed25519)$|\.(svf|key|pem|p12|pfx|ppk|kdbx|dmp|log)$' -or
           ($file -match '\.(exe|dll)$' -and !$expected.ContainsKey($file))){
            $bad+=$file
            continue
        }
        if($file -match '\.(png|ico)$'){continue}
        $data=[IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $file).Path)
        $text=[Text.Encoding]::UTF8.GetString($data)
        if($file -match '\.(exe|dll)$'){$text+=" "+[Text.Encoding]::Unicode.GetString($data)}
        if($text -match '-----BEGIN (?:[A-Z0-9]+ )*PRIVATE KEY-----|gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,}|AKIA[A-Z0-9]{16}|https?://[^/\s:@]+:[^/\s@]+@|[A-Z]:[\\/]Users[\\/][^\\/]+[\\/]'){
            $bad+=$file
        }
    }
    if($bad.Count){throw ('Review before publishing: '+($bad -join ', '))}
    Write-Output "PASS: $($expected.Count) checksums, $($files.Count) project files checked"
} finally { Pop-Location }
