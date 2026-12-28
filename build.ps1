# Build offline. Use -Rebuild after moving the project or changing SDKs.
[CmdletBinding()]
param([switch]$Rebuild)

. "$PSScriptRoot\tools\toolchain.ps1"
Invoke-BoardMake -Target all -Rebuild:$Rebuild
