param([string]$RackHome = 'D:\Program Files\VCV')
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
$session = Join-Path $root ('build\svg-tests\' + [guid]::NewGuid().ToString('N'))
$manifest = Get-Content (Join-Path $root 'plugin.json') -Raw | ConvertFrom-Json
if ($manifest.slug -ne 'SignalCult') { throw 'Expected combined SignalCult plugin' }
$plugin = Join-Path $session ('plugins-win-x64\' + $manifest.slug)
New-Item -ItemType Directory -Path $plugin | Out-Null
Write-Output $session
Copy-Item -LiteralPath (Join-Path $root 'video\build\vector-probe.dll') -Destination (Join-Path $plugin 'plugin.dll')
foreach ($item in 'plugin.json','res') {
    Copy-Item -LiteralPath (Join-Path $root $item) -Destination $plugin -Recurse
}
Set-Content (Join-Path $session 'settings.json') '{"checkUpdates":false,"autosaveInterval":0,"showTipsOnLaunch":false,"preferDarkPanels":true,"threads":1,"windowSize":[1460.0,720.0],"pixelRatio":1.0}' -Encoding ascii
function New-Svg([string]$first,[string]$last) {
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'><defs><linearGradient id='g'><stop offset='0' stop-color='$first'/><stop offset='1' stop-color='$last' stop-opacity='.25'/></linearGradient></defs><rect x='10' y='10' width='80' height='80' fill='url(#g)' fill-opacity='.5'/></svg>"
}
$modules = @(
    @{id=1;plugin=$manifest.slug;model='VectorSvg';version=$manifest.version;pos=@(0,0);data=@{name='Gradient';svg=(New-Svg 'red' 'blue');morphFrames=@(@{name='Target';svg=(New-Svg 'blue' 'red')});grouping=0;keepColors=$true}},
    @{id=4;plugin=$manifest.slug;model='VectorRender';version=$manifest.version;pos=@(16,0)},
    @{id=5;plugin=$manifest.slug;model='Monitor';version=$manifest.version;pos=@(32,0)}
)
$wires = @(
    @{id=1;outputModuleId=1;outputId=0;inputModuleId=4;inputId=5;color='#24d9dc'},
    @{id=2;outputModuleId=4;outputId=0;inputModuleId=5;inputId=0;color='#e548d0'}
)
$fixture = Join-Path $session 'probe.json'
@{version='2.6.6';modules=$modules;cables=$wires} | ConvertTo-Json -Depth 10 | Set-Content $fixture -Encoding ascii
$env:SC_VECTOR_PROBE = 'svg'
try {
    $process = Start-Process -FilePath (Join-Path $RackHome 'Rack.exe') -WorkingDirectory $RackHome -WindowStyle Hidden -PassThru -ArgumentList "-u `"$session`" -s `"$RackHome`" `"$fixture`""
    if (!$process.WaitForExit(60000)) {
        $process.Kill()
        throw 'SVG Rack probe timed out'
    }
    $report = Get-Content (Join-Path $session 'vectors.txt')
    $report
    if ($process.ExitCode -ne 0 -or $report[-1] -ne 'PASS') { throw 'SVG Rack probe failed' }
} finally {
    Remove-Item Env:SC_VECTOR_PROBE
}
