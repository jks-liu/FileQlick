# Configure and build the native x64 app. Prints the CMake executable for packaging.
# Usage from PowerShell: .\tools\Build-FileQlick.ps1 [-Test]
[CmdletBinding()]
param([switch]$Test)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'artifacts\native-build'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (!(Test-Path -LiteralPath $vswhere)) { throw 'Install Visual Studio with Desktop development with C++.' }
$instance = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -format json |
    ConvertFrom-Json | Select-Object -First 1
if (!$instance) { throw 'Visual Studio C++ x64 build tools were not found.' }
$vs = $instance.installationPath
$generator = switch (([version]$instance.installationVersion).Major) {
    17 { 'Visual Studio 17 2022' }
    18 { 'Visual Studio 18 2026' }
    default { throw 'Use Visual Studio 2022 or 2026.' }
}

$cmakeCommand = Get-Command cmake.exe -CommandType Application -ErrorAction SilentlyContinue
$cmake = if ($cmakeCommand) { $cmakeCommand.Source } else {
    Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
}
if (!(Test-Path -LiteralPath $cmake)) { throw 'Install CMake 3.25 or newer.' }
$toolchain = if ($env:VCPKG_ROOT) {
    Join-Path $env:VCPKG_ROOT 'scripts\buildsystems\vcpkg.cmake'
} elseif ($env:VCPKG_INSTALLATION_ROOT) {
    Join-Path $env:VCPKG_INSTALLATION_ROOT 'scripts\buildsystems\vcpkg.cmake'
} else {
    Join-Path $vs 'VC\vcpkg\scripts\buildsystems\vcpkg.cmake'
}
if (!(Test-Path -LiteralPath $toolchain)) { throw 'Install vcpkg or set VCPKG_ROOT.' }

# Keep normal compiler output visible while returning the executable path to the packaging script.
& $cmake -S $root -B $build -G $generator -A x64 "-DCMAKE_TOOLCHAIN_FILE=$toolchain" -DVCPKG_TARGET_TRIPLET=x64-windows-static -DBUILD_TESTING=ON | Out-Host
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed with exit code $LASTEXITCODE." }
& $cmake --build $build --config Release --parallel | Out-Host
if ($LASTEXITCODE -ne 0) { throw "CMake build failed with exit code $LASTEXITCODE." }
if ($Test) {
    $ctest = Join-Path (Split-Path -Parent $cmake) 'ctest.exe'
    & $ctest --test-dir $build -C Release --output-on-failure | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "CTest failed with exit code $LASTEXITCODE." }
}
Write-Output $cmake
