<#
.SYNOPSIS
    Talks to the test system over USB. It shows up as a COM port (Windows 10 and later need no driver).

.EXAMPLE
    .\tools\Connect-ErisSerial.ps1 -Command 'cat /proc/interrupts', 'dmesg | tail -n 40'

.EXAMPLE
    .\tools\Connect-ErisSerial.ps1 -Command 'touch /tmp/stay'    # stop the automatic restart into recovery
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string[]]$Command,
    [string]$Port,
    [int]$WaitSeconds = 60,
    [int]$QuietMilliseconds = 1500
)
$ErrorActionPreference = 'Stop'
if (-not $Port) {
    # Linux's serial gadget: 0525:a4a7, with the USB drive next to it (from patch 9 on) 1d6b:0106
    $deadline = (Get-Date).AddSeconds($WaitSeconds)
    do {
        $device = Get-CimInstance Win32_SerialPort -Filter "PNPDeviceID LIKE '%VID_0525&PID_A4A7%' OR PNPDeviceID LIKE '%VID_1D6B&PID_0106%'" | Select-Object -First 1
        if ($device) { $Port = $device.DeviceID; break }
        Start-Sleep -Seconds 2
    } while ((Get-Date) -lt $deadline)
    if (-not $Port) { Write-Host 'No Eris serial port appeared.' -ForegroundColor Red; exit 1 }
}
Write-Host "Using $Port" -ForegroundColor Cyan
$serial = New-Object System.IO.Ports.SerialPort $Port, 115200
$serial.DtrEnable = $true
$serial.NewLine = "`n"
$serial.Open()
try {
    $serial.Write("`n")
    Start-Sleep -Milliseconds 500
    $serial.ReadExisting() | Out-Null
    foreach ($line in $Command) {
        $serial.Write("$line`n")
        $last = Get-Date
        while (((Get-Date) - $last).TotalMilliseconds -lt $QuietMilliseconds) {
            $text = $serial.ReadExisting()
            if ($text) { Write-Host $text -NoNewline; $last = Get-Date }
            Start-Sleep -Milliseconds 50
        }
    }
    Write-Host ''
}
finally { $serial.Close() }
