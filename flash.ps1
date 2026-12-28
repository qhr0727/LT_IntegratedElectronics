# This is the only PowerShell entry point which writes to the board.
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Position=0)][string]$Board,
    [switch]$Rebuild
)

. "$PSScriptRoot\tools\toolchain.ps1"
$selected = Resolve-ToolchainBoard $Board
if ($PSCmdlet.ShouldProcess($selected.name, 'Build, program Flash, verify and reset')) {
    Invoke-BoardMake -Selected $selected -Target install -Rebuild:$Rebuild
}
