# Run from the main repository. Board paths are defined in submodule.json.
.DEFAULT_GOAL := all
ifeq ($(OS),Windows_NT)
POWERSHELL ?= powershell.exe
else
POWERSHELL ?= pwsh
endif

# Always require an explicit board, including for source-only downloads.
ifneq ($(origin BOARD),command line)
$(error Specify BOARD=<name> on the command line)
endif

BOARDS = "$(POWERSHELL)" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File tools/boards.ps1 -BoardName "$(BOARD)"

.PHONY: download all install
download:
	@$(BOARDS) -Action Download

all:
	@$(BOARDS) -Action Build -MakeCommand "$(MAKE)"

install:
	@$(BOARDS) -Action Install -MakeCommand "$(MAKE)"
