param([Parameter(Mandatory)][string]$Sdk)
$ErrorActionPreference="Stop"
Set-Location "$PSScriptRoot/.."
New-Item -ItemType Directory -Force build | Out-Null
$flags=@('-std=c++17','-march=nehalem','-D_USE_MATH_DEFINES','-O2',"-I$Sdk/include","-I$Sdk/dep/include")
g++ @flags tools/graph_host.cpp "-L$Sdk" -lRack -lopengl32 -o build/offline_rack.exe
if($LASTEXITCODE){throw 'Graph host build failed'}
g++ @flags -shared -static-libstdc++ tools/graph_plugin.cpp src/media_decode.cpp src/media_ffmpeg.cpp src/shaders.cpp "-L$Sdk" -lRack -lopengl32 -lole32 -lwindowscodecs -lmfplat -lmfreadwrite -lmfuuid -luuid -o build/graph.dll
if($LASTEXITCODE){throw 'Graph plugin build failed'}
