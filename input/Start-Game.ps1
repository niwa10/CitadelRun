$ErrorActionPreference = 'Stop'
try {
    if (@(Get-NetAdapter | Where-Object Status -eq 'Up').Count) {
        throw 'Network connection detected. Game launch cancelled.'
    }
    $game = 'C:\Game'
    New-Item -ItemType Directory -Path $game -Force | Out-Null
    foreach ($name in 'runtime','play-profile','CitadelRun_ThreeOperations.rom','Play-DogfightQ-Fixed.cmd') {
        Copy-Item -LiteralPath (Join-Path $PSScriptRoot $name) -Destination $game -Recurse -Force
    }
    $env:CITADEL_OPENMSX_ROOT = $game
    Set-Location $game
    & .\Play-DogfightQ-Fixed.cmd
} catch {
    Write-Host $_.Exception.Message
    Read-Host 'Press Enter to close'
    exit 1
}
