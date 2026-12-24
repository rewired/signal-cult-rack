[CmdletBinding(DefaultParameterSetName='Export')]
param(
    [Parameter(Mandatory)][string]$Sdk,
    [Parameter(Mandatory,ParameterSetName='Export')][string]$Take,
    [Parameter(Mandatory,ParameterSetName='Legacy')][switch]$LegacyVideo,
    [string]$Rack="D:/Program Files/VCV",
    [ValidateSet('1080p','4k','alpha')][string]$Mode='1080p',
    [string]$Reference
)
# PowerShell 7 with MinGW, FFmpeg and ffprobe on PATH.
$ErrorActionPreference="Stop"
if(!$LegacyVideo){$Take=(Resolve-Path -LiteralPath $Take).Path}
$Sdk=(Resolve-Path -LiteralPath $Sdk).Path
if($Reference){$Reference=(Resolve-Path -LiteralPath $Reference).Path}
Set-Location "$PSScriptRoot/.."
New-Item -ItemType Directory -Force build | Out-Null
$flags=@('-std=c++17','-I../shared/kit/cpp/include','-march=nehalem','-D_USE_MATH_DEFINES','-O2',"-I$sdk/include","-I$sdk/dep/include")
g++ @flags tests/take_host.cpp "-L$sdk" -lRack -lopengl32 -o build/perf_host.exe
if($LASTEXITCODE){throw 'Host build failed'}
make -C .. -j3 "RACK_DIR=$(cygpath -au $Sdk)" "video/build/qaVideo.dll"
if($LASTEXITCODE){throw 'Plugin build failed'}
$env:Path="$Rack;$env:Path"
$env:SC_UHD=if($Mode -eq '4k'){'1'}else{$null}
$env:SC_ALPHA=if($Mode -eq 'alpha'){'1'}else{$null}
$dir=Join-Path (Get-Location) ("build/bench-qaVideo-"+[Guid]::NewGuid().ToString("N").Substring(0,6))
$plugins="$dir/plugins"
$sc="$plugins/SignalCult"
New-Item -ItemType Directory -Path $sc | Out-Null
Copy-Item build/qaVideo.dll "$sc/plugin.dll"
Copy-Item ../plugin.json,../res -Destination $sc -Recurse
foreach($name in 'Inklen-CableColourKey','Stoermelder-P1') {Copy-Item -LiteralPath "$env:LOCALAPPDATA/Rack2/plugins-win-x64/$name" -Destination $plugins -Recurse}
if(!$LegacyVideo){Copy-Item -LiteralPath $Take -Destination "$dir/fixture.sctake"}
@{sampleRate=48000.0;threadCount=2;frameRateLimit=60.0;autoCheckUpdates=$false;showTipsOnLaunch=$false;windowSize=@(1280,720)} | ConvertTo-Json | Set-Content "$dir/settings.json"
if(!$LegacyVideo){
    foreach($bits in 8,10){
     $fmt=if($bits -eq 8){"yuv420p"}else{"yuv420p10le"}
     ffmpeg -v error -f lavfi -i "nullsrc=s=64x32:r=24,format=$fmt,geq=lum='if(lt(Y,H/2),63,32)*$($bits -eq 8 ? 1 : 4)':cb='if(lt(Y,H/2),102,240)*$($bits -eq 8 ? 1 : 4)':cr='if(lt(Y,H/2),240,118)*$($bits -eq 8 ? 1 : 4)',setparams=range=limited:colorspace=bt709" -frames:v 8 -colorspace bt709 -color_range tv -chroma_sample_location left -c:v ffv1 "$dir/colors$bits.mkv"
     if($LASTEXITCODE){throw 'Color fixture failed'}
    }
    ffmpeg -v error -f lavfi -i "testsrc2=s=1920x1080:r=24,format=yuv420p10le" -frames:v 2 -c:v ffv1 "$dir/high.mkv"
    if($LASTEXITCODE){throw 'High-depth fixture failed'}
}
$patch=(Resolve-Path 'Format Master.vcv').Path
$dir
$priorLegacy=$env:SC_TEST_LEGACY_VIDEO
try {
    $env:SC_TEST_LEGACY_VIDEO=if($LegacyVideo){'1'}else{$null}
    $proc=Start-Process -FilePath 'build/perf_host.exe' -WorkingDirectory (Get-Location) -ArgumentList "`"$Rack`" `"$dir`" `"$patch`" manual" -WindowStyle Hidden -PassThru -RedirectStandardError "$dir/host.log" -RedirectStandardOutput "$dir/out.log"
} finally {
    $env:SC_TEST_LEGACY_VIDEO=$priorLegacy
}
if(!$proc.WaitForExit(600000)){$proc.Kill(); throw "Timeout in test host"}
Get-Content "$dir/host.log" -Tail 6
Get-Content "$dir/perf.txt"
$success=if($LegacyVideo){'PASS legacy video regressions'}else{'PASS cancellation'}
if($proc.ExitCode -ne 0 -or !(Select-String -Quiet -Path "$dir/perf.txt" -Pattern $success)){throw 'GPU validation failed'}
if($LegacyVideo){return}
function Get-StreamHashes([string]$Path){
    $hashes=ffmpeg -v error -xerror -i $Path -map 0:v -map 0:a -f streamhash -hash sha256 -
    if($LASTEXITCODE -or $hashes.Count -ne 2){throw 'Decode failed'}
    return $hashes
}
$result=Get-StreamHashes "$dir/render.mkv"
$result
if($Reference -and (Compare-Object $result (Get-StreamHashes $Reference))){throw 'Decoded streams differ'}
