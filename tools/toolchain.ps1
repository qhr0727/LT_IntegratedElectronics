# Shared by the Windows entry points. No persistent PATH changes.
$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT') { throw 'This toolchain requires Windows.' }
. "$PSScriptRoot\board-config.ps1"
$projectRoot = Split-Path -Parent $PSScriptRoot
$toolRoot = Join-Path $projectRoot 'Toolchain'
$manifest = Get-Content -Raw -Encoding UTF8 -LiteralPath "$PSScriptRoot\toolchain.json" | ConvertFrom-Json
if ($manifest.repository -notmatch '^[\w.-]+/[\w.-]+$' -or
    $manifest.tag -notmatch '^[\w-][\w.-]*$' -or !$manifest.boards) {
    throw 'Invalid release or board list in tools/toolchain.json.'
}

function Get-BoardPackages([string]$Board) {
    $boards = $manifest.boards.PSObject.Properties
    if (!$boards[$Board]) { return }
    $names = $boards[$Board].Value
    if ($names -isnot [array] -or $names[0] -ne 'coreutils' -or
        @($names | Select-Object -Unique).Count -ne $names.Count) {
        throw "Check the package list for $Board in tools/toolchain.json. Put coreutils first and list each package once."
    }
    foreach ($name in $names) {
        $matchesForName = @($manifest.packages | Where-Object { $_.name -ceq $name })
        $package = $matchesForName[0]
        if ($name -notmatch '^[a-z0-9][a-z0-9_-]*$' -or $matchesForName.Count -ne 1 -or
            $package.sha256 -notmatch '^[a-f0-9]{64}$' -or !$package.files) {
            throw "Invalid or missing '$name' package for $Board in tools/toolchain.json."
        }
        $package
    }
}

function Resolve-ToolchainBoard([string]$Selection, [switch]$AllowMissingToolchain) {
    # Explicit validation avoids a mandatory-parameter prompt in interactive shells.
    $name = $Selection -replace '^BOARD=', ''
    if ([string]::IsNullOrWhiteSpace($name)) {
        throw 'Specify BOARD=<name> on the command line. No board is selected by default.'
    }
    $config = Get-BoardConfig $name
    $packages = @(Get-BoardPackages $config.name)
    if (!$packages.Count -and !$AllowMissingToolchain) {
        throw "No toolchain configured for '$name'. Available boards: $($manifest.boards.PSObject.Properties.Name -join ', ')."
    }
    [pscustomobject]@{
        name = $config.name
        path = Join-Path $projectRoot $config.path
        packages = $packages
    }
}

function Assert-BoardSource($Selected) {
    $name = $Selected.name
    if (!(Test-Path -LiteralPath "$($Selected.path)\Makefile" -PathType Leaf)) {
        throw "Missing $name. Run .\setup.ps1 BOARD=$name online first."
    }
    if ($name -eq 'SR5E1E3' -and
        !(Test-Path -LiteralPath "$($Selected.path)\SDK\ZFEVB_SR5E1E3" -PathType Container)) {
        throw "Missing $name SDK. Check the board checkout with .\setup.ps1 BOARD=$name."
    }
}

function Test-PackageFiles($Package, $Directory) {
    foreach ($file in $Package.files) {
        if (![IO.File]::Exists((Join-Path $Directory $file))) { return $false }
    }
    return $true
}

function Test-InstalledPackage($Package) {
    $dir = Join-Path $toolRoot $Package.name
    $marker = Join-Path $dir '.installed-sha256'
    return [IO.File]::Exists($marker) -and [IO.File]::ReadAllText($marker).Trim() -eq $Package.sha256 -and
        (Test-PackageFiles $Package $dir)
}

function Invoke-BoardMake($Selected, [ValidateSet('all','install')]$Target, [switch]$Rebuild) {
    $name = $Selected.name
    Assert-BoardSource $Selected
    foreach ($package in $Selected.packages) {
        if ($package.name -eq 'svd' -or ($package.name -eq 'openocd' -and $Target -eq 'all')) { continue }
        if (!(Test-InstalledPackage $package)) { throw "Missing or outdated $($package.name). Run .\setup.ps1 BOARD=$name first." }
    }
    $previousPath = $env:PATH
    $bin = "$toolRoot\coreutils\bin"
    $paths = @($bin)
    $makeArgs = @($Target, "BOARD=$name")
    if ($name -eq 'SR5E1E3') {
        $gcc = "$toolRoot\arm-gcc\bin"
        $ocd = "$toolRoot\openocd"
        $paths += $gcc
        $makeArgs += @('PATH_SEPARATOR=;',
            "STELLAR_E_SDK_TOOLCHAIN_PATH=$gcc", "STELLAR_OPENOCD=$ocd",
            "OPENOCD=$ocd\bin\openocd.exe", "OPENOCD_SCRIPTS=$ocd\scripts") -replace '\\','/'
    }
    if ($Rebuild) { $makeArgs += '-B' }
    Push-Location -LiteralPath $projectRoot
    try {
        $env:PATH = ($paths + $previousPath) -join ';'
        & "$bin\make.exe" @makeArgs
        if ($LASTEXITCODE -ne 0) { throw "make $Target failed (exit $LASTEXITCODE)." }
    } finally {
        $env:PATH = $previousPath
        Pop-Location
    }
}
