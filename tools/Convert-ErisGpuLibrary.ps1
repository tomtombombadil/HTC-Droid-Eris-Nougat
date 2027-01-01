<#
.SYNOPSIS
Makes the copy of HTC's graphics library that HeroNougat's screen composer needs, from the Droid Eris's own file.

.DESCRIPTION
The same changes as HeroNougat's vendor/hero/hwc-hero/patch-blob.py, at the places where the Eris's version of
libGLES_qcom.so has that code. Only the version with the SHA-256 below is accepted, every instruction is checked before
it is changed, and the input file is never written. Never commit the input or the output: both are HTC's.

  uid        let Android's screen service (user 1000) use the graphics chip
  direct565  draw 16-bit windows directly
  reserve    keep the first 6 MB of graphics memory free for windows (msm_hw3d.pool_kb=6144)

.EXAMPLE
.\tools\Convert-ErisGpuLibrary.ps1 -Library .\phone-backup\libGLES_qcom.so -Output .\out\libGLES_qcom.so
#>
param(
    [Parameter(Mandatory)][string]$Library,
    [Parameter(Mandatory)][string]$Output
)
$ErrorActionPreference = 'Stop'
$in = (Resolve-Path -LiteralPath $Library).Path
$out = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)
if ($in -eq $out) { throw 'The output must be another file than the input.' }
$known = '8b1c50cc9d7ad882879700b28bbe71bf43661ce804a2de41925181b91b8e12a6'
if ((Get-FileHash -LiteralPath $in -Algorithm SHA256).Hash -ne $known) { throw 'This is not the known Droid Eris version of libGLES_qcom.so.' }
$data = [IO.File]::ReadAllBytes($in)

# offset, expected instruction, new instruction (the same value: only a check)
$changes = @(
    @('uid check', 0x10fb8, 'E3500FFA', 'E3500FFA'),
    @('uid', 0x10fbc, '0A00003F', 'E1A00000'),
    @('direct565 check', 0x27f10, 'E2500F42', 'E2500F42'),
    @('direct565 check', 0x27f18, '0A000005', '0A000005'),
    @('direct565', 0x27f0c, 'E2470B06', 'EA000008'),
    @('reserve check', 0x10e54, 'E583C030', 'E583C030'),
    @('reserve', 0x10e44, 'E3A0C94B', 'E3A0C606')
)
foreach ($c in $changes) {
    $found = [BitConverter]::ToUInt32($data, $c[1])
    if ($found -ne [Convert]::ToUInt32($c[2], 16)) { throw ('{0}: 0x{1:x} holds {2:X8}, expected {3}' -f $c[0], $c[1], $found, $c[2]) }
}
foreach ($c in $changes) { [BitConverter]::GetBytes([Convert]::ToUInt32($c[3], 16)).CopyTo($data, $c[1]) }
[IO.File]::WriteAllBytes($out, $data)
'{0} {1}' -f (Get-FileHash -LiteralPath $out -Algorithm SHA256).Hash.ToLower(), $out
