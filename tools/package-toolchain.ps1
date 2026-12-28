# Maintainer only. Create release assets locally, without publishing them.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$StudioRoot,
    [ValidatePattern('^[a-zA-Z0-9][a-zA-Z0-9._-]*[a-zA-Z0-9_-]$')]
    [string]$Tag = 'toolchain-win-v1'
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$studio = (Get-Item -LiteralPath $StudioRoot).FullName
$tools = Join-Path $studio 'SDKS\TOOLS-1.4.0'
$output = Join-Path (Split-Path -Parent $PSScriptRoot) "Toolchain\release\$Tag"
# Keep the board selections and required files in sync with setup.ps1.
$manifest = Get-Content -Raw -Encoding UTF8 -LiteralPath "$PSScriptRoot\toolchain.json" | ConvertFrom-Json
$manifest.tag = $Tag

function New-ToolchainArchive([string]$Name, [string]$Root, [string[]]$Include) {
    Write-Host "Packaging $Name.zip ..."
    $paths = foreach ($item in $Include) {
        $source = Get-Item -LiteralPath (Join-Path $Root $item)
        if ($source.PSIsContainer) {
            [IO.Directory]::GetFiles($source.FullName, '*', [IO.SearchOption]::AllDirectories)
        } else {
            $source.FullName
        }
    }
    # Stable entry order, original file timestamps and portable ZIP separators.
    [Array]::Sort($paths, [StringComparer]::Ordinal)
    $destination = Join-Path $output "$Name.zip"
    $archive = [IO.Compression.ZipFile]::Open($destination, [IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($path in $paths) {
            $entry = $path.Substring($Root.Length + 1).Replace('\', '/')
            if ($Name -eq 'svd') { $entry = [IO.Path]::GetFileName($entry) }
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $path, $entry)
        }
    } finally {
        $archive.Dispose()
    }
    $package = $manifest.packages | Where-Object { $_.name -ceq $Name }
    if (!$package) { throw "Missing package definition for $Name in tools/toolchain.json." }
    $package.sha256 = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
}

if ((Test-Path -LiteralPath $output) -and (Get-ChildItem -LiteralPath $output -Force)) {
    throw "Release directory already exists: $output. Choose a new tag to avoid overwriting assets."
}
[void][IO.Directory]::CreateDirectory($output)
New-ToolchainArchive 'coreutils' "$tools\HostTools\CoreUtils" @('.')
New-ToolchainArchive 'arm-gcc' "$tools\Toolchain\ARM\MINGW64_NT\10.3-2021.10" @('.')
New-ToolchainArchive 'openocd' "$studio\openocd" @('bin', 'scripts', 'GPL_v2.txt')
New-ToolchainArchive 'svd' $studio @('SVDs\SR5E1.svd', 'licenses\SLA0098.pdf')
$json = $manifest | ConvertTo-Json -Depth 6
[IO.File]::WriteAllText((Join-Path $output 'toolchain.json'), $json + [Environment]::NewLine)
Write-Host "Ready for review: $output"
