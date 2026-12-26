param([string]$RackHome = 'D:\Program Files\VCV')
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
$session = Join-Path $root ('build\glsl-tests\' + [guid]::NewGuid().ToString('N'))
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
# The monitor only runs the test driver. No video consumer is connected to Shader Rite.
$modules = @(
    @{id=1;plugin=$manifest.slug;model='ShaderRite';version=$manifest.version;pos=@(200,0);data=@{
        imageCode='void mainImage(out vec4 c,in vec2 p){c=texture(iChannel0,vec2(.5));}'
        cvCode='float mainCV(int ch){return iChannelConnected.x*texture(iImage,vec2(.5)).r;}'
    }},
    @{id=2;plugin=$manifest.slug;model='ColorSource';version=$manifest.version;pos=@(160,0)},
    @{id=5;plugin=$manifest.slug;model='Monitor';version=$manifest.version;pos=@(0,0)}
)
foreach ($bank in 0..3) {
    $modules += @{id=(10+$bank);plugin=$manifest.slug;model='ShaderRiteCV';version=$manifest.version;pos=@((224+16*$bank),0)}
}
$wires = @(
    @{id=1;outputModuleId=2;outputId=0;inputModuleId=1;inputId=0;color='#e548d0'},
    @{id=2;outputModuleId=13;outputId=7;inputModuleId=1;inputId=4;color='#00b56e'}
)
$fixture = Join-Path $session 'probe.json'
@{version='2.6.6';modules=$modules;cables=$wires} | ConvertTo-Json -Depth 10 | Set-Content $fixture -Encoding ascii
$env:SC_VECTOR_PROBE = 'glsl'
try {
    $process = Start-Process -FilePath (Join-Path $RackHome 'Rack.exe') -WorkingDirectory $RackHome -WindowStyle Hidden -PassThru -ArgumentList "-u `"$session`" -s `"$RackHome`" `"$fixture`""
    if (!$process.WaitForExit(60000)) {
        $process.Kill()
        throw 'Shader Rite Rack probe timed out'
    }
    $report = Get-Content (Join-Path $session 'vectors.txt')
    $report
    if ($process.ExitCode -ne 0 -or $report[-1] -ne 'PASS') { throw 'Shader Rite Rack probe failed' }
} finally {
    Remove-Item Env:SC_VECTOR_PROBE
}
