# Run from the verified extraction directory supplied by release_delivery.install.
param([Parameter(Mandatory)][ValidatePattern('^2\.\d+\.\d+$')][string]$Version, [switch]$Rehearsal)
$ErrorActionPreference = 'Stop'
if ($Rehearsal) {
    $expected = Join-Path (Get-Location).Path 'profile'
    if ($env:LOCALAPPDATA -ne $expected -or (Get-Item -LiteralPath $expected).Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw 'Rehearsal requires the temporary profile under the extraction folder'
    }
}
$root = Join-Path $env:LOCALAPPDATA 'Rack2'
$plugins = Join-Path $root 'plugins-win-x64'
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$backup = Join-Path $root "Backups/SignalCult-pre-$Version-$stamp"
$stage = Join-Path $root "Backups/SignalCult-stage-$Version-$stamp"
$ready = Join-Path $stage SignalCult
$dest = Join-Path $plugins SignalCult
$table = Get-Content 'windows.json' -Raw | ConvertFrom-Json -AsHashtable

function Assert-RackClosed {
    if (!$Rehearsal -and (Get-Process -Name Rack -ErrorAction SilentlyContinue)) {
        throw 'Close Rack before installing. Run the install command again after saving your work.'
    }
}

function Assert-ReleaseFiles($path) {
    $list = @(Get-ChildItem -LiteralPath $path -File -Recurse -Force)
    if ($list.Count -ne $table.Count) { throw 'File count mismatch' }
    foreach ($f in $list) {
        $rel = [IO.Path]::GetRelativePath($path, $f.FullName).Replace('\','/')
        if ((Get-FileHash -LiteralPath $f.FullName).Hash -ne $table[$rel]) { throw "File mismatch $rel" }
    }
    $m = Get-Content (Join-Path $path plugin.json) -Raw | ConvertFrom-Json
    if ($m.slug -cne 'SignalCult' -or $m.version -ne $Version) { throw 'Plugin metadata mismatch' }
}

Assert-RackClosed
$old = @()
foreach ($slug in 'SignalCult','SignalCultAudio','SignalCultVideo','SignalCultLink','SignalCultRack','DriftLab') {
    $dir = Join-Path $plugins $slug
    if (Test-Path -LiteralPath $dir) {
        if ((Get-Item -LiteralPath $dir).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Junction $dir" }
        $m = Get-Content (Join-Path $dir plugin.json) -Raw | ConvertFrom-Json
        if ($m.slug -cne $slug) { throw "Check $dir" }
        $old += $dir
    }
}
if ($old.Count -eq 1 -and $old[0] -eq $dest -and $m.version -eq $Version) {
    Assert-ReleaseFiles $dest
    "Already installed and verified SignalCult $Version"
    exit 0
}

New-Item -ItemType Directory -Path $backup,$stage | Out-Null
Copy-Item -LiteralPath 'SignalCult' -Destination $ready -Recurse
Assert-ReleaseFiles $ready
Assert-RackClosed
$moved = @()
try {
    foreach ($dir in $old) {
        Move-Item -LiteralPath $dir -Destination $backup
        $moved += $dir
    }
    Move-Item -LiteralPath $ready -Destination $dest
    Assert-ReleaseFiles $dest
} catch {
    if (!(Test-Path -LiteralPath $ready) -and (Test-Path -LiteralPath $dest)) {
        Move-Item -LiteralPath $dest -Destination $ready
    }
    foreach ($dir in $moved) {
        Move-Item -LiteralPath (Join-Path $backup (Split-Path $dir -Leaf)) -Destination $dir
    }
    throw
}
[IO.Directory]::Delete($stage, $false)
"Verified SignalCult $Version at $dest"
"Backup $backup"
