param([string]$CompilerPath = "")

$ErrorActionPreference = 'Stop'
if (!$CompilerPath) {
    $compiler = Get-Command zig, cc, clang, gcc -ErrorAction SilentlyContinue | Select-Object -First 1
    if (!$compiler) { throw 'Specify a host compiler with -CompilerPath.' }
    $CompilerPath = $compiler.Source
}
$compiler = (Get-Command $CompilerPath -ErrorAction Stop).Source
$arguments = @()
if ([System.IO.Path]::GetFileNameWithoutExtension($compiler) -eq 'zig') { $arguments += 'cc' }
$exe = Join-Path ([System.IO.Path]::GetTempPath()) ("spi_drivers_" + [guid]::NewGuid().ToString('N') + '.exe')
Push-Location -LiteralPath (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
try {
    $arguments += @(
        '-std=c11', '-Wall', '-Wextra', '-Werror',
        '-Itest/spi_drivers/model', '-Ibsp/board/include', '-Ibsp/hal/include', '-Idrivers/include',
        'drivers/spi/spi.c', 'drivers/spi/spi_hw.c', 'drivers/spi/spi_callbacks.c',
        'test/spi_drivers/test_spi.c', '-o', $exe
    )
    & $compiler @arguments
    if ($LASTEXITCODE -ne 0) { throw 'SPI driver test compilation failed.' }
    & $exe
    if ($LASTEXITCODE -ne 0) { throw 'SPI driver test failed.' }
} finally {
    Pop-Location
    if (Test-Path -LiteralPath $exe) { Remove-Item -LiteralPath $exe }
}
