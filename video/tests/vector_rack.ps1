param(
    [string]$RackHome = 'D:\Program Files\VCV',
    [switch]$Text,
    [switch]$Ascend,
    [switch]$Layout213,
    [switch]$Interactive
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
# The Ascend probe uses the combined DLL from the root Makefile.
$component = $root
if ($Ascend) { $root = Split-Path $component }
$session = Join-Path $root ('build\vector-tests\' + [guid]::NewGuid().ToString('N'))
$manifest = Get-Content (Join-Path $root 'plugin.json') -Raw | ConvertFrom-Json
$plugin = Join-Path $session ('plugins-win-x64\' + $manifest.slug)
New-Item -ItemType Directory -Path $plugin | Out-Null
Write-Output $session
$binary = if ($Interactive) {'plugin.dll'} elseif ($Ascend) {'video\build\vector-probe.dll'} else {'build\vector-probe.dll'}
Copy-Item -LiteralPath (Join-Path $root $binary) -Destination (Join-Path $plugin 'plugin.dll')
foreach ($item in 'plugin.json','res') {
    Copy-Item -LiteralPath (Join-Path $root $item) -Destination $plugin -Recurse
}
Set-Content (Join-Path $session 'settings.json') '{"checkUpdates":false,"autosaveInterval":0,"showTipsOnLaunch":false,"preferDarkPanels":true,"threads":1,"windowSize":[1460.0,720.0],"pixelRatio":1.0}' -Encoding ascii
$models = 'VectorShape','VectorArray','VectorTransform','VectorRender','Monitor','VectorText'
$modules = foreach ($i in 0..5) {
    $x = if ($i -eq 5) {84} elseif ($i -eq 4 -and !$Layout213) {52} else {$i*12}
    @{id=$i+1;plugin=$manifest.slug;model=$models[$i];version=$manifest.version;pos=@($x,0)}
}
$inputs = 6,6,5,0
if ($Layout213) {
    $inputs[2] = 4
    $modules[0].version = $modules[3].version = '2.1.3'
    $modules[0].params = @(@{id=4;value=0.44})
    $modules[3].params = @(@{id=7;value=-0.75})
}
$wires = foreach ($i in 0..3) {
    $color = if ($i -eq 3) {'#e548d0'} else {'#24d9dc'}
    @{id=$i+1;outputModuleId=$i+1;outputId=0;inputModuleId=$i+2;inputId=$inputs[$i];color=$color}
}
if ($Text) {
    # Use the same private fixture for visual inspection and automated patch loading.
    $modules = $modules[5,2,3,4]
    $modules[0].pos = @(0,0)
    $modules[0].data = @{text="SIGNAL CULT";groupBy=1;align=1;vertical=1}
    $wires = $wires[1,2,3]
    $wires[0].outputModuleId = 6
}
if ($Ascend) {
    $modules = $modules[0,4]
    $modules[0].model = 'Ascend'
    $modules[1].pos = @(28,0)
    $wires = @(@{id=1;outputModuleId=1;outputId=0;inputModuleId=5;inputId=0;color='#e548d0'})
}
$fixture = Join-Path $session 'probe.json'
@{version='2.6.6';modules=$modules;cables=$wires} | ConvertTo-Json -Depth 6 | Set-Content $fixture -Encoding ascii
if ($Interactive) {
    Start-Process -FilePath (Join-Path $RackHome 'Rack.exe') -WorkingDirectory $RackHome -ArgumentList "-u `"$session`" -s `"$RackHome`" `"$fixture`""
    return
}
$env:SC_VECTOR_PROBE = if ($Ascend) {'ascend'} elseif ($Text) {'text'} elseif ($Layout213) {'2.1.3'} else {'1'}
try {
    $process = Start-Process -FilePath (Join-Path $RackHome 'Rack.exe') -WorkingDirectory $RackHome -WindowStyle Hidden -PassThru -ArgumentList "-u `"$session`" -s `"$RackHome`" `"$fixture`""
    if (!$process.WaitForExit(45000)) {
        $process.Kill()
        throw 'Vector probe timed out'
    }
    $report = Get-Content (Join-Path $session 'vectors.txt')
    $report
    if ($process.ExitCode -ne 0 -or $report[-1] -ne 'PASS') { throw 'Vector probe failed' }
    if ($Text -or $Ascend) {return}
    if ((Get-FileHash (Join-Path $session 'dark.rgba')).Hash -ne (Get-FileHash (Join-Path $session 'light.rgba')).Hash) {
        throw 'Edit mode or theme affected video pixels'
    }
} finally {
    Remove-Item Env:SC_VECTOR_PROBE
}
