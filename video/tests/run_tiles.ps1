# Run after make with the same MinGW toolchain and Rack SDK.
param([Parameter(Mandatory)][string]$Sdk,[string]$Rack='D:/Program Files/VCV')
$ErrorActionPreference='Stop'
$Sdk=(Resolve-Path -LiteralPath $Sdk).Path
Set-Location "$PSScriptRoot/.."
$dir=Join-Path (Get-Location) ("build/tiles-"+[Guid]::NewGuid().ToString("N").Substring(0,8))
$plugin="$dir/plugins/SignalCultVideo"
New-Item -ItemType Directory -Path $plugin | Out-Null
Copy-Item plugin.json,res -Destination $plugin -Recurse
$flags=@('-std=c++17','-I../shared/kit/cpp/include','-march=nehalem','-D_USE_MATH_DEFINES','-O1','-fPIC',"-I$Sdk/include","-I$Sdk/dep/include")
g++ @flags -DSC_TILE_TEST tests/take_host.cpp "-L$Sdk" -lRack -lopengl32 -o "$dir/tile_host.exe"
if($LASTEXITCODE){throw 'Host build failed'}
$objects=@()
if(Test-Path src/sharing_spout.cpp){
    $objects=@('build/src/sharing_spout.cpp.o') + @(Get-ChildItem build/vendor/spout/gl/*.o | Where-Object Name -ne 'SpoutSender.cpp.o' | ForEach-Object FullName)
}else{
    New-Item -ItemType Directory -Force "$plugin/vendor/spout" | Out-Null
    . "$PSScriptRoot/spout_fixture.ps1"
    Copy-Item vendor/spout/SpoutLibrary.dll "$plugin/vendor/spout/"
}
g++ @flags "-Wl,--export-all-symbols" -shared -static-libstdc++ tests/tile_sampler.cpp build/src/media_decode.cpp.o build/src/media_ffmpeg.cpp.o build/src/shaders.cpp.o @objects "-L$Sdk" -lRack -ld3d11 -ldxgi -lgdi32 -lcomctl32 -lversion -lwinmm -luser32 -lshell32 -ladvapi32 -lshlwapi -lpsapi -lopengl32 -lole32 -lwindowscodecs -lmfplat -lmfreadwrite -lmfuuid -luuid -o "$plugin/plugin.dll"
if($LASTEXITCODE){throw 'Plugin build failed'}
@{sampleRate=48000.0;threadCount=1;autoCheckUpdates=$false;showTipsOnLaunch=$false;windowSize=@(1280,720)} | ConvertTo-Json | Set-Content "$dir/settings.json"
$env:Path="$Rack;$env:Path"
$proc=Start-Process -FilePath "$dir/tile_host.exe" -WindowStyle Hidden -ArgumentList "`"$Rack`" `"$dir`" skip 0" -PassThru -RedirectStandardError "$dir/err.log" -RedirectStandardOutput "$dir/out.log"
if(!$proc.WaitForExit(60000)){throw "Timeout in $dir"}
if($proc.ExitCode -ne 0){throw "Check $dir/tiles.txt and $dir/err.log"}
Get-Content "$dir/tiles.txt"
