param(
    [string]$RackHome = 'D:\Program Files\VCV',
    [string]$Probe = 'video\build\vector-probe.dll'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
$session = Join-Path $root ('build\mesh-tests\' + [guid]::NewGuid().ToString('N'))
$manifest = Get-Content (Join-Path $root 'plugin.json') -Raw | ConvertFrom-Json
if ($manifest.slug -ne 'SignalCult') { throw 'Expected combined SignalCult plugin' }
$plugin = Join-Path $session ('plugins-win-x64\' + $manifest.slug)
New-Item -ItemType Directory -Path $plugin | Out-Null
Write-Output $session
Copy-Item -LiteralPath (Join-Path $root $Probe) -Destination (Join-Path $plugin 'plugin.dll')
foreach ($item in 'plugin.json','res') {
    Copy-Item -LiteralPath (Join-Path $root $item) -Destination $plugin -Recurse
}
Set-Content (Join-Path $session 'settings.json') '{"checkUpdates":false,"autosaveInterval":0,"showTipsOnLaunch":false,"preferDarkPanels":true,"threads":1,"windowSize":[1460.0,720.0],"pixelRatio":1.0}' -Encoding ascii
$modules = @(
    @{id=1;plugin=$manifest.slug;model='Mesh';version=$manifest.version;pos=@(0,0)},
    @{id=2;plugin=$manifest.slug;model='MeshCV';version=$manifest.version;pos=@(36,0);params=@(@{id=5;value=0.75})},
    @{id=5;plugin=$manifest.slug;model='Monitor';version=$manifest.version;pos=@(50,0)}
)
$wires = @()
$fixture = Join-Path $session 'probe.json'
@{version='2.6.6';modules=$modules;cables=$wires} | ConvertTo-Json -Depth 10 | Set-Content $fixture -Encoding ascii
$process = Start-Process -FilePath (Join-Path $RackHome 'Rack.exe') -WorkingDirectory $RackHome -WindowStyle Hidden -PassThru -ArgumentList "-u `"$session`" -s `"$RackHome`" `"$fixture`""
if (!$process.WaitForExit(60000)) {
    $process.Kill()
    throw 'Mesh Rack probe timed out'
}
$report = Get-Content (Join-Path $session 'mesh-test.txt')
$report
if ($process.ExitCode -ne 0 -or $report[-1] -ne 'PASS') { throw 'Mesh Rack probe failed' }
