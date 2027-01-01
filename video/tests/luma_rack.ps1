param(
    [string]$RackHome = 'D:\Program Files\VCV',
    [string]$Fundamental = "$env:LOCALAPPDATA\Rack2\plugins-win-x64\Fundamental",
    [string]$Probe = 'video\build\qaVideo.dll',
    [switch]$Geometry
)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
$session = Join-Path $root ('build\luma-tests\' + [guid]::NewGuid().ToString('N'))
$manifest = Get-Content (Join-Path $root 'plugin.json') -Raw | ConvertFrom-Json
if ($manifest.slug -ne 'SignalCult') { throw 'Expected combined SignalCult plugin' }
$plugin = Join-Path $session ('plugins-win-x64\' + $manifest.slug)
New-Item -ItemType Directory -Path $plugin | Out-Null
Write-Output $session
Copy-Item -LiteralPath $Fundamental -Destination (Join-Path $session 'plugins-win-x64\Fundamental') -Recurse
Copy-Item -LiteralPath (Join-Path $root $Probe) -Destination (Join-Path $plugin 'plugin.dll')
foreach ($item in 'plugin.json','res') {
    Copy-Item -LiteralPath (Join-Path $root $item) -Destination $plugin -Recurse
}
Set-Content (Join-Path $session 'settings.json') '{"checkUpdates":false,"autosaveInterval":0,"showTipsOnLaunch":false,"preferDarkPanels":true,"threads":1,"sampleRate":48000.0,"windowSize":[1460.0,720.0],"pixelRatio":1.0}' -Encoding ascii
$modules = @(
    @{id=1;plugin=$manifest.slug;model='FormatMaster';version=$manifest.version;pos=@(0,0)}
)
$wires = @()
$fixture = Join-Path $session 'probe.json'
@{version='2.6.6';modules=$modules;cables=$wires} | ConvertTo-Json -Depth 10 | Set-Content $fixture -Encoding ascii
$previous = $env:SC_TEST_LUMA
$previousGeometry = $env:SC_TEST_GEOMETRY
try {
    $env:SC_TEST_LUMA = if (!$Geometry) { "1" } else { $null }
    $env:SC_TEST_GEOMETRY = if ($Geometry) { "1" } else { $null }
    $process = Start-Process -FilePath (Join-Path $RackHome 'Rack.exe') -WorkingDirectory $RackHome -WindowStyle Hidden -PassThru -ArgumentList "-u `"$session`" -s `"$RackHome`" `"$fixture`""
} finally {
    $env:SC_TEST_LUMA = $previous
    $env:SC_TEST_GEOMETRY = $previousGeometry
}
if (!$process.WaitForExit(60000)) {
    $process.Kill()
    throw 'Luma Rack probe timed out'
}
$report = Get-Content (Join-Path $session 'perf.txt')
$report
$pass = if ($Geometry) { 'PASS geometry replay DIST' } else { 'PASS Luma analog*' }
if ($process.ExitCode -ne 0 -or @($report)[-1] -notlike $pass) { throw 'Luma Rack probe failed' }
