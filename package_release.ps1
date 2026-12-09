# Bundles the Release build into dist/VImenu-<version>-win64.zip
param(
    [string]$Version = "v1.0.1"
)
$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
$rel  = Join-Path $root "build/Release"
$files = @(
    (Join-Path $rel "VImenuLauncher.exe"),
    (Join-Path $rel "VImenu.asi"),
    (Join-Path $root "README.md"),
    (Join-Path $root "LICENSE"),
    (Join-Path $root "THIRD_PARTY_NOTICES.md")
)
foreach ($f in $files) {
    if (-not (Test-Path $f)) { throw "Missing required file: $f (run the Release build first)" }
}

$dist  = Join-Path $root "dist"
$stage = Join-Path $dist "VImenu"
if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force $stage | Out-Null
Copy-Item $files $stage

$zip = Join-Path $dist "VImenu-$Version-win64.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path (Join-Path $stage "*") -DestinationPath $zip

$hashTargets = @(
    $zip,
    (Join-Path $rel "VImenuLauncher.exe"),
    (Join-Path $rel "VImenu.asi")
)
$sumsPath = Join-Path $dist "SHA256SUMS.txt"
$hashTargets | ForEach-Object {
    "{0}  {1}" -f (Get-FileHash $_ -Algorithm SHA256).Hash.ToLower(), (Split-Path $_ -Leaf)
} | Set-Content -Encoding ascii $sumsPath
Write-Host "Created $zip"
Get-Content $sumsPath | ForEach-Object { Write-Host $_ }
