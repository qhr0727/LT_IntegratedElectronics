# A command file stops at the first error, so a failed load cannot reach go.
set remotetimeout 60
monitor halt
monitor reset
load
monitor reset
monitor go
disconnect
