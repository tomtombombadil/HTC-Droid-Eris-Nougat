# Shared helpers for the Droid Eris tools. Dot-sourced by the other scripts; does nothing by itself.

$script:BootPartitionBytes = 2621440        # /proc/mtd "boot" on the Eris: 0x280000
$script:KernelAddress      = 0x11208000     # every Eris boot image; the Hero uses 0x19208000
$script:RamdiskAddress     = 0x12200000
$script:TagsAddress        = 0x11200100

function Stop-Tool {
    param([string]$Message)
    Write-Host "STOP: $Message" -ForegroundColor Red
    exit 1
}

function Find-Adb {
    param([string]$AdbPath)
    $command = Get-Command $AdbPath -ErrorAction SilentlyContinue
    if (-not $command) { Stop-Tool "adb was not found at '$AdbPath'. Pass its full path with -AdbPath." }
    $script:Adb = $command.Source
}

function Invoke-Adb {
    param([string[]]$Arguments)
    $previous = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'     # adb writes ordinary progress to stderr
    try { & $script:Adb @Arguments 2>&1 | ForEach-Object { "$_".TrimEnd("`r") } }
    finally { $ErrorActionPreference = $previous }
}

function Invoke-Phone {
    param([string]$Command)
    (Invoke-Adb @('shell', $Command) | Out-String).Trim()
}

function Get-PhoneState {
    $devices = @(Invoke-Adb @('devices') | Where-Object { $_ -match '^\S+\s+(device|recovery|offline|unauthorized)$' })
    if ($devices.Count -gt 1) { Stop-Tool 'More than one Android device is connected. Leave only the Eris plugged in.' }
    if ($devices.Count -eq 0) { return 'none' }
    ($devices[0] -split '\s+')[1]
}

function Wait-PhoneState {
    param([string]$State, [int]$Seconds)
    $deadline = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $deadline) {
        if ((Get-PhoneState) -eq $State) { return $true }
        Start-Sleep -Seconds 2
    }
    $false
}

function Assert-Eris {
    $cpu = Invoke-Phone 'cat /proc/cpuinfo'
    if ($cpu -notmatch '(?m)^Hardware\s*:\s*desirec\s*$') {
        Stop-Tool "The connected phone does not identify itself as a Droid Eris (desirec):`n$cpu"
    }
}

function Assert-BootPartition {
    $mtd = Invoke-Phone 'cat /proc/mtd'
    if ($mtd -notmatch '(?m)^mtd\d+:\s+00280000\s+00020000\s+"boot"') {
        Stop-Tool "The phone's boot partition is not the expected 0x280000 bytes:`n$mtd"
    }
}

function Test-ErisBootImage {
    # Returns the problems found; an empty list means the image has the shape of an Eris boot image
    param([string]$Path, [switch]$RequireErisDeviceTree)
    $problems = @()
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -lt 4096 -or [System.Text.Encoding]::ASCII.GetString($bytes, 0, 8) -ne 'ANDROID!') {
        return @('it is not an Android boot image')
    }
    if ($bytes.Length -gt $script:BootPartitionBytes) {
        $problems += "it is $($bytes.Length) bytes, more than the $($script:BootPartitionBytes)-byte boot partition"
    }
    $kernelSize = [BitConverter]::ToUInt32($bytes, 8)
    $kernelAddress = [BitConverter]::ToUInt32($bytes, 12)
    $ramdiskSize = [BitConverter]::ToUInt32($bytes, 16)
    $ramdiskAddress = [BitConverter]::ToUInt32($bytes, 20)
    $tagsAddress = [BitConverter]::ToUInt32($bytes, 32)
    $pageSize = [BitConverter]::ToUInt32($bytes, 36)
    if ($kernelAddress -ne $script:KernelAddress) { $problems += ('its kernel address is 0x{0:x8}, not 0x{1:x8}' -f $kernelAddress, $script:KernelAddress) }
    if ($ramdiskAddress -ne $script:RamdiskAddress) { $problems += ('its ramdisk address is 0x{0:x8}, not 0x{1:x8}' -f $ramdiskAddress, $script:RamdiskAddress) }
    if ($tagsAddress -ne $script:TagsAddress) { $problems += ('its tags address is 0x{0:x8}, not 0x{1:x8}' -f $tagsAddress, $script:TagsAddress) }
    if ($pageSize -ne 2048) { $problems += "its page size is $pageSize, not 2048" }
    if ([uint64]$kernelSize + $ramdiskSize + 2048 -gt $bytes.Length) { $problems += 'it is cut short' }
    if ($RequireErisDeviceTree) {
        $text = [System.Text.Encoding]::GetEncoding(28591).GetString($bytes)
        if (-not $text.Contains("htc,desirec`0")) { $problems += 'it has no Droid Eris device tree' }
    }
    $problems
}
