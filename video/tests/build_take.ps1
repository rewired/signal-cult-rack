param([Parameter(Mandatory)][string]$Sdk,[switch]$Test)
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
New-Item -ItemType Directory -Force build | Out-Null
$flags=@('-DSC_TAKE_LAB','-std=c++17','-I../shared/kit/cpp/include','-march=nehalem','-D_USE_MATH_DEFINES','-O1',"-I$Sdk/include","-I$Sdk/dep/include")
$target="build/TakeLab-plugin.dll"
g++ @flags tests/take_host.cpp "-L$Sdk" -lRack -lopengl32 -o build/take_host.exe
if($LASTEXITCODE){throw 'Host build failed'}
if($Test){
    $target='build/take.dll'
}
make -C .. -j3 "RACK_DIR=$(cygpath -au $Sdk)" "video/$target"
if($LASTEXITCODE){throw 'Plugin build failed'}
