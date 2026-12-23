[CmdletBinding()]
param([Parameter(Mandatory=$true)][string]$Runner)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$exe = (Resolve-Path -LiteralPath $Runner).Path
$fixtures = Join-Path $PSScriptRoot '..\demo'
$runRoot = Join-Path (Split-Path -Parent $exe) ('demo-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $runRoot -ErrorAction Stop | Out-Null
$secret = [guid]::NewGuid().ToString('N') # 仅本次测试使用，不传给正式菜单
Push-Location -LiteralPath $runRoot
try {
    New-Item -ItemType File -Path '.sv-test-workspace' | Out-Null
    New-Item -ItemType Directory -Path 'input','export' | Out-Null
    foreach ($name in 'note.txt','photo.png') {
        Copy-Item -LiteralPath (Join-Path $fixtures $name) -Destination 'input'
    }
    foreach ($phase in 'seed','wrong','restore','damage','extra','reopen') {
        $secret | & $exe $phase
        if ($LASTEXITCODE -ne 0) { throw "Scenario failed: $phase" }
        if ($phase -eq 'restore') {
            foreach ($name in 'note.txt','photo.png') {
                $src = (Get-FileHash -LiteralPath (Join-Path $fixtures $name) -Algorithm SHA256).Hash
                $dst = (Get-FileHash -LiteralPath (Join-Path 'export' $name) -Algorithm SHA256).Hash
                if ($src -ne $dst) { throw "Hash mismatch: $name" }
                Write-Output "$name SHA-256 original=$src exported=$dst"
            }
        }
    }
    foreach ($name in 'note.txt','photo.png') {
        $a = (Get-FileHash -LiteralPath (Join-Path $fixtures $name) -Algorithm SHA256).Hash
        $b = (Get-FileHash -LiteralPath (Join-Path 'input' $name) -Algorithm SHA256).Hash
        if ($a -ne $b) { throw "Input modified: $name" }
    }
    Write-Output "PASS: all six processes. Synthetic artifacts: $runRoot"
} finally {
    $secret = $null
    Pop-Location
}
