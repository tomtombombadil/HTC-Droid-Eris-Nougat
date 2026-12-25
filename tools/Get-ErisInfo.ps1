<#
.SYNOPSIS
    Collects hardware and ROM details from an HTC Droid Eris over adb.

.DESCRIPTION
    Read-only: nothing on the phone is written, flashed or changed.
    Run it with the phone booted normally into its ROM, USB debugging on.
    For the best kernel log, run it within a minute or two of a fresh boot.

    Creates one folder holding:
      Eris-Report.txt   the report to share (serial numbers, MACs and MEIDs masked)
      files\            HTC's own files copied from the phone (keep these private)

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\Get-ErisInfo.ps1 -AdbPath C:\platform-tools\adb.exe
#>
[CmdletBinding()]
param(
    [string]$AdbPath = 'adb',
    [string]$OutputFolder = (Join-Path (Get-Location).Path ('Eris-Info-' + (Get-Date -Format 'yyyyMMdd-HHmmss')))
)

$ErrorActionPreference = 'Stop'

function Invoke-Adb {
    param([string[]]$Arguments)
    # adb writes ordinary progress to stderr; do not let that stop the script
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { & $script:Adb @Arguments 2>&1 | ForEach-Object { "$_".TrimEnd("`r") } }
    finally { $ErrorActionPreference = $previous }
}

function Hide-Identifier {
    param([string]$Text)
    if ($script:Serial) { $Text = $Text.Replace($script:Serial, '<serial>') }
    $Text = $Text -replace '(?i)\b(?:[0-9a-f]{2}[:-]){5}[0-9a-f]{2}\b', '<mac>'
    $Text = $Text -replace '(?i)((?:serialno|meid|imei|esn|cid|imsi|phone\.?number)[^=:\r\n]{0,20}[=:]\s*\[?)[^\s\]]+', '$1<masked>'
    $Text
}

$command = Get-Command $AdbPath -ErrorAction SilentlyContinue
if (-not $command) {
    Write-Host "adb was not found at '$AdbPath'. Pass its full path with -AdbPath." -ForegroundColor Red
    exit 1
}
$script:Adb = $command.Source

# Exactly one device, in the normal booted state
$devices = @(Invoke-Adb @('devices') | Where-Object { $_ -match '^(\S+)\s+(device|offline|unauthorized|recovery)$' })
if ($devices.Count -ne 1) {
    Write-Host "Expected exactly one phone, but adb sees $($devices.Count)." -ForegroundColor Red
    Write-Host 'Unplug other Android devices, turn on USB debugging and check the HTC USB driver.' -ForegroundColor Yellow
    exit 1
}
$script:Serial, $state = $devices[0] -split '\s+'
if ($state -ne 'device') {
    Write-Host "The phone is in the '$state' state. Boot it normally into its ROM first." -ForegroundColor Red
    exit 1
}

# Stop if this is some other phone
$board = (Invoke-Adb @('shell', 'getprop ro.product.board') | Out-String).Trim()
$cpuInfo = Invoke-Adb @('shell', 'cat /proc/cpuinfo') | Out-String
if ("$board $cpuInfo" -notmatch 'desirec') {
    Write-Host "This does not look like a Droid Eris (board: '$board'). Nothing was collected." -ForegroundColor Red
    exit 1
}

$filesFolder = Join-Path $OutputFolder 'files'
New-Item -ItemType Directory -Path $filesFolder -Force | Out-Null
$report = New-Object System.Collections.Generic.List[string]
$report.Add("Droid Eris report, $(Get-Date -Format 'yyyy-MM-dd HH:mm')")

# The kernel log goes first, before anything else can push old lines out of it
$queries = @(
    @('Kernel log',         'dmesg'),
    @('CPU and revision',   'cat /proc/cpuinfo'),
    @('Kernel version',     'cat /proc/version'),
    @('Kernel cmdline',     'cat /proc/cmdline'),
    @('Flash partitions',   'cat /proc/mtd'),
    @('Memory',             'cat /proc/meminfo'),
    @('Memory map',         'cat /proc/iomem'),
    @('Interrupts',         'cat /proc/interrupts'),
    @('Input devices',      'cat /proc/bus/input/devices'),
    @('Loaded modules',     'lsmod'),
    @('Mounts',             'mount'),
    @('Properties',         'getprop'),
    @('Libraries',          'ls -l /system/lib'),
    @('GL libraries',       'ls -l /system/lib/egl'),
    @('Kernel modules',     'ls -l /system/lib/modules'),
    @('Wi-Fi files',        'ls -l /system/etc/wifi'),
    @('Firmware files',     'ls -l /system/etc/firmware')
)
foreach ($query in $queries) {
    Write-Host "Reading: $($query[0])" -ForegroundColor Cyan
    $report.Add('')
    $report.Add("===== $($query[0]): $($query[1])")
    $report.Add((Invoke-Adb @('shell', $query[1]) | Out-String).TrimEnd())
}

# HTC files a port would need: copied to the PC, only their size and hash go in the report
$phoneFiles = @(
    '/system/etc/wifi/Fw1251r1c.bin'
    '/system/etc/AudioPara4.csv'
    '/system/etc/AudioFilter.csv'
    '/system/lib/liboemcamera.so'
    '/system/lib/egl/libGLES_qcom.so'
    '/system/lib/libOmxCore.so'
    '/system/lib/libmm-adspsvc.so'
    '/system/lib/libOmxH264Dec.so'
    '/system/lib/libOmxMpeg4Dec.so'
    '/system/lib/libOmxVidEnc.so'
    '/system/lib/libhtc_acoustic.so'
    '/proc/config.gz'
)
$report.Add('')
$report.Add('===== Files copied from the phone (SHA-256, bytes)')
$copied = 0
foreach ($phoneFile in $phoneFiles) {
    $name = $phoneFile.Split('/')[-1]
    $local = Join-Path $filesFolder $name
    Invoke-Adb @('pull', $phoneFile, $local) | Out-Null
    if ((Test-Path -LiteralPath $local) -and (Get-Item -LiteralPath $local).Length -gt 0) {
        $copied++
        $hash = (Get-FileHash -LiteralPath $local -Algorithm SHA256).Hash.ToLower()
        $report.Add("$hash  $((Get-Item -LiteralPath $local).Length)  $phoneFile")
        Write-Host "Copied: $name" -ForegroundColor Green
    }
    else {
        $report.Add("NOT FOUND  $phoneFile")
        Write-Host "Not on this ROM: $name" -ForegroundColor Yellow
    }
}

$reportPath = Join-Path $OutputFolder 'Eris-Report.txt'
Hide-Identifier ($report -join "`r`n") | Set-Content -LiteralPath $reportPath -Encoding UTF8

Write-Host ''
Write-Host "Done. $copied of $($phoneFiles.Count) files copied." -ForegroundColor Green
Write-Host "Report: $reportPath" -ForegroundColor White
