# Independent test sender only. The production plugin compiles SpoutGL.
$target = Join-Path $PSScriptRoot '../vendor/spout/SpoutLibrary.dll'
if (!(Test-Path -LiteralPath $target)) {
    Invoke-WebRequest -Uri 'https://raw.githubusercontent.com/rewired/signal-cult-video-vcv/c8645fb4c7d641a364e28025115697775666066c/vendor/spout/SpoutLibrary.dll' -OutFile $target
}
if ((Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash -ne 'c76ac3382618cc6d71851a4bc6c8a41768d75d2cd386962fc2e3b901efd0d923') {
    throw 'Spout test fixture checksum mismatch'
}
