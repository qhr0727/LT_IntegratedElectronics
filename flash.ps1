# This is the only PowerShell entry point which writes to the board.
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Position=0)][string]$Board,
    [switch]$Rebuild
)

. "$PSScriptRoot\tools\toolchain.ps1"

function Find-JLinkGDBServer {
    $command = Get-Command JLinkGDBServerCL.exe -CommandType Application -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }

    foreach ($key in 'HKLM:\SOFTWARE\SEGGER\J-Link', 'HKLM:\SOFTWARE\WOW6432Node\SEGGER\J-Link') {
        $dir = Get-ItemPropertyValue -LiteralPath $key -Name InstallPath -ErrorAction SilentlyContinue
        if ($dir -and [IO.File]::Exists("$dir\JLinkGDBServerCL.exe")) {
            return "$dir\JLinkGDBServerCL.exe"
        }
    }
    throw 'Install the SEGGER J-Link Software Pack or add the directory containing JLinkGDBServerCL.exe to PATH.'
}

$selected = Resolve-ToolchainBoard $Board
if ($selected.name -ne 'SR5E1E3') { throw "No J-Link configuration for $($selected.name)." }
$elf = Join-Path $selected.path 'build\sr5e1\Config\core1\Debug\fireware.elf'
if (!$PSCmdlet.ShouldProcess($selected.name, "Build and flash $elf via J-Link GDB Server (JTAG 4000 kHz), verify, reset and run")) {
    return
}

$serverPath = Find-JLinkGDBServer
$gdb = "$toolRoot\arm-gcc\bin\arm-none-eabi-gdb.exe"
$commands = "$PSScriptRoot\tools\segger\scripts\flash.gdb"
Invoke-BoardBuild -Selected $selected -Rebuild:$Rebuild
foreach ($file in $elf, $gdb, $commands) {
    if (![IO.File]::Exists($file)) { throw "Missing file: $file" }
}

$port = 2331
$serverArgs = @('-device', $selected.name, '-if', 'JTAG', '-speed', '4000',
    '-port', $port, '-localhostonly', '1', '-singlerun', '-nogui', '-nosilent', '-vd')
$log = [IO.Path]::GetTempFileName()
$server = $null
try {
    Write-Host "Starting $serverPath for $($selected.name) on 127.0.0.1:$port"
    $server = Start-Process -FilePath $serverPath -ArgumentList $serverArgs -WindowStyle Hidden -PassThru `
        -RedirectStandardOutput $log -RedirectStandardError "$log.err"
    # Windows PowerShell 5.1 needs an open handle to read ExitCode after a fast exit.
    [void]$server.Handle

    # A TCP readiness probe would consume the server's single GDB session.
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while (!(Select-String -LiteralPath $log -SimpleMatch 'Waiting for GDB connection' -Quiet)) {
        if ($server.HasExited) { throw "J-Link GDB Server exited before connecting (exit $($server.ExitCode))." }
        if ($timer.Elapsed.TotalSeconds -ge 20) { throw 'Timed out waiting for J-Link GDB Server.' }
        Start-Sleep -Milliseconds 100
    }
    if ($server.HasExited) { throw 'J-Link GDB Server stopped before download.' }
    & $gdb -nx -batch $elf -ex "target remote 127.0.0.1:$port" -x $commands
    if ($LASTEXITCODE -ne 0) { throw "GDB flash failed (exit $LASTEXITCODE)." }
    if (!$server.WaitForExit(5000)) { throw 'J-Link GDB Server did not exit after download.' }
    if ($server.ExitCode -ne 0) { throw "J-Link GDB Server failed (exit $($server.ExitCode))." }
} finally {
    if ($server) {
        if (!$server.HasExited) { $server.Kill() }
        $server.WaitForExit()
        $server.Dispose()
    }
    Get-Content -LiteralPath $log, "$log.err" -ErrorAction SilentlyContinue | Write-Host
    Remove-Item -LiteralPath $log, "$log.err" -ErrorAction SilentlyContinue
}
Write-Host "[$($selected.name)] Flash verified. Target reset and running."
