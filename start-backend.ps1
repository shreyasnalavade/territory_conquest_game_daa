$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot
$buildDir = Join-Path $projectRoot 'build'
$cmake = Get-Command 'cmake.exe' -ErrorAction SilentlyContinue
$serverPath = $null

if ($cmake) {
    Write-Host "Using CMake: $($cmake.Source)"
    & $cmake.Source -S $projectRoot -B $buildDir -DCMAKE_BUILD_TYPE=Release
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed with exit code $LASTEXITCODE." }

    & $cmake.Source --build $buildDir --config Release --target territory_server
    if ($LASTEXITCODE -ne 0) { throw "C++ backend build failed with exit code $LASTEXITCODE." }

    $candidates = @(
        (Join-Path $buildDir 'territory_server.exe'),
        (Join-Path (Join-Path $buildDir 'Release') 'territory_server.exe')
    )
    $serverPath = $candidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if (-not $serverPath) { throw "CMake completed but territory_server.exe was not found under '$buildDir'." }
} else {
    $compiler = Get-Command 'g++.exe' -ErrorAction SilentlyContinue
    if (-not $compiler) {
        throw 'CMake and MinGW g++ are not available. Install CMake and a C++14 compiler, reopen PowerShell, then run .\start-backend.ps1 again.'
    }

    Write-Warning 'CMake is not installed. Building the C++ game with the included single-thread Windows HTTP fallback using MinGW g++.'
    $serverPath = Join-Path (Join-Path $projectRoot 'backend') 'territory_server.exe'
    $gameSource = Join-Path (Join-Path $projectRoot 'backend') 'game.cpp'
    $serverSource = Join-Path (Join-Path $projectRoot 'backend') 'main_fallback.cpp'
    & $compiler.Source '-std=c++14' '-O2' $gameSource $serverSource '-lws2_32' '-o' $serverPath
    if ($LASTEXITCODE -ne 0) { throw "MinGW backend build failed with exit code $LASTEXITCODE." }
    if (-not (Test-Path -LiteralPath $serverPath)) { throw "Compiler returned success, but '$serverPath' was not created." }
}

Write-Host "Starting Territory Conquest C++ API on http://127.0.0.1:8080"
Write-Host 'Keep this terminal open while playing. Press Ctrl+C to stop the backend.'
& $serverPath '8080'
if ($LASTEXITCODE -ne 0) {
    throw "Backend exited with code $LASTEXITCODE. Check whether port 8080 is already in use."
}
