param([Parameter(Mandatory)][string]$Sdk)
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++17 -O2 -march=nehalem -municode -D_USE_MATH_DEFINES -Isrc "-I$Sdk/include" "-I$Sdk/dep/include" tools/take_render.cpp src/media_ffmpeg.cpp src/shaders.cpp "-L$Sdk" -lRack -lopengl32 -o build/take_render.exe
if($LASTEXITCODE){throw 'Offline renderer build failed'}
