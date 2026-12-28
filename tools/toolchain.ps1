# Shared by the Windows entry points. Never install into the user's PATH.
$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT') { throw 'This toolchain requires Windows.' }
$projectRoot = Split-Path -Parent $PSScriptRoot
$toolRoot = Join-Path $projectRoot 'Toolchain'
$manifest = Get-Content -Raw -Encoding UTF8 -LiteralPath "$PSScriptRoot\toolchain.json" | ConvertFrom-Json
$required = [ordered]@{
    coreutils = @('bin\make.exe', 'bin\sh.exe', 'bin\mkdir.exe', 'bin\rm.exe', 'bin\grep.exe')
    'arm-gcc' = @('bin\arm-none-eabi-gcc.exe', 'bin\arm-none-eabi-gdb.exe',
                  'bin\arm-none-eabi-objcopy.exe', 'bin\arm-none-eabi-size.exe',
                  'lib\gcc\arm-none-eabi\10.3.1\cc1.exe')
    openocd = @('bin\openocd.exe', 'bin\libusb-1.0.dll', 'bin\libjaylink-0.dll',
                'scripts\board\sr5e1_evb_jlink.cfg', 'scripts\target\sr5e1.cfg')
    svd = @('SR5E1.svd')
}
if ($manifest.repository -notmatch '^[\w.-]+/[\w.-]+$' -or
    $manifest.tag -notmatch '^[\w-][\w.-]*$' -or
    ($manifest.packages.name -join ',') -cne ($required.Keys -join ',')) {
    throw 'Invalid release or package list in tools/toolchain.json.'
}
foreach ($package in $manifest.packages) {
    if ($package.sha256 -notmatch '^[a-f0-9]{64}$') { throw "Invalid SHA-256 for $($package.name)." }
}

function Test-PackageFiles($Package, $Directory) {
    foreach ($file in $required[$Package.name]) {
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

function Invoke-BoardMake([ValidateSet('all','install')]$Target, [switch]$Rebuild) {
    foreach ($package in $manifest.packages) {
        if ($package.name -eq 'svd' -or ($package.name -eq 'openocd' -and $Target -eq 'all')) { continue }
        if (!(Test-InstalledPackage $package)) { throw "Missing or outdated $($package.name). Run .\setup.ps1 first." }
    }
    if (!(Test-Path -LiteralPath "$projectRoot\SR5E1E3\Makefile" -PathType Leaf)) {
        throw 'Missing SR5E1E3. Run .\setup.ps1 first.'
    }
    $previousPath = $env:PATH
    $bin = "$toolRoot\coreutils\bin"
    $gcc = "$toolRoot\arm-gcc\bin"
    $ocd = "$toolRoot\openocd"
    $makeArgs = @($Target, 'BOARD=SR5E1E3', 'PATH_SEPARATOR=;',
        "STELLAR_E_SDK_TOOLCHAIN_PATH=$gcc", "STELLAR_OPENOCD=$ocd",
        "OPENOCD=$ocd\bin\openocd.exe", "OPENOCD_SCRIPTS=$ocd\scripts") -replace '\\','/'
    if ($Rebuild) { $makeArgs += '-B' }
    Push-Location -LiteralPath $projectRoot
    try {
        $env:PATH = "$bin;$gcc;$previousPath"
        & "$bin\make.exe" @makeArgs
        if ($LASTEXITCODE -ne 0) { throw "make $Target failed (exit $LASTEXITCODE)." }
    } finally {
        $env:PATH = $previousPath
        Pop-Location
    }
}
