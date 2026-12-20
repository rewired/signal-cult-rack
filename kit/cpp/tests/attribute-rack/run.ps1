param([string]$RackHome = 'D:\Program Files\VCV')
$ErrorActionPreference = 'Stop'
$profilePath = Join-Path $PSScriptRoot ('runs\' + [guid]::NewGuid().ToString('N'))
$plugin = Join-Path $profilePath 'plugins-win-x64\SignalCultKitTest'
New-Item -ItemType Directory -Path $plugin | Out-Null
foreach ($item in 'plugin.json','plugin.dll','res') {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $item) -Destination $plugin -Recurse
}
Set-Content (Join-Path $profilePath 'settings.json') '{"checkUpdates":false,"autosaveInterval":0,"showTipsOnLaunch":false,"cpuMeter":false,"threads":1,"allowCursorLock":false}' -Encoding ascii
$fixture = Join-Path $profilePath 'probe.json'
Set-Content $fixture '{"version":"2.6.6","modules":[{"id":42,"plugin":"SignalCultKitTest","model":"Probe","version":"2.1.0","pos":[0,0]}],"cables":[]}' -Encoding ascii
Write-Output $profilePath
$env:SC_ATTRIBUTE_PROBE = '1'
try {
    $process = Start-Process -FilePath (Join-Path $RackHome 'Rack.exe') -WorkingDirectory $RackHome -WindowStyle Hidden -PassThru -ArgumentList "-u `"$profilePath`" -s `"$RackHome`" `"$fixture`""
    if (!$process.WaitForExit(30000)) {
        $process.Kill()
        throw 'Rack probe timed out'
    }
    $report = Get-Content (Join-Path $profilePath 'probe.txt')
    $report | Where-Object { $_ -notmatch '^PASS' }
    if ($process.ExitCode -ne 0 -or $report[-1] -ne 'Failures 0') { throw 'Rack probe failed' }
} finally {
    Remove-Item Env:SC_ATTRIBUTE_PROBE
}
