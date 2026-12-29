# Keep the default build probe-free for Cortex-Debug's preLaunchTask.
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Position=0)][string]$Board,
    [switch]$Rebuild,
    [switch]$Flash
)

if ($Flash) {
    & "$PSScriptRoot\flash.ps1" -Board $Board -Rebuild:$Rebuild
    return
}

. "$PSScriptRoot\tools\toolchain.ps1"
# The S32K396 checkout supplies the SDK and startup for the CMake build.
if ($Board -match '^(BOARD=)?S32K396$') {
    $selected = Resolve-ToolchainBoard $Board -AllowMissingToolchain
    if (!(Test-Path -LiteralPath "$($selected.path)\RTD\BaseNXP\header\S32K39_LPSPI.h")) {
        throw 'Missing S32K396 SDK. Run .\setup.ps1 BOARD=S32K396 first.'
    }
    $gcc = Join-Path $toolRoot 'NXP\gcc-10.2-arm32-eabi-b1728\bin\arm-none-eabi-gcc.exe'
    if (!(Test-Path -LiteralPath $gcc)) {
        $gcc = (Get-Command arm-none-eabi-gcc.exe -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    }
    $out = Join-Path $projectRoot 'build\s32k396'
    & cmake -S "$projectRoot\tools\s32k396" -B $out -G Ninja "-DCMAKE_C_COMPILER=$gcc" `
        "-DS32K396_BOARD_DIR=$($selected.path)" -DCMAKE_BUILD_TYPE=RelWithDebInfo -DS32K396_LAN_FIRMWARE=ON
    if ($LASTEXITCODE -ne 0) { throw 'S32K396 CMake configuration failed.' }
    $argsBuild = @('--build', $out, '--target', 's32k396_lan8651')
    if ($Rebuild) { $argsBuild += '--clean-first' }
    & cmake @argsBuild
    if ($LASTEXITCODE -ne 0) { throw 'S32K396 build failed.' }
    return
}

$selected = Resolve-ToolchainBoard $Board
if ($PSCmdlet.ShouldProcess($selected.name, 'Build firmware')) {
    Invoke-BoardBuild -Selected $selected -Rebuild:$Rebuild
}
