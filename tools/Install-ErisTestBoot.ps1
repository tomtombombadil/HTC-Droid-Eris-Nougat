<#
.SYNOPSIS
    Writes a test boot image to the Droid Eris boot partition from recovery, or puts the original back.

.DESCRIPTION
    The only partition this script can write is "boot". There is no option for any other.
    Before writing it checks the phone, the partition size, the image (addresses, size, Eris device tree) and
    that a good copy of the original boot partition is on this PC. If there is no such copy yet, it makes one
    first, by reading the partition twice and comparing.
    After writing it reads the partition back and compares.

    The phone must be in RA recovery (power off, Volume Down + Power, then Volume Up).

.EXAMPLE
    .\tools\Install-ErisTestBoot.ps1 -Image .\out\eris-test-boot.img

.EXAMPLE
    .\tools\Install-ErisTestBoot.ps1 -Restore
#>
[CmdletBinding(DefaultParameterSetName = 'Flash')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Flash')][string]$Image,
    [Parameter(Mandatory, ParameterSetName = 'Restore')][switch]$Restore,
    [string]$AdbPath = 'C:\platform-tools\adb.exe',
    [string]$BackupFolder = (Join-Path (Split-Path $PSScriptRoot -Parent) 'phone-backup'),
    [switch]$NoReboot,
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ErisCommon.ps1')
Find-Adb $AdbPath

$state = Get-PhoneState
if ($state -ne 'recovery') { Stop-Tool "The phone must be in recovery. adb sees: $state" }
Assert-Eris
Assert-BootPartition

$backup = Join-Path $BackupFolder 'boot-original.img'
$backupHash = "$backup.sha256"

function Copy-BootPartition {
    # Reads the phone's boot partition into a local file
    param([string]$Destination)
    Invoke-Phone 'rm -f /tmp/boot-read.img; dump_image boot /tmp/boot-read.img' | Out-Null
    Invoke-Adb @('pull', '/tmp/boot-read.img', $Destination) | Out-Null
    Invoke-Phone 'rm -f /tmp/boot-read.img' | Out-Null
    if (-not (Test-Path -LiteralPath $Destination)) { Stop-Tool 'Could not read the boot partition from the phone.' }
}

if (-not (Test-Path -LiteralPath $backup)) {
    if ($Restore) { Stop-Tool "There is no saved original at $backup. Use Nand restore in recovery instead." }
    Write-Host 'No copy of the original boot partition on this PC yet: making one.' -ForegroundColor Cyan
    New-Item -ItemType Directory -Path $BackupFolder -Force | Out-Null
    $first = "$backup.read1"; $second = "$backup.read2"
    Copy-BootPartition $first
    Copy-BootPartition $second
    $hash1 = (Get-FileHash -LiteralPath $first -Algorithm SHA256).Hash
    $hash2 = (Get-FileHash -LiteralPath $second -Algorithm SHA256).Hash
    $problems = @(Test-ErisBootImage $first)
    Remove-Item -LiteralPath $second -Force
    if ($hash1 -ne $hash2) { Remove-Item -LiteralPath $first -Force; Stop-Tool 'Two reads of the boot partition differ. Nothing was written.' }
    if ($problems) { Stop-Tool "The phone's current boot image looks unusual: $($problems -join '; '). Nothing was written. Look into this first; the copy is $first" }
    Move-Item -LiteralPath $first -Destination $backup
    Set-Content -LiteralPath $backupHash -Value $hash1 -Encoding ASCII
    Write-Host "Saved: $backup" -ForegroundColor Green
}
$known = (Get-Content -LiteralPath $backupHash -TotalCount 1).Trim()
if ((Get-FileHash -LiteralPath $backup -Algorithm SHA256).Hash -ne $known) { Stop-Tool "$backup has changed since it was saved. Nothing was written." }

if ($Restore) { $source = $backup; $what = 'the ORIGINAL boot image' }
else {
    if (-not (Test-Path -LiteralPath $Image)) { Stop-Tool "No such file: $Image" }
    $source = (Resolve-Path -LiteralPath $Image).Path
    $what = Split-Path $source -Leaf
    $problems = @(Test-ErisBootImage $source -RequireErisDeviceTree)
    if ($problems) { Stop-Tool "$what is not safe to flash: $($problems -join '; ')." }
}

if (-not $Force) {
    Write-Host "About to write $what to the phone's boot partition." -ForegroundColor Yellow
    if ((Read-Host 'Type FLASH to go on') -cne 'FLASH') { Stop-Tool 'Cancelled. Nothing was written.' }
}

$size = (Get-Item -LiteralPath $source).Length
Invoke-Adb @('push', $source, '/tmp/new-boot.img') | Out-Null
$onPhone = Join-Path ([System.IO.Path]::GetTempPath()) "eris-push-check-$PID.img"
Invoke-Adb @('pull', '/tmp/new-boot.img', $onPhone) | Out-Null
$same = (Test-Path -LiteralPath $onPhone) -and
    ((Get-FileHash -LiteralPath $onPhone -Algorithm SHA256).Hash -eq (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash)
Remove-Item -LiteralPath $onPhone -Force -ErrorAction SilentlyContinue
if (-not $same) { Stop-Tool 'The image did not arrive on the phone intact. Nothing was written.' }

Write-Host 'Writing...' -ForegroundColor Cyan
$output = Invoke-Phone 'flash_image boot /tmp/new-boot.img; echo exit=$?'
Invoke-Phone 'rm -f /tmp/new-boot.img' | Out-Null
if ($output) { Write-Host $output }

$readBack = Join-Path ([System.IO.Path]::GetTempPath()) "eris-readback-$PID.img"
Copy-BootPartition $readBack
$written = [System.IO.File]::ReadAllBytes($source)
$read = [System.IO.File]::ReadAllBytes($readBack)
Remove-Item -LiteralPath $readBack -Force
$match = $read.Length -ge $written.Length
if ($match) {
    $sha = [System.Security.Cryptography.SHA256]::Create()
    $a = [BitConverter]::ToString($sha.ComputeHash($written, 0, $written.Length))
    $b = [BitConverter]::ToString($sha.ComputeHash($read, 0, $written.Length))
    $match = $a -eq $b
}
if (-not $match) { Stop-Tool 'The boot partition does not match what was written. Do NOT restart. Run this script again with -Restore; recovery itself is untouched.' }
Write-Host "Written and verified ($size bytes)." -ForegroundColor Green

if (-not $NoReboot) {
    Write-Host 'Restarting the phone.' -ForegroundColor Cyan
    Invoke-Adb @('reboot') | Out-Null
}
