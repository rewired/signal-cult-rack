param([ValidateSet("capture","play","manual")][string]$Mode="capture",[string]$Reference,[int]$UiFps=60)
$ErrorActionPreference="Stop"
Set-Location "$PSScriptRoot/.."
$dir=Join-Path (Get-Location) ("build/qa-"+$Mode+"-"+[Guid]::NewGuid().ToString("N").Substring(0,8))
$plugins="$dir/plugins"
$sc="$plugins/SignalCult"
New-Item -ItemType Directory -Path $sc | Out-Null
$binary=if($Mode -eq "manual"){"build/TakeLab-plugin.dll"}else{"build/take.dll"}
Copy-Item -LiteralPath $binary -Destination "$sc/plugin.dll"
Copy-Item -LiteralPath ../plugin.json,../res -Destination $sc -Recurse
$manifest=Get-Content -LiteralPath "$sc/plugin.json" -Raw | ConvertFrom-Json
$manifest.modules+=@([pscustomobject]@{slug='TakeLab';name='Take Lab';tags=@('Visual')})
$manifest | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath "$sc/plugin.json" -Encoding utf8
foreach($name in 'Inklen-CableColourKey','Stoermelder-P1') {
    Copy-Item -LiteralPath "$env:LOCALAPPDATA/Rack2/plugins-win-x64/$name" -Destination $plugins -Recurse
}
if($Mode -eq "play"){Copy-Item -LiteralPath $Reference -Destination "$dir/reference.sctake"}
@{sampleRate=48000.0;threadCount=4;frameRateLimit=[double]$UiFps;autoCheckUpdates=$false;showTipsOnLaunch=$false;autosaveInterval=2.0;windowSize=@(1280,720)} | ConvertTo-Json | Set-Content "$dir/settings.json" -Encoding utf8
$env:SC_TEST_MODE=$Mode
$patch=(Resolve-Path -LiteralPath "tests/Take Lab.vcv").Path

$env:Path="D:/Program Files/VCV;$env:Path"
if($Mode -eq "manual"){
    Write-Output "Rack user profile: $dir"
    Start-Process -FilePath 'build/take_host.exe' -WorkingDirectory (Get-Location) -ArgumentList "`"D:/Program Files/VCV`" `"$dir`" `"$patch`" manual" -WindowStyle Normal
    return
}
$proc=Start-Process -FilePath 'build/take_host.exe' -WorkingDirectory (Get-Location) -ArgumentList "`"D:/Program Files/VCV`" `"$dir`" `"$patch`" 8" -WindowStyle Hidden -PassThru -RedirectStandardError "$dir/host.log" -RedirectStandardOutput "$dir/out.log"
Write-Output "$dir PID $($proc.Id)"
if(!$proc.WaitForExit(45000)){throw "Timeout in test host"}
Get-Content "$dir/host.log" -Tail 10
Get-Content "$dir/result.txt"
if($proc.ExitCode -ne 0){throw "Test host failed"}
