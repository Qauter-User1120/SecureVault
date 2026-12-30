[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$App,[switch]$Over4GiB)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path -LiteralPath $App).Path
$dir = New-Item -ItemType Directory -Path (Join-Path (Split-Path $exe) ("stream-" + [guid]::NewGuid().ToString('N')))
Push-Location $dir.FullName
try {
    $blocks=if($Over4GiB){65536}else{1024}
    $bytes=65536L*$blocks+1
    if ($Over4GiB -and $dir.PSDrive.Free -lt 16GB) {throw 'Need 16 GiB of free space'}
    $stream = [IO.File]::Open((Join-Path $dir.FullName 'big.bin'), 'CreateNew', 'Write')
    try {
        $buf = New-Object byte[] 65536
        $rng = [Random]::new(42)
        for ($i=0; $i -lt $blocks; ++$i) {
            $rng.NextBytes($buf)
            $stream.Write($buf,0,$buf.Length)
        }
        $stream.WriteByte(255)
    } finally { $stream.Dispose() }
    $before = (Get-FileHash big.bin).Hash
    $pass = [guid]::NewGuid().ToString('N')
    $result = @('1','box',$pass,$pass,'2','  "big.bin"  ','5','2','box',$pass,'3','1','"back.bin"','0') | & $exe
    if ($LASTEXITCODE -ne 0 -or ($result -join '').Contains($pass)) { throw 'Menu failed' }
    if ((Get-FileHash big.bin).Hash -ne $before -or (Get-FileHash back.bin).Hash -ne $before) { throw 'Stream mismatch' }
    $files = @(Get-ChildItem box/objects -File)
    if ($files.Count -ne 1 -or $files[0].Length -ne (1104+$bytes+17*($blocks+1))) { throw 'Object length mismatch' }
    $summary="PASS: $bytes bytes, $($blocks+1) frames, SHA-256 $before"
    if ($Over4GiB) {
        # 仅清理本轮新目录中已完成校验的三个大型样本
        foreach ($path in @('big.bin','back.bin',$files[0].FullName)) {
            $full=(Resolve-Path -LiteralPath $path).Path
            if(!$full.StartsWith($dir.FullName+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Unexpected path'}
            Remove-Item -LiteralPath $full
        }
    }
} finally {
    $pass = $null
    Pop-Location
}
Write-Output $summary
