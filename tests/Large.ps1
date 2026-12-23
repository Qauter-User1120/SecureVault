[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$App)
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path -LiteralPath $App).Path
$dir = New-Item -ItemType Directory -Path (Join-Path (Split-Path $exe) ("stream-" + [guid]::NewGuid().ToString('N')))
Push-Location $dir.FullName
try {
    $stream = [IO.File]::Open((Join-Path $dir.FullName 'big.bin'), 'CreateNew', 'Write')
    try {
        $buf = New-Object byte[] 65536
        $rng = [Random]::new(42)
        for ($i=0; $i -lt 1024; ++$i) {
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
    if ($files.Count -ne 1 -or $files[0].Length -ne (1104+67108865+17*1025)) { throw 'Object length mismatch' }
    Write-Output "PASS: 67108865 bytes, 1025 frames, SHA-256 $before"
} finally {
    $pass = $null
    Pop-Location
}
