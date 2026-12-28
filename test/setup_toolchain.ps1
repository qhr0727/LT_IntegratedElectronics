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
    if (Test-Path -LiteralPath "$root\board-access") { throw 'Unexpected board access.' }
}

function New-FixturePackage($Name, $File) {
    $folder = "$root\$Name"
    [void][IO.Directory]::CreateDirectory("$folder\bin")
    [IO.File]::WriteAllText("$folder\$File", $Name)
    $archive = "$root\$Name.zip"
    [IO.Compression.ZipFile]::CreateFromDirectory($folder, $archive)
    return @{ name = $Name; files = @($File); sha256 = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() }
}

[void][IO.Directory]::CreateDirectory("$root\tools")
try {
    Copy-Item -LiteralPath "$source\setup.ps1", "$source\build.ps1" -Destination $root
    Copy-Item -LiteralPath "$source\tools\toolchain.ps1" -Destination "$root\tools"
    Set-Content -LiteralPath "$root\tools\boards.ps1" -Value 'New-Item "$PSScriptRoot\..\board-access" -ItemType File; throw "Unexpected board access."'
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
    $offline = @('-Offline', '-PackageDirectory', $root)
    Move-Item -LiteralPath "$root\arm-gcc.zip" -Destination "$root\arm-gcc.hidden"
    Invoke-Fixture 'setup.ps1' (@('-Board','TEST') + $offline)
    if (!(Test-Path "$root\Toolchain\coreutils\bin\make.exe") -or (Test-Path "$root\Toolchain\arm-gcc")) {
        throw 'TEST must install only coreutils.'
    }
    Move-Item -LiteralPath "$root\arm-gcc.hidden" -Destination "$root\arm-gcc.zip"
    Invoke-Fixture 'setup.ps1' (@('BOARD=SR5E1E3') + $offline)
    $gcc = "$root\Toolchain\arm-gcc\bin\arm-none-eabi-gcc.exe"
    if (![IO.File]::Exists($gcc)) { throw 'BOARD=SR5E1E3 did not install GCC.' }
    if (Test-Path -LiteralPath "$root\SR5E1E3") { throw 'Setup unexpectedly created a board directory.' }
    Invoke-Fixture 'build.ps1' @() 'Missing SR5E1E3.*make download BOARD=SR5E1E3'
    [void][IO.Directory]::CreateDirectory("$root\SR5E1E3")
    [IO.File]::WriteAllText("$root\SR5E1E3\Makefile", 'local change')
    Invoke-Fixture 'build.ps1' @() 'Missing SR5E1E3 SDK.*make download BOARD=SR5E1E3'
    Remove-Item -LiteralPath $gcc
    Invoke-Fixture 'setup.ps1' $offline
    if (![IO.File]::Exists($gcc)) { throw 'Default setup did not restore GCC.' }
    if ([IO.File]::ReadAllText("$root\SR5E1E3\Makefile") -ne 'local change') { throw 'Setup modified board files.' }
    Invoke-Fixture 'setup.ps1' (@('-Board','UNKNOWN_BOARD') + $offline) 'No toolchain configured.*UNKNOWN_BOARD.*Available boards.*SR5E1E3'
    # Cache hits must work even if the original ZIPs are no longer present.
    Remove-Item -LiteralPath "$root\coreutils.zip"
    Invoke-Fixture 'setup.ps1' $offline
    [IO.File]::AppendAllText("$root\arm-gcc.zip", 'bad package')
    Remove-Item -LiteralPath $gcc
    Invoke-Fixture 'setup.ps1' $offline 'SHA-256 mismatch'
    if ([IO.File]::Exists($gcc)) { throw 'Installed a damaged package.' }
    Write-Host 'Offline setup regression tests passed.'
} finally {
    if ((Resolve-Path -LiteralPath $root).Path -eq $root) {
        Remove-Item -LiteralPath $root -Recurse -Force
    }
}
