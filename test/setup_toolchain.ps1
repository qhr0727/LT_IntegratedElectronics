# Offline regression test. Only the throwaway project below receives dummy executables.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$source = Split-Path -Parent $PSScriptRoot
$root = Join-Path ([IO.Path]::GetTempPath()) ("lt-setup-" + [guid]::NewGuid().ToString('N'))

function Invoke-Fixture([string]$Script, [string[]]$Arguments, [string]$ExpectedError) {
    $ErrorActionPreference = 'Continue' # Capture stderr from expected failures in PowerShell 5.1.
    $output = & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File "$root\$Script" @Arguments 2>&1
    $code = $LASTEXITCODE
    $ErrorActionPreference = 'Stop'
    $message = ($output -join ' ') -replace '\s+', ' '
    if ($ExpectedError) {
        # Native stderr may wrap in the middle of a word on Windows PowerShell.
        if (!$code -or ($message -replace '\s') -notmatch ($ExpectedError -replace '\s')) {
            throw "Expected '$ExpectedError' from $Script. $message"
        }
    } elseif ($code) {
        throw "$Script failed ($code). $message"
    }
}

function New-FixturePackage($Name, $File) {
    $folder = "$root\$Name"
    [void][IO.Directory]::CreateDirectory("$folder\bin")
    [IO.File]::WriteAllText("$folder\$File", $Name)
    $archive = "$root\$Name.zip"
    [IO.Compression.ZipFile]::CreateFromDirectory($folder, $archive)
    return @{ name = $Name; files = @($File); sha256 = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() }
}

function Invoke-LocalGit {
    & git -C "$root\origin" @args
    if ($LASTEXITCODE) { throw "Fixture git failed: $args" }
}

if ($env:GIT_DIR -or $env:GIT_WORK_TREE -or $env:GIT_INDEX_FILE) { throw 'Clear Git directory overrides first.' }
$oldBoard, $oldProtocols = $env:BOARD, $env:GIT_ALLOW_PROTOCOL
[void][IO.Directory]::CreateDirectory("$root\tools")
Push-Location -LiteralPath $root
try {
    $env:BOARD = 'SR5E1E3' # Never a substitute for an explicit argument.
    $env:GIT_ALLOW_PROTOCOL = 'file'
    Copy-Item -LiteralPath "$source\setup.ps1", "$source\build.ps1", "$source\flash.ps1" -Destination $root
    Copy-Item -LiteralPath "$source\tools\toolchain.ps1", "$source\tools\board-config.ps1", "$source\tools\boards.ps1" -Destination "$root\tools"
    # Keep Git entirely local, including when testing the normal (non-Offline) flow.
    [void][IO.Directory]::CreateDirectory("$root\origin\SDK\ZFEVB_SR5E1E3")
    [IO.File]::WriteAllText("$root\origin\Makefile", 'fixture')
    [IO.File]::WriteAllText("$root\origin\SDK\ZFEVB_SR5E1E3\version", '1')
    Invoke-LocalGit init -q
    Invoke-LocalGit symbolic-ref HEAD refs/heads/main
    Invoke-LocalGit add Makefile SDK
    Invoke-LocalGit -c user.name=Test -c user.email=test@example.invalid commit -q --no-gpg-sign -m fixture
    @('TEST', 'SR5E1E3', 'S32K396') | ForEach-Object {
        @{ name = $_; path = $_; url = "$root\origin".Replace('\','/'); branch = 'main'; commit = '' }
    } | ConvertTo-Json | Set-Content -LiteralPath "$root\submodule.json" -Encoding UTF8
    $manifest = @{
        repository = 'example/test'
        tag = 'fixture-v1'
        boards = @{ SR5E1E3 = @('coreutils','arm-gcc'); TEST = @('coreutils') }
        packages = @(
            New-FixturePackage 'coreutils' 'bin/make.exe'
            New-FixturePackage 'arm-gcc' 'bin/arm-none-eabi-gcc.exe'
        )
    }
    $manifest | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath "$root\tools\toolchain.json" -Encoding UTF8
    foreach ($entry in 'setup.ps1', 'build.ps1', 'flash.ps1') {
        $options = @()
        if ($entry -eq 'setup.ps1') { $options += '-Offline' }
        if ($entry -eq 'flash.ps1') { $options += '-WhatIf' }
        Invoke-Fixture $entry $options 'Specify BOARD='
        Invoke-Fixture $entry (@('BOARD=') + $options) 'Specify BOARD='
        Invoke-Fixture $entry (@('-Board','UNKNOWN_BOARD') + $options) 'No board matches'
    }
    if (Test-Path "$root\Toolchain") { throw 'Invalid board arguments must fail before installation.' }
    # A board listed only in submodule.json can be synced without installing tools.
    Invoke-Fixture 'setup.ps1' @('BOARD=S32K396','-Offline') 'setup\.ps1 BOARD=S32K396'
    if (Test-Path "$root\S32K396") { throw 'Offline setup unexpectedly cloned S32K396.' }
    Invoke-Fixture 'setup.ps1' @('BOARD=S32K396')
    if (!(Test-Path "$root\S32K396\.git") -or !(Test-Path "$root\S32K396\Makefile")) {
        throw 'Expected S32K396 sources to be cloned.'
    }
    if ((Test-Path "$root\TEST") -or (Test-Path "$root\SR5E1E3")) { throw 'Expected only S32K396 to be cloned.' }
    Invoke-Fixture 'setup.ps1' @('BOARD=S32K396','-Offline')
    if (Test-Path "$root\Toolchain") { throw 'S32K396 setup must skip toolchain installation.' }
    Invoke-Fixture 'build.ps1' @('BOARD=S32K396') 'Missing S32K396 SDK'
    Invoke-Fixture 'flash.ps1' @('BOARD=S32K396','-WhatIf') 'No toolchain configured'

    $local = @('BOARD=SR5E1E3', '-PackageDirectory', $root)
    $offline = $local + '-Offline'
    Invoke-Fixture 'setup.ps1' ($offline + '-ForceBoard') 'Cannot use -Offline with -ForceBoard'
    Invoke-Fixture 'setup.ps1' @('-Board','TEST','-PackageDirectory',$root)
    if (!(Test-Path "$root\Toolchain\coreutils\bin\make.exe") -or (Test-Path "$root\Toolchain\arm-gcc")) {
        throw 'TEST must install only coreutils.'
    }
    if (!(Test-Path "$root\TEST\.git") -or (Test-Path "$root\SR5E1E3")) { throw 'Expected TEST to be cloned without SR5E1E3.' }
    Invoke-Fixture 'setup.ps1' $offline 'setup\.ps1 BOARD=SR5E1E3'
    if (Test-Path "$root\SR5E1E3") { throw 'Offline setup unexpectedly cloned SR5E1E3.' }
    Invoke-Fixture 'setup.ps1' $local
    $gcc = "$root\Toolchain\arm-gcc\bin\arm-none-eabi-gcc.exe"
    if (![IO.File]::Exists($gcc)) { throw 'BOARD=SR5E1E3 did not install GCC.' }
    Invoke-Fixture 'flash.ps1' @('BOARD=SR5E1E3','-WhatIf')
    Invoke-Fixture 'build.ps1' @('-Board','SR5E1E3','-Flash','-Rebuild','-WhatIf')
    foreach ($part in 'Makefile', 'SDK\ZFEVB_SR5E1E3') {
        $path = "$root\SR5E1E3\$part"
        if ((Resolve-Path -LiteralPath $path).Path -ne $path) { throw "Invalid fixture path: $path" }
        Rename-Item -LiteralPath $path -NewName ((Split-Path -Leaf $path) + '.hidden')
        Invoke-Fixture 'setup.ps1' $offline 'setup\.ps1 BOARD=SR5E1E3'
        Invoke-Fixture 'build.ps1' @('-Board','SR5E1E3') 'setup\.ps1 BOARD=SR5E1E3'
        Rename-Item -LiteralPath "$path.hidden" -NewName (Split-Path -Leaf $path)
    }
    # A local edit must survive both a regular sync and an offline repair.
    [IO.File]::WriteAllText("$root\SR5E1E3\Makefile", 'local change')
    Invoke-Fixture 'setup.ps1' $local
    Remove-Item -LiteralPath $gcc
    Invoke-Fixture 'setup.ps1' $offline
    if (![IO.File]::Exists($gcc)) { throw 'Offline setup did not restore GCC.' }
    if ([IO.File]::ReadAllText("$root\SR5E1E3\Makefile") -ne 'local change') { throw 'Setup modified board files.' }
    # Cache hits must work even if the original ZIPs are no longer present.
    Remove-Item -LiteralPath "$root\coreutils.zip"
    Invoke-Fixture 'setup.ps1' $offline
    [IO.File]::AppendAllText("$root\arm-gcc.zip", 'bad package')
    Remove-Item -LiteralPath $gcc
    Invoke-Fixture 'setup.ps1' $offline 'SHA-256 mismatch'
    if ([IO.File]::Exists($gcc)) { throw 'Installed a damaged package.' }
    Write-Host 'Offline setup regression tests passed.'
} finally {
    Pop-Location
    $env:BOARD, $env:GIT_ALLOW_PROTOCOL = $oldBoard, $oldProtocols
    if ((Resolve-Path -LiteralPath $root).Path -eq $root) {
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
