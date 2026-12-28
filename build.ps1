# Build offline. Use -Rebuild after moving the project or changing SDKs.
[CmdletBinding()]
param(
    [Parameter(Position=0)][string]$Board,
    [switch]$Rebuild
)

. "$PSScriptRoot\tools\toolchain.ps1"
$selected = Resolve-ToolchainBoard $Board
Invoke-BoardMake -Selected $selected -Target all -Rebuild:$Rebuild
