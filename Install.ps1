#requires -Version 7.0
# Local upgrade and rollback for this 2.2.0 installation.
[CmdletBinding()]
param([switch]$Rollback)
$ErrorActionPreference = 'Stop'

function Assert-DarnerClosed {
    if (Get-Process | Where-Object { $_.ProcessName -match '^(darner|game_scarlett|gta6|gtavi|gta_vi)' }) {
        throw 'Close Darner and the game before installing Rare Rides.'
    }
}
function Get-RideHash([string]$Path) {
    $file = Get-Item -LiteralPath $Path
    if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Refusing a link at $Path" }
    (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
}
Assert-DarnerClosed
$mods = Join-Path $HOME 'AppData\Local\darner\mods'
$target = Join-Path $mods 'RareRides.asi'
$old = Join-Path $PSScriptRoot 'backup-2.2.0\RareRides.asi'
$new = Join-Path $PSScriptRoot 'build\RareRides.asi'
$oldHash = Get-RideHash $old
if ($oldHash -ne '450C280A6704FEAF3BE1A88D0A49A70CA1901EAA89170143905757088E228FFD') {
    throw 'The 2.2.0 backup does not match this installation.'
}
$source = if ($Rollback) { $old } else { $new }
$expected = if ($Rollback) { Get-RideHash $new } else { $oldHash }
$sourceHash = Get-RideHash $source
$current = Get-RideHash $target
if ($current -eq $sourceHash) { Write-Output "Already installed $sourceHash"; return }
if ($current -ne $expected) { throw 'The active addon changed. Back it up and check its version first.' }
$staging = Join-Path $mods ("RareRides-" + [Guid]::NewGuid().ToString('N') + '.tmp')
[IO.File]::Copy($source, $staging, $false)
try {
    if ((Get-RideHash $staging) -ne $sourceHash -or (Get-RideHash $target) -ne $expected) {
        throw 'The file changed during staging.'
    }
    Assert-DarnerClosed
    [IO.File]::Move($staging, $target, $true)
    if ((Get-RideHash $target) -ne $sourceHash) { throw 'Installed hash mismatch.' }
    Write-Output "Verified $target  SHA256 $sourceHash"
} finally {
    if (Test-Path -LiteralPath $staging) { Remove-Item -LiteralPath $staging }
}
