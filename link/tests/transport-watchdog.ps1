# Windows only. Keep the watchdog outside the process whose clock may stop.
function Get-TransportThreadSnapshot {
    param([System.Diagnostics.Process]$Process)
    $Process.Refresh()
    $total = 0
    $suspended = 0
    foreach ($thread in $Process.Threads) {
        $total++
        if ($thread.ThreadState -eq 'Wait' -and $thread.WaitReason -eq 'Suspended') {
            $suspended++
        }
    }
    return @{ Total = $total; Suspended = $suspended }
}

function Invoke-TransportWatchdog {
    param(
        [Parameter(Mandatory)][string]$Executable,
        [string]$ChildArguments = '',
        [ValidateRange(1, 3600)][int]$TimeoutSeconds = 150,
        [ValidateRange(1, 60)][int]$SuspensionSeconds = 5
    )
    $start = New-Object System.Diagnostics.ProcessStartInfo
    $start.FileName = (Resolve-Path -LiteralPath $Executable -ErrorAction Stop).Path
    $start.Arguments = $ChildArguments
    # Inherit stdout and stderr so the last completed test step survives a hang.
    $start.UseShellExecute = $false
    $child = [System.Diagnostics.Process]::Start($start)
    try {
        $timer = [System.Diagnostics.Stopwatch]::StartNew()
        $pausedAt = $null
        $warned = $false
        Write-Host "LAN16 watchdog monitoring PID $($child.Id) for up to $TimeoutSeconds s"
        while (-not $child.WaitForExit(500)) {
            try {
                $sample = Get-TransportThreadSnapshot $child
            } catch {
                # Thread enumeration can race process exit or be denied by Windows.
                if ($child.HasExited) { break }
                if (-not $warned) {
                    Write-Warning "Thread state unavailable. The timeout remains active. $_"
                    $warned = $true
                }
                $sample = @{ Total = 0; Suspended = 0 }
            }
            $now = $timer.Elapsed.TotalSeconds
            if ($sample.Total -gt 0 -and $sample.Suspended -eq $sample.Total) {
                if ($null -eq $pausedAt) { $pausedAt = $now }
                if ($now - $pausedAt -ge $SuspensionSeconds) {
                    if ($child.HasExited) { break }
                    [Console]::Error.WriteLine("LAN16 suspended (125). All $($sample.Total) threads suspended for at least $SuspensionSeconds s, PID $($child.Id).")
                    return 125
                }
            } else {
                $pausedAt = $null
            }
            if ($now -ge $TimeoutSeconds) {
                if ($child.HasExited) { break }
                [Console]::Error.WriteLine("LAN16 timeout (124) after $TimeoutSeconds s, PID $($child.Id). Suspended threads $($sample.Suspended)/$($sample.Total).")
                return 124
            }
        }
        Write-Host "LAN16 transport exited with code $($child.ExitCode) after $([math]::Round($timer.Elapsed.TotalSeconds, 2)) s"
        return $child.ExitCode
    } finally {
        try {
            if (-not $child.HasExited) {
                $child.Kill()
                if (-not $child.WaitForExit(5000)) { throw 'LAN16 test process did not terminate' }
            }
        } finally {
            $child.Dispose()
        }
    }
}

if ($MyInvocation.InvocationName -ne '.') {
    $ErrorActionPreference = 'Stop'
    exit (Invoke-TransportWatchdog -Executable "$PSScriptRoot/../build/transport.exe")
}
