$ErrorActionPreference = 'Stop'
$projectRoot = $PSScriptRoot
$node = Get-Command 'node.exe' -ErrorAction SilentlyContinue
$npm = Get-Command 'npm.cmd' -ErrorAction SilentlyContinue

if (-not $node -or -not $npm) {
    throw 'Node.js/npm were not found on PATH. Install the current Node.js LTS release, reopen PowerShell, then run .\start-frontend.ps1 again.'
}

$viteEntry = Join-Path (Join-Path $projectRoot 'node_modules') 'vite\bin\vite.js'
if (-not (Test-Path -LiteralPath $viteEntry)) {
    Write-Host 'Frontend dependencies are missing; installing from package-lock.json...'
    Push-Location $projectRoot
    try {
        & $npm.Source 'ci'
        if ($LASTEXITCODE -ne 0) { throw "npm ci failed with exit code $LASTEXITCODE." }
    } finally {
        Pop-Location
    }
}

Write-Host 'Starting Vite at http://localhost:5173'
Write-Host 'Keep this terminal open while playing. Press Ctrl+C to stop the frontend.'
Push-Location $projectRoot
try {
    & $npm.Source 'run' 'dev' '--' '--host' '127.0.0.1'
    if ($LASTEXITCODE -ne 0) { throw "Vite exited with code $LASTEXITCODE." }
} finally {
    Pop-Location
}
