# Reproducible research pipeline (Windows / PowerShell): build, run the
# parameter study, render figures.
#
# Requires a C++20 toolchain, CMake, and Python 3 (standard library only) on PATH.
$ErrorActionPreference = "Stop"

$root = Split-Path -Parent $PSScriptRoot
Push-Location -LiteralPath $root
try {
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed with exit code $LASTEXITCODE." }

    cmake --build build --config Release --target lob_param_study
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed with exit code $LASTEXITCODE." }

    $study = "$root\build\examples\lob_param_study.exe"
    if (Select-String -LiteralPath "build\CMakeCache.txt" -Pattern '^CMAKE_CONFIGURATION_TYPES:[^=]+=.' -Quiet) {
        $study = "$root\build\examples\Release\lob_param_study.exe"
    }
    if (-not (Test-Path -LiteralPath $study -PathType Leaf)) { throw "Missing study executable at $study." }

    New-Item -ItemType Directory -Force "results" | Out-Null
    Set-Location -LiteralPath "$root\results"
    & $study
    if ($LASTEXITCODE -ne 0) { throw "Parameter study failed with exit code $LASTEXITCODE." }

    Set-Location -LiteralPath $root
    python "$root\viz\plot_study.py" --runs "$root\results\study_runs.csv" --outdir "$root\docs\figures"
    if ($LASTEXITCODE -ne 0) { throw "Plotting failed with exit code $LASTEXITCODE." }
} finally {
    Pop-Location
}

Write-Host "Done. Study data in results/, figures in docs/figures/."
