param(
    [ValidateSet('smoke','contacts','full','performance')][string]$Profile = 'smoke',
    [string]$Exe = (Join-Path $PSScriptRoot 'out/build/gfx-research-shadow-dynamic-bias.exe'),
    [string]$Results = ''
)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $Exe -PathType Leaf)) { throw "Build the application first or provide -Exe with the executable path." }
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if (-not $Results) { $Results = Join-Path $PSScriptRoot ('results/surface-' + $Profile + '-' + (Get-Date -Format 'yyyyMMdd-HHmmss')) }
$Results = [System.IO.Path]::GetFullPath($Results)
& $Exe "--raster-study=surface-$Profile" --results $Results
if ($LASTEXITCODE -ne 0) { throw "Experiment failed with exit code $LASTEXITCODE. Inspect $Results." }
python (Join-Path $PSScriptRoot 'tests/surface_report.py') $Results
if ($LASTEXITCODE -ne 0) { throw 'Report validation failed.' }
$Archive = "$Results.zip"
Compress-Archive -Path (Join-Path $Results '*') -DestinationPath $Archive -Force
Write-Host "Results archive: $Archive"
