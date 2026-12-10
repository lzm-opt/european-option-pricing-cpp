param([string]$BuildDirectory = "build")
$ErrorActionPreference = "Stop"
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    cmake -S . -B $BuildDirectory -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { throw "configure failed" }
    cmake --build $BuildDirectory --config Release --parallel 2
    if ($LASTEXITCODE -ne 0) { throw "build failed" }
    ctest --test-dir $BuildDirectory -C Release --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "tests failed" }
    cmake --build $BuildDirectory --config Release --target run_benchmarks
    if ($LASTEXITCODE -ne 0) { throw "benchmarks failed" }
    cmake --build $BuildDirectory --config Release --target docs
    if ($LASTEXITCODE -ne 0) { throw "documentation failed" }
    Write-Host "build, tests, benchmarks and documentation finished"
}
finally { Pop-Location }
