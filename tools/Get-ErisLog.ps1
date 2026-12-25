<#
.SYNOPSIS
    Collects everything a test boot left behind. Run it with the phone back in recovery. Read-only.

.DESCRIPTION
    last_kmsg.txt        the previous kernel's log, kept in RAM across a restart (NOT across a battery pull)
    ERIS-TEST-LOG.TXT    the test system's own report from the SD card, if it got that far
    recovery-dmesg.txt   the recovery kernel's log (says whether it found the previous log)
#>
[CmdletBinding()]
param(
    [string]$AdbPath = 'C:\platform-tools\adb.exe',
    [string]$OutputFolder = (Join-Path (Join-Path (Split-Path $PSScriptRoot -Parent) 'logs') (Get-Date -Format 'yyyyMMdd-HHmmss')),
    [int]$WaitSeconds = 0
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'ErisCommon.ps1')
Find-Adb $AdbPath
if ($WaitSeconds -gt 0) {
    Write-Host "Waiting up to $WaitSeconds s for the phone to come back in recovery..." -ForegroundColor Cyan
    if (-not (Wait-PhoneState 'recovery' $WaitSeconds)) { Stop-Tool 'The phone did not come back. Look at its screen; see "Reading a failed boot" in CLAUDE.md.' }
    Start-Sleep -Seconds 3
}
$state = Get-PhoneState
if ($state -ne 'recovery') { Stop-Tool "The phone must be in recovery. adb sees: $state" }
Assert-Eris
New-Item -ItemType Directory -Path $OutputFolder -Force | Out-Null

function Save-PhoneFile {
    param([string]$PhonePath, [string]$Name)
    # /proc files have no size, so copy them on the phone first
    Invoke-Phone "cat $PhonePath > /tmp/eris-copy 2>/dev/null" | Out-Null
    $local = Join-Path $OutputFolder $Name
    Invoke-Adb @('pull', '/tmp/eris-copy', $local) | Out-Null
    Invoke-Phone 'rm -f /tmp/eris-copy' | Out-Null
    if ((Test-Path -LiteralPath $local) -and (Get-Item -LiteralPath $local).Length -gt 0) {
        Write-Host ("Saved {0} ({1:N0} bytes)" -f $Name, (Get-Item -LiteralPath $local).Length) -ForegroundColor Green
        return
    }
    Remove-Item -LiteralPath $local -Force -ErrorAction SilentlyContinue
    Write-Host "Not there: $Name" -ForegroundColor Yellow
}

Invoke-Phone 'dmesg > /tmp/eris-dmesg' | Out-Null
Save-PhoneFile '/proc/last_kmsg' 'last_kmsg.txt'
Save-PhoneFile '/tmp/eris-dmesg' 'recovery-dmesg.txt'
$alreadyMounted = (Invoke-Phone 'cat /proc/mounts') -match ' /sdcard '
if (-not $alreadyMounted) { Invoke-Phone 'mount /sdcard' | Out-Null }
Save-PhoneFile '/sdcard/ERIS-TEST-LOG.TXT' 'ERIS-TEST-LOG.TXT'
if (-not $alreadyMounted) { Invoke-Phone 'umount /sdcard' | Out-Null }
Write-Host "Folder: $OutputFolder" -ForegroundColor White
