# Build video/build/vector-probe.dll at the combined repository root first.
param([string]$RackHome = 'D:\Program Files\VCV')
$ErrorActionPreference = 'Stop'
$root = Split-Path (Split-Path $PSScriptRoot)
$session = Join-Path $root ('build\particles-probe-' + [guid]::NewGuid().ToString('N'))
$plugin = Join-Path $session 'plugins-win-x64\SignalCult'
New-Item -ItemType Directory -Path $plugin | Out-Null
Copy-Item "$root/video/build/vector-probe.dll" "$plugin/plugin.dll"
Copy-Item "$root/plugin.json","$root/res" $plugin -Recurse
$version = (Get-Content "$root/plugin.json" -Raw | ConvertFrom-Json).version
@{
    checkUpdates = $false
    showTipsOnLaunch = $false
    preferDarkPanels = $false
    threads = 1
    windowSize = @(1600.0,720.0)
    pixelRatio = 1.0
    autosaveInterval = 0
} | ConvertTo-Json | Set-Content "$session/settings.json" -Encoding ascii

# Private test fixture. The vector test host drives the monitor at ID 5.
$i = 0
$modules = foreach ($name in 'Imprint','Dust','Decay','Corrupt','Monitor','Pattern') {
    $x = @(0,18,36,54,72,96)[$i]
    $i++
    @{id=$i; plugin='SignalCult'; model=$name; version=$version; pos=@($x,0)}
}
$j = 0
$cables = foreach ($wire in @(
    @(6,0,1,0,'#e548d0'), @(2,2,3,0,'#f3374b'), @(2,3,3,1,'#f3374b'),
    @(3,2,4,0,'#f3374b'), @(3,3,4,1,'#f3374b'), @(6,0,4,2,'#e548d0'), @(4,0,5,0,'#e548d0')
)) {
    $j++
    @{id=$j; outputModuleId=$wire[0]; outputId=$wire[1]; inputModuleId=$wire[2]; inputId=$wire[3]; color=$wire[4]}
}
@{version='2.6.6'; modules=$modules; cables=$cables} | ConvertTo-Json -Depth 8 |
    Set-Content "$session/probe.json" -Encoding ascii
$prior = $env:SC_VECTOR_PROBE
try {
    $env:SC_VECTOR_PROBE = 'particles'
    $process = Start-Process -FilePath "$RackHome/Rack.exe" -WorkingDirectory $RackHome -WindowStyle Hidden -PassThru -ArgumentList "-u `"$session`" -s `"$RackHome`" `"$session/probe.json`""
    if (!$process.WaitForExit(60000)) {
        $process.Kill()
        throw "Timed out in $session"
    }
    if ($process.ExitCode -ne 0 -or (Get-Content "$session/vectors.txt" -Tail 1) -ne 'PASS') {
        throw "Panel test failed in $session"
    }
    foreach ($name in 'Imprint','Dust','Decay','Corrupt') {
        foreach ($theme in 'dark','light') {
            $raw = "$session/$name-$theme.rgba"
            if ((Get-Item $raw).Length -ne 540*760*4) { throw "Incomplete capture $raw" }
            magick -size 540x760 -depth 8 "rgba:$raw" -flip "$session/$name-$theme.png"
            if ($LASTEXITCODE) { throw "Capture conversion failed for $raw" }
        }
    }
    Write-Output $session
} finally {
    $env:SC_VECTOR_PROBE = $prior
}
