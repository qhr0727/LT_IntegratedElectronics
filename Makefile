# Run from the main repository. Board paths are defined in submodule.json.
.DEFAULT_GOAL := all
ifeq ($(OS),Windows_NT)
POWERSHELL ?= powershell.exe
else
POWERSHELL ?= pwsh
endif

export BOARD
BOARDS = "$(POWERSHELL)" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File tools/boards.ps1

.PHONY: download all
download:
	@$(BOARDS) -Action Download

all:
	@$(BOARDS) -Action Build -MakeCommand "$(MAKE)"
