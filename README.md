# LT_IntegratedElectronics

主仓维护公共代码和单板清单。每个单板都是独立的 Git 仓库，由自己的 Makefile 选择 SDK、编译器和源文件。主仓用 [submodule.json](submodule.json) 管理这些仓库，无需执行 `git submodule` 命令。

## Windows 快速开始 · SR5E1E3

准备 64 位 Windows、Git for Windows 2.23+ 和 Windows PowerShell 5.1 或 PowerShell 7。建议使用较短且无空格的工程路径，例如 `D:\work`。无需预装 Make、StellarStudio 或 VS Code。

在 PowerShell 中执行以下命令。已有主仓时，进入主仓根目录，从 `.\setup.ps1 BOARD=SR5E1E3` 开始。

```powershell
git clone https://github.com/qhr0727/LT_IntegratedElectronics.git
Set-Location LT_IntegratedElectronics
.\setup.ps1 BOARD=SR5E1E3
.\build.ps1 BOARD=SR5E1E3
```

**安装、编译和烧录时都必须指定单板。** 三个脚本均支持 `BOARD=SR5E1E3` 或 `-Board SR5E1E3`。省略单板参数会报错。若 Windows PowerShell 提示禁止运行脚本，可在检查脚本并确认信任本仓库后执行 `Set-ExecutionPolicy -Scope Process RemoteSigned`，仅对当前窗口生效。

[setup.ps1](setup.ps1) 按 [工具清单](tools/toolchain.json) 从 [GitHub Releases](https://github.com/qhr0727/LT_IntegratedElectronics/releases) 下载工具包（约 211 MiB），校验各 ZIP 的 SHA-256，依次安装 Make 和配套命令、GNU Arm Embedded 10.3、OpenOCD、SVD。随后按 [单板清单](submodule.json) 下载或更新所选单板的代码和随仓 SDK。工具与缓存均保存在 Git 忽略的 `Toolchain/` 下，无需手动设置 PATH。

### 日常编译与烧录

初始化完成后，即可在主仓根目录离线编译和烧录。换一个 PowerShell 窗口也无需重新初始化。需要更新单板代码或依赖时，再次运行 `.\setup.ps1 BOARD=SR5E1E3`。

| 命令 | 用途 |
| --- | --- |
| `.\build.ps1 BOARD=SR5E1E3` | 增量编译，输出 `SR5E1E3/build/sr5e1/Config/core1/Debug/fireware.elf` 和 BIN、HEX 等文件 |
| `.\build.ps1 BOARD=SR5E1E3 -Rebuild` | 强制重编译，适用于更换目录、SDK 或工具链后 |
| `.\flash.ps1 BOARD=SR5E1E3 -WhatIf` | 预览操作，不连接硬件 |
| `.\flash.ps1 BOARD=SR5E1E3` | 编译成功后经 J-Link（JTAG）烧录、校验并复位运行。可加 `-Rebuild` |

**烧录前请确认目标板已供电、J-Link 接线正确、系统已安装兼容 OpenOCD 的 USB 驱动，并关闭正在使用探针的调试器。** 初始化不会安装驱动或写入开发板。

### VS Code 调试（可选）

用 VS Code 打开主仓根目录，安装推荐的 **Cortex-Debug** 扩展。在运行和调试中选择 **SR5E1E3: J-Link (OpenOCD)**，按 F5 自动编译、烧录并在 `main` 暂停。附加模式要求本地 ELF 与板上程序一致，**现有 OpenOCD 脚本在附加时仍会复位并清理部分 SRAM**。第三个配置使用可选的 SEGGER GDB Server，需另装支持 SR5E1 的版本并将 `JLinkGDBServerCL.exe` 所在目录加入 PATH。

### 缓存、离线安装与工具升级

- 在线安装优先使用 Windows 自带的 curl。未配置 `HTTPS_PROXY` 或 `ALL_PROXY` 时会读取 Windows 系统代理。连接中断后会在本次运行中尝试续传，最后回退到 PowerShell 下载。
- 重跑 `.\setup.ps1 BOARD=SR5E1E3` 时会同步单板代码，并跳过版本一致且关键文件齐全的工具。需要重新解压可加 `-Repair`，旧目录会保留为 `Toolchain/<名称>.backup-*`。若校验失败，请移走提示的损坏 ZIP 后重试。
- 离线使用 `.\setup.ps1 BOARD=SR5E1E3 -Offline` 时，必须已备好单板代码和 SDK。脚本仅检查本地代码，不执行 Git 同步。需要安装的工具包应放在 `Toolchain/release/<tag>/` 下，也可加 `-PackageDirectory D:\packages` 指向 ZIP 所在目录。单独指定 `-PackageDirectory` 只改变工具包来源，仍会联网同步单板。
- 维护者发布新版本时运行 `.\tools\package-toolchain.ps1 -StudioRoot D:\StellarStudio-7.0 -Tag toolchain-win-v2`。检查 `Toolchain/release/toolchain-win-v2/`，将四个 ZIP 上传到同名 GitHub Release，将生成的 `toolchain.json` 复制到 `tools/` 并提交。每次发布使用新标签，避免覆盖旧项目依赖的附件。

## 单板支持

`setup.ps1` 按 [单板清单](submodule.json) 选择单板。有工具链配置时先安装依赖，再同步代码。没有配置时跳过安装，只同步代码。例如，在主仓根目录运行 `.\setup.ps1 BOARD=S32K396` 即可下载或更新 `S32K396/`。加 `-Offline` 可仅检查本地源码。

已安装 Make 时，也可以用 `make download BOARD=S32K396` 只同步代码。此命令对所有单板都跳过工具链安装。S32K396 使用本机 CMake、Ninja 和 Arm GCC。执行 `.\build.ps1 BOARD=S32K396` 可构建 [S32K396 LAN8651 固件](docs/S32K396_LAN8651.md)。`flash.ps1` 目前仅支持 SR5E1E3。

为新板添加依赖时，在 [工具清单](tools/toolchain.json) 的 `boards` 下按板名列出包名，首项为 `coreutils`。各板可复用同一个包，独有的工具在 `packages` 中登记 ZIP 主文件名、SHA-256 及关键文件列表 `files`。新工具包还需加入打包脚本并上传到对应 Release。

SR5E1E3 统一编译 LAN8651 网络应用和片内 Flash。[src/main.c](src/main.c) 默认启动 LAN8651 和应用内的 [lwIP](app/lan8651/lwip/)，片内 Flash 保持未初始化。接收池配置和联调步骤见 [SPI 与 LAN8651 方案](docs/SPI_HAL_PORT_LAN8651_PLAN.md)。

| BOARD | 本地目录 | 说明 |
| --- | --- | --- |
| `SR5E1E3` | `SR5E1E3/` | 默认产物为 `build/sr5e1/Config/core1/Debug/fireware.elf`，路径相对单板目录 |
| `S32K396` | `S32K396/` | 远端仓库名为 `S32K369_code.git`，初始化只同步代码，构建产物在 `build/s32k396/` |

ST 工程默认使用单板仓内的 `SDK/ZFEVB_SR5E1E3/`。DMA1 和 DMA2 的中断归属分别由这份 SDK 与父仓 HAL 处理，详见 [单板移植指南](SR5E1E3/PORTING.md)。

## 强制更新单板代码

普通 `.\setup.ps1 BOARD=SR5E1E3` 保留本地改动。**强制更新会丢弃选中子仓里所有已暂存和未暂存的跟踪改动，包括刚用 `git add` 新增的文件。** 即使本地和远端提交相同也会清理。此操作仅影响指定单板，保留主仓、未跟踪文件、被忽略的构建产物和 `git stash`。如果更新会覆盖未跟踪文件或构建产物，Git 会停止切换。`-ForceBoard` 不能与 `-Offline` 合用。

```powershell
.\setup.ps1 BOARD=SR5E1E3 -ForceBoard
```

强制更新先获取远端分支，再切换到清单中 `branch` 的最新提交。这一次会忽略 `commit`，清单文件保持原样。下一次普通下载仍遵循 `commit`。本地分支上将失去引用的提交会保留在 `backup/download-<短哈希>` 分支中。该备份不包含未提交的改动。

## 单板清单

[单板配置脚本](tools/board-config.ps1) 读取 [submodule.json](submodule.json) 中的 JSON 数组，[子仓管理脚本](tools/boards.ps1) 负责同步代码。新增单板时添加一项，并把对应的下载目录加入主仓的 `.gitignore`。

| 字段 | 含义 |
| --- | --- |
| `name` | 唯一的单板名，与命令行 `BOARD` 对应 |
| `path` | 相对主仓的下载目录，用 `/` 分隔，各单板目录不能互相嵌套 |
| `url` | 子仓 Git 地址，应与本地 `origin` 一致 |
| `branch` | 跟踪的分支，例如 `main` |
| `commit` | 可省略或填空字符串。指定提交哈希时优先检出该提交，进入 detached HEAD。发布版本建议填写完整哈希 |

编辑清单后，重新运行指定单板的初始化命令（如 `.\setup.ps1 BOARD=SR5E1E3`）才会同步工作区。清空 `commit` 后会回到指定分支。已有分支只做快进更新，保留本地领先的提交。如果需要切换版本且工作区有改动，脚本会停止，先保存改动再重试。若正在其他开发分支上，请先自行切回清单指定的分支。
