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

# PLATFORM_MK 由单板目录中的 Makefile 加载。
ifeq ($(BOARD),SR5E1E3)
export PLATFORM_MK ?= ../tools/sr5e1e3/platform.mk
endif

BOARDS = "$(POWERSHELL)" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy RemoteSigned -File tools/boards.ps1 -BoardName "$(BOARD)"

.PHONY: download all install
download:
	@$(BOARDS) -Action Download

all:
	@$(BOARDS) -Action Build -MakeCommand "$(MAKE)"

install:
	@$(BOARDS) -Action Install -MakeCommand "$(MAKE)"
