param([Parameter(Mandatory)][string]$Sdk)
$ErrorActionPreference="Stop"
Set-Location "$PSScriptRoot/.."
New-Item -ItemType Directory -Force build | Out-Null
$flags=@('-std=c++17','-march=nehalem','-D_USE_MATH_DEFINES','-O2',"-I$Sdk/include","-I$Sdk/dep/include")
g++ @flags tools/graph_host.cpp "-L$Sdk" -lRack -lopengl32 -o build/offline_rack.exe
if($LASTEXITCODE){throw 'Graph host build failed'}
make -C .. -j3 "RACK_DIR=$(cygpath -au $Sdk)" "video/build/graph.dll"
if($LASTEXITCODE){throw 'Graph plugin build failed'}
