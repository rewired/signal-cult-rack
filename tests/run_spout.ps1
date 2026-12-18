param([Parameter(Mandatory)][string]$Sdk,[Parameter(Mandatory)][string]$Package,[string]$Rack='D:/Program Files/VCV')
$ErrorActionPreference='Stop'
Set-Location "$PSScriptRoot/.."
New-Item -ItemType Directory -Force build | Out-Null
g++ -std=c++17 -march=nehalem -D_USE_MATH_DEFINES "-I$Sdk/include" "-I$Sdk/dep/include" "-L$Sdk" tests/spout_host.cpp -lRack -lopengl32 -o build/spout_host.exe
if($LASTEXITCODE){throw 'Spout test host build failed'}
$env:Path="$Rack;$env:Path"
$dir=Join-Path (Get-Location) ("build/spout-qa-"+[Guid]::NewGuid().ToString("N").Substring(0,8))
$sc="$dir/plugins/SignalCultVideo"
New-Item -ItemType Directory -Path $sc | Out-Null
zstd -q -d $Package -o "$dir/plugin.tar"
if($LASTEXITCODE){throw 'Decompression failed'}
& "$env:SystemRoot/System32/tar.exe" -xf "$dir/plugin.tar" -C "$dir/plugins"
if($LASTEXITCODE){throw 'Extraction failed'}
if((Get-FileHash "$sc/vendor/spout/SpoutLibrary.dll").Hash -ne (Get-FileHash vendor/spout/SpoutLibrary.dll).Hash){throw 'Wrong Spout runtime'}
@{sampleRate=48000.0;threadCount=2;frameRateLimit=60.0;autoCheckUpdates=$false;showTipsOnLaunch=$false;windowSize=@(1280,720)} | ConvertTo-Json | Set-Content "$dir/settings.json" -Encoding utf8
$proc=Start-Process -FilePath 'build/spout_host.exe' -WorkingDirectory (Get-Location) -ArgumentList "`"$Rack`" `"$dir`"" -WindowStyle Hidden -PassThru -RedirectStandardError "$dir/host.log" -RedirectStandardOutput "$dir/out.log"
Write-Output $dir
if(!$proc.WaitForExit(30000)){throw "Timeout in test host"}
Get-Content "$dir/host.log" -Tail 18
if($proc.ExitCode -ne 0){throw "Spout test failed $($proc.ExitCode)"}
