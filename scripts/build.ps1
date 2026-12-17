$ErrorActionPreference = 'Stop'

$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
if ($userPath) { $env:Path = "$userPath;$env:Path" }
$sdkRoot = [Environment]::GetEnvironmentVariable('VITASDK', 'User')
if (-not $sdkRoot) { $sdkRoot = $env:VITASDK }
if (-not $sdkRoot -or -not (Test-Path (Join-Path $sdkRoot 'share/vita.toolchain.cmake'))) {
    throw 'VITASDK is missing or does not contain share/vita.toolchain.cmake.'
}

$cmakeCommand = Get-Command cmake.exe -ErrorAction Stop
$ninjaCommand = Get-Command ninja.exe -ErrorAction Stop
$makeCommand = Get-Command make.exe -ErrorAction Stop
$gitBash = Join-Path $env:ProgramFiles 'Git\bin\bash.exe'
if (-not (Test-Path $gitBash)) { throw "Git Bash was not found at $gitBash." }

$env:VITASDK = $sdkRoot
$env:ATLAS_MAKE_EXE = $makeCommand.Source
$env:ATLAS_BASH_EXE = $gitBash
$env:Path = "$PSScriptRoot;$sdkRoot\bin;$($env:Path)"

$buildDirectory = Join-Path $projectRoot 'build'
& $cmakeCommand.Source -G Ninja "-DCMAKE_MAKE_PROGRAM=$($ninjaCommand.Source)" `
    "-DCMAKE_TOOLCHAIN_FILE=$sdkRoot\share\vita.toolchain.cmake" `
    -S $projectRoot -B $buildDirectory
if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed.' }

& $cmakeCommand.Source --build $buildDirectory --parallel
if ($LASTEXITCODE -ne 0) { throw 'Atlas Vita build failed.' }

Write-Host "VPK created at $(Join-Path $buildDirectory 'app/AtlasVita.vpk')"
