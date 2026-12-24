$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/transport-watchdog.ps1"

function Assert-TransportExit {
    param([int]$Expected, [string]$Command, [int]$Timeout = 8)
    Write-Host "Watchdog self-test expecting exit code $Expected"
    $result = Invoke-TransportWatchdog -Executable "$PSHOME/powershell.exe" `
        -ChildArguments "-NoProfile -NonInteractive -Command $Command" `
        -TimeoutSeconds $Timeout -SuspensionSeconds 1
    if ($result -ne $Expected) { throw "Expected $Expected, got $result" }
}

Assert-TransportExit 0 'exit 0'
Assert-TransportExit 8 'exit 8'
Assert-TransportExit 124 'Start-Sleep 20' 1

# Exercise the suspension classifier without suspending any real Windows threads.
function Get-TransportThreadSnapshot {
    param($Process)
    $script:childId = $Process.Id
    return @{ Total = 3; Suspended = 3 }
}
Assert-TransportExit 125 'Start-Sleep 20'
if (Get-Process -Id $childId -ErrorAction SilentlyContinue) { throw 'Child still running' }

function Get-TransportThreadSnapshot {
    param($Process)
    return @{ Total = 3; Suspended = 2 }
}
Assert-TransportExit 124 'Start-Sleep 20' 2
Write-Host 'LAN16 watchdog regression tests passed'
