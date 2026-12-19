param([Parameter(Mandatory)][string]$Sdk,[switch]$Test)
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
New-Item -ItemType Directory -Force build | Out-Null
$flags=@('-DSC_TAKE_LAB','-std=c++17','-Ishared/kit/cpp/include','-march=nehalem','-D_USE_MATH_DEFINES','-O1',"-I$Sdk/include","-I$Sdk/dep/include")
$target="build/TakeLab-plugin.dll"
g++ @flags tests/take_host.cpp "-L$Sdk" -lRack -lopengl32 -o build/take_host.exe
if($LASTEXITCODE){throw 'Host build failed'}
if($Test){
    $flags+='-DSC_TAKE_TEST'
    $target='build/take.dll'
}
g++ @flags -shared -static-libstdc++ src/plugin.cpp src/media_decode.cpp src/media_ffmpeg.cpp src/shaders.cpp "-L$Sdk" -lRack -lopengl32 -lole32 -lwindowscodecs -lmfplat -lmfreadwrite -lmfuuid -luuid -o $target
if($LASTEXITCODE){throw 'Plugin build failed'}
