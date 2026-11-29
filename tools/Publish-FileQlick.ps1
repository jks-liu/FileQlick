# Builds the native Windows x64 installer using Inno Setup.
# Usage: .\tools\Publish-FileQlick.ps1 [-CompilerPath <ISCC.exe>]
[CmdletBinding()]
param([string]$CompilerPath)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$artifacts = Join-Path $root 'artifacts'
$output = Join-Path $artifacts 'native-installer-payload'

if (!$CompilerPath) {
    $installed = Get-Command ISCC.exe -CommandType Application -ErrorAction SilentlyContinue
    $locations = @(
        $installed.Source
        (Join-Path ${env:ProgramFiles(x86)} 'Inno Setup 6\ISCC.exe')
        (Join-Path $env:ProgramFiles 'Inno Setup 6\ISCC.exe')
        (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe')
        (Join-Path $artifacts 'build-tools\InnoSetup6\ISCC.exe')
    )
    $CompilerPath = $locations | Where-Object { $_ -and (Test-Path -LiteralPath $_ -PathType Leaf) } |
        Select-Object -First 1
}
if (!$CompilerPath -or !(Test-Path -LiteralPath $CompilerPath -PathType Leaf)) {
    throw 'Install Inno Setup 6.7 or newer, or pass the path to ISCC.exe with -CompilerPath.'
}
$CompilerPath = (Resolve-Path -LiteralPath $CompilerPath).Path
$appVersion = & (Join-Path $PSScriptRoot 'Version-Bump.ps1') current

$cmake = & (Join-Path $PSScriptRoot 'Build-FileQlick.ps1') -Test
& $cmake --install (Join-Path $artifacts 'native-build') --config Release --prefix $output | Out-Host
if ($LASTEXITCODE -ne 0) { throw "CMake install failed with exit code $LASTEXITCODE." }
$definition = Join-Path $PSScriptRoot 'FileQlick.iss'
$compileOutput = Join-Path $artifacts 'installer-build'
& $CompilerPath '/Qp' "/DPublishDir=$output" "/DAppVersion=$appVersion" "/O$compileOutput" $definition
if ($LASTEXITCODE -ne 0) {
    throw "Inno Setup compilation failed with exit code $LASTEXITCODE."
}
$name = "FileQlick-Setup-v${appVersion}-win-x64.exe"
$builtInstaller = Join-Path $compileOutput $name
$builtApplication = Join-Path $output 'FileQlick.exe'
foreach ($binary in @($builtInstaller, $builtApplication)) {
    $actualVersion = [Diagnostics.FileVersionInfo]::GetVersionInfo($binary).ProductVersion.Trim()
    if ($actualVersion -cne $appVersion) {
        throw "Expected product version $appVersion in $binary but got $actualVersion."
    }
}
$package = Join-Path $artifacts $name
Move-Item -LiteralPath $builtInstaller -Destination $package -Force
Write-Output $package
