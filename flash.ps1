# This is the only PowerShell entry point which writes to the board.
[CmdletBinding(SupportsShouldProcess)]
param([switch]$Rebuild)

. "$PSScriptRoot\tools\toolchain.ps1"
if ($PSCmdlet.ShouldProcess('SR5E1E3 via J-Link (JTAG)', 'Build, program Flash, verify and reset')) {
    Invoke-BoardMake -Target install -Rebuild:$Rebuild
}
