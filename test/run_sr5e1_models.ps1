param(
    [string]$CompilerPath = ""
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $repositoryRoot

if ([string]::IsNullOrWhiteSpace($CompilerPath))
{
    foreach ($candidate in @('zig', 'cc', 'clang', 'gcc'))
    {
        $available = Get-Command $candidate -ErrorAction SilentlyContinue
        if ($null -ne $available)
        {
            $CompilerPath = $available.Source
            break
        }
    }
}

if ([string]::IsNullOrWhiteSpace($CompilerPath) -or -not (Test-Path -LiteralPath $CompilerPath))
{
    $available = Get-Command $CompilerPath -ErrorAction SilentlyContinue
    if ($null -ne $available) { $CompilerPath = $available.Source }
}
if ([string]::IsNullOrWhiteSpace($CompilerPath))
{
    throw 'Pass -CompilerPath with a host C compiler such as Zig, GCC, or Clang.'
}

$compilerName = [System.IO.Path]::GetFileName($CompilerPath).ToLowerInvariant()
$useZig = $compilerName -eq 'zig' -or $compilerName -eq 'zig.exe'
$nativeExtension = if ($env:OS -eq 'Windows_NT') { '.exe' } else { '' }
$buildDirectory = Join-Path $env:TEMP ("sr5e1_models_{0}" -f [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $buildDirectory | Out-Null

function Invoke-SR5E1NativeCompile
{
    param([string[]]$Arguments)

    if ($useZig)
    {
        & $CompilerPath cc @Arguments
    }
    else
    {
        & $CompilerPath @Arguments
    }
    if ($LASTEXITCODE -ne 0) { throw "C compiler failed with exit code $LASTEXITCODE" }
}

function Invoke-SR5E1ModelTest
{
    param(
        [string]$Name,
        [string[]]$Sources,
        [string[]]$Flags
    )

    $executable = Join-Path $buildDirectory ($Name + $nativeExtension)
    $arguments = @('-std=c11', '-Wall', '-Wextra', '-Werror') + $Flags + $Sources + @('-o', $executable)
    Invoke-SR5E1NativeCompile -Arguments $arguments
    & $executable
    if ($LASTEXITCODE -ne 0) { throw "$Name register model failed with exit code $LASTEXITCODE" }
    Write-Host "$Name register model passed"
}

Invoke-SR5E1ModelTest -Name 'sr5e1_uart_port' -Flags @(
    '-Itest/sr5e1_uart_port/model', '-Ibsp/hal/sr5e1', '-Ibsp/hal/include',
    '-Ibsp/board/include', '-Ibsp/board/zfevb_sr5e1e3'
) -Sources @(
    'test/sr5e1_uart_port/test_uart_port.c',
    'bsp/hal/sr5e1/sr5e1_uart_config.c',
    'bsp/hal/sr5e1/sr5e1_uart_manual.c',
    'bsp/hal/sr5e1/sr5e1_uart_poll.c',
    'bsp/hal/sr5e1/sr5e1_uart_transfer.c'
)

Invoke-SR5E1ModelTest -Name 'sr5e1_dma' -Flags @(
    '-DSR5E1_DMA_HOST_MODEL=1', '-Itest/sr5e1_dma/mock', '-Ibsp/hal/sr5e1', '-Ibsp/hal/include'
) -Sources @(
    'bsp/hal/sr5e1/sr5e1_dma.c',
    'test/sr5e1_dma/test_sr5e1_dma.c'
)

Invoke-SR5E1ModelTest -Name 'sr5e1_dma_sdk_dma1' -Flags @(
    '-DSR5E1_DMA_HOST_MODEL=1', '-DSR5E1_DMA1_SDK=1',
    '-Itest/sr5e1_dma/mock', '-Ibsp/hal/sr5e1', '-Ibsp/hal/include'
) -Sources @(
    'bsp/hal/sr5e1/sr5e1_dma.c',
    'test/sr5e1_dma/test_sr5e1_dma.c'
)

$spiFlags = @(
    '-DSR5E1_SPI_HOST_MODEL=1', '-Itest/sr5e1_spi_port/model', '-Ibsp/hal/sr5e1', '-Ibsp/hal/include',
    '-Ibsp/board/include'
)
$spiSources = @(
    'test/sr5e1_spi_port/test_spi_port.c',
    'bsp/hal/sr5e1/sr5e1_spi_config.c',
    'bsp/hal/sr5e1/sr5e1_spi_transfer.c',
    'bsp/hal/sr5e1/sr5e1_spi_irq.c'
)
Invoke-SR5E1ModelTest -Name 'sr5e1_spi_port' -Flags ($spiFlags + '-Ibsp/board/zfevb_sr5e1e3') -Sources $spiSources

$driverFlags = @('-Itest/spi_drivers/model', '-Idrivers/include', '-Ibsp/board/include', '-Ibsp/hal/include')
$driverSources = @('drivers/spi/spi.c', 'drivers/spi/spi_hw.c', 'drivers/spi/spi_callbacks.c')
Invoke-SR5E1ModelTest -Name 'spi_driver' -Flags $driverFlags -Sources ($driverSources + 'test/spi_drivers/test_spi.c')
Invoke-SR5E1ModelTest -Name 'sr5e1_spi_driver' -Flags ($spiFlags + $driverFlags + @(
    '-DSPI_DRIVER_INTEGRATION=1', '-DSR5E1_SPI_CAPACITY=1024', '-DSPI_TRANSFER_CAPACITY=1024'
)) -Sources ($spiSources + $driverSources)

Invoke-SR5E1ModelTest -Name 'sr5e1_gpio_driver' -Flags @(
    '-Itest/gpio_drivers/model', '-Idrivers/include', '-Ibsp/board/include', '-Ibsp/hal/include', '-Ibsp/hal/sr5e1'
) -Sources @(
    'test/gpio_drivers/test_gpio.c', 'drivers/gpio/gpio_hw.c', 'bsp/hal/sr5e1/sr5e1_gpio.c'
)

Invoke-SR5E1ModelTest -Name 'sr5e1_can' -Flags @(
    '-DSR5E1_CAN_REGISTER_MODEL=1', '-Itest/sr5e1_can/mock', '-Ibsp/hal/sr5e1', '-Ibsp/hal/include'
) -Sources @(
    'test/sr5e1_can/register_model_test.c',
    'bsp/hal/sr5e1/sr5e1_can.c',
    'bsp/hal/sr5e1/sr5e1_can_config.c',
    'bsp/hal/sr5e1/sr5e1_can_events.c',
    'bsp/hal/sr5e1/sr5e1_can_frame.c',
    'bsp/hal/sr5e1/sr5e1_can_irq.c',
    'bsp/hal/sr5e1/sr5e1_can_transfer.c'
)
