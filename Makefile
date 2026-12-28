# Run from the main repository. Board paths are defined in submodule.json.
.DEFAULT_GOAL := all
ifeq ($(OS),Windows_NT)
POWERSHELL ?= powershell.exe
else
POWERSHELL ?= pwsh
endif

export BOARD
BOARDS = "$(POWERSHELL)" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File tools/boards.ps1

# Only an explicit command-line FORCE=1 may discard local changes.
override DOWNLOAD_OPTIONS :=
ifeq ($(origin FORCE):$(FORCE),command line:1)
override DOWNLOAD_OPTIONS := -Force
endif

.PHONY: download all install
download:
	@$(BOARDS) -Action Download $(DOWNLOAD_OPTIONS)

all:
	@$(BOARDS) -Action Build -MakeCommand "$(MAKE)"

install:
	@$(BOARDS) -Action Install -MakeCommand "$(MAKE)"
