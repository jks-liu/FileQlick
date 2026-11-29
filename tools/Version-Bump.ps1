# Usage: .\tools\Version-Bump.ps1 [patch|minor|major|X.Y.Z|current] [--build|--no-build]
$ErrorActionPreference = 'Stop'

function Read-Version([string]$Value) {
    $parsed = $null
    if ($Value -cnotmatch '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\z' -or
        ![version]::TryParse($Value, [ref]$parsed) -or
        $parsed.Major -gt 65535 -or $parsed.Minor -gt 65535 -or $parsed.Build -gt 65535) {
        throw "Expected X.Y.Z with each component between 0 and 65535: $Value"
    }
    return $parsed
}

$mode = $null
$buildOption = $null
foreach ($argument in $args) {
    if ($argument -ceq '--build' -or $argument -ceq '--no-build') {
        if ($null -ne $buildOption) { throw 'Specify --build or --no-build only once.' }
        $buildOption = $argument
    } else {
        if ($null -ne $mode) { throw 'Specify one of patch, minor, major, X.Y.Z, or current.' }
        $mode = $argument
    }
}
if (!$mode) { $mode = 'patch' }

$path = Join-Path (Split-Path -Parent $PSScriptRoot) 'VERSION'
$original = [System.IO.File]::ReadAllText($path)
$current = Read-Version $original.Trim()
if ($mode -ceq 'current') {
    if ($buildOption -ceq '--build') { throw 'The current command is read-only.' }
    Write-Output $current.ToString()
    return
}

$candidate = switch -CaseSensitive ($mode) {
    'patch' { '{0}.{1}.{2}' -f $current.Major, $current.Minor, ($current.Build + 1) }
    'minor' { '{0}.{1}.0' -f $current.Major, ($current.Minor + 1) }
    'major' { '{0}.0.0' -f ($current.Major + 1) }
    default { $mode }
}
$next = (Read-Version $candidate).ToString()
$updated = $next + [Environment]::NewLine
if ($updated -cne $original) {
    [System.IO.File]::WriteAllText($path, $updated)
}

if ($buildOption -ceq '--build') {
    try {
        & (Join-Path $PSScriptRoot 'Publish-FileQlick.ps1')
    } catch {
        if ($updated -cne $original -and [System.IO.File]::ReadAllText($path) -ceq $updated) {
            [System.IO.File]::WriteAllText($path, $original)
        }
        throw
    }
}
Write-Output "$current -> $next"
