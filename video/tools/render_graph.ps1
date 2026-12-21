param([Parameter(Mandatory)][string]$Job,[string]$Patch,[string[]]$Modes=@("capture","1080p","4k"),
    [double]$Seconds=10,[string]$Rack="D:/Program Files/VCV")
$ErrorActionPreference="Stop"
$root=Split-Path $PSScriptRoot
$dir=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Job)
$profile=Join-Path $dir 'rack'
$plugins=Join-Path $profile 'plugins'
$source=Join-Path $dir 'graph.vcv'
if($Patch){
    if(Test-Path -LiteralPath $dir){throw 'Use a new job folder for capture'}
    New-Item -ItemType Directory -Path "$plugins/SignalCultVideo" | Out-Null
    Copy-Item -LiteralPath $Patch -Destination $source
    Copy-Item -LiteralPath "$root/plugin.json","$root/res" -Destination "$plugins/SignalCultVideo" -Recurse
    $models=(Get-Content -LiteralPath $source -Raw | ConvertFrom-Json).modules
    foreach($name in ($models.plugin | Sort-Object -Unique)){
        if($name -in "Core","SignalCultVideo"){continue}
        if($name -notmatch '^[A-Za-z0-9_-]+$'){throw 'Invalid plugin name'}
        Copy-Item -LiteralPath "$env:LOCALAPPDATA/Rack2/plugins-win-x64/$name" -Destination $plugins -Recurse
    }
}
$models=(Get-Content -LiteralPath $source -Raw | ConvertFrom-Json).modules
Copy-Item -LiteralPath "$root/build/graph.dll" -Destination "$plugins/SignalCultVideo/plugin.dll" -Force
$wireCount=(Get-Content -LiteralPath $source -Raw | ConvertFrom-Json).cables.Count
$env:SC_DURATION=$Seconds.ToString([Globalization.CultureInfo]::InvariantCulture)
$env:Path="$Rack;$env:Path"
foreach($mode in $Modes){
    if($mode -notin 'capture','1080p','4k'){throw 'Invalid mode'}
    @{sampleRate=48000.0;threadCount=1;autoCheckUpdates=$false;showTipsOnLaunch=$false;autosaveInterval=0.0;windowSize=@(1280,720)} | ConvertTo-Json | Set-Content "$profile/settings.json" -Encoding utf8
    $argsList=@($Rack,$profile,$source,$mode,$dir,$models.Count,$wireCount) | ForEach-Object {'"'+$_+'"'}
    $proc=Start-Process -FilePath "$root/build/offline_rack.exe" -WorkingDirectory $root -ArgumentList $argsList -WindowStyle Hidden -PassThru -RedirectStandardError "$dir/$mode.err" -RedirectStandardOutput "$dir/$mode.log"
    Write-Output "$dir $mode PID $($proc.Id)"
    $proc.WaitForExit()
    Get-Content "$dir/$mode.log" -Tail 4
    if($proc.ExitCode -ne 0){Get-Content "$dir/$mode.err" -Tail 18;throw "Graph job failed $($proc.ExitCode)"}
}
