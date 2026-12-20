param([string]$RackHome = 'D:\Program Files\VCV')
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$session = Join-Path $root ('build\vector-tests\' + [guid]::NewGuid().ToString('N'))
$plugin = Join-Path $session 'plugins-win-x64\SignalCultVideo'
New-Item -ItemType Directory -Path $plugin | Out-Null
Write-Output $session
Copy-Item -LiteralPath (Join-Path $root 'build\vector-probe.dll') -Destination (Join-Path $plugin 'plugin.dll')
foreach ($item in 'plugin.json','res') {
    Copy-Item -LiteralPath (Join-Path $root $item) -Destination $plugin -Recurse
}
Set-Content (Join-Path $session 'settings.json') '{"checkUpdates":false,"autosaveInterval":0,"showTipsOnLaunch":false,"preferDarkPanels":true,"threads":1,"windowSize":[1460.0,720.0],"pixelRatio":1.0}' -Encoding ascii
$manifest = Get-Content (Join-Path $plugin 'plugin.json') -Raw | ConvertFrom-Json
$models = 'VectorShape','VectorArray','VectorTransform','VectorRender','Monitor'
$modules = foreach ($i in 0..4) {
    @{id=$i+1;plugin=$manifest.slug;model=$models[$i];version=$manifest.version;pos=@(($i*12),0)}
}
$inputs = 6,6,4,0
$wires = foreach ($i in 0..3) {
    @{id=$i+1;outputModuleId=$i+1;outputId=0;inputModuleId=$i+2;inputId=$inputs[$i];color='#8b4ade'}
}
$fixture = Join-Path $session 'probe.json'
@{version='2.6.6';modules=$modules;cables=$wires} | ConvertTo-Json -Depth 6 | Set-Content $fixture -Encoding ascii
$env:SC_VECTOR_PROBE = '1'
try {
    $process = Start-Process -FilePath (Join-Path $RackHome 'Rack.exe') -WorkingDirectory $RackHome -WindowStyle Hidden -PassThru -ArgumentList "-u `"$session`" -s `"$RackHome`" `"$fixture`""
    if (!$process.WaitForExit(45000)) {
        $process.Kill()
        throw 'Vector probe timed out'
    }
    $report = Get-Content (Join-Path $session 'vectors.txt')
    $report
    if ($process.ExitCode -ne 0 -or $report[-1] -ne 'PASS') { throw 'Vector probe failed' }
    if ((Get-FileHash (Join-Path $session 'dark.rgba')).Hash -ne (Get-FileHash (Join-Path $session 'light.rgba')).Hash) {
        throw 'Edit mode or theme affected video pixels'
    }
} finally {
    Remove-Item Env:SC_VECTOR_PROBE
}
