# Run from PowerShell with the same MinGW-w64 installation used by CMake.
$ErrorActionPreference = "Stop"
$oldPath = $env:PATH
Push-Location "$PSScriptRoot/../.."
try {
    $env:PATH = "$pwd/build-win/orc-probe/mingw64/bin;$oldPath"
    if ($MyInvocation.ExpectingInput) {
        $input | & .\build-win\inkfuse_runner.exe
    } else {
        & .\build-win\inkfuse_runner.exe
    }
    if ($LASTEXITCODE) { throw "Runner failed ($LASTEXITCODE)" }
} finally {
    $env:PATH = $oldPath
    Pop-Location
}
