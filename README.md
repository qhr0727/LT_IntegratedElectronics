# LT_IntegratedElectronics

主仓维护公共代码和单板清单。每个单板都是独立的 Git 仓库，由自己的 Makefile 选择 SDK、编译器和源文件。主仓用 [submodule.json](submodule.json) 管理这些仓库，无需执行 `git submodule` 命令。

## Windows 快速开始 · SR5E1E3

准备 64 位 Windows、Git for Windows 2.23+ 和 Windows PowerShell 5.1 或 PowerShell 7。建议使用较短且无空格的工程路径，例如 `D:\work`。无需预装 Make、StellarStudio 或 VS Code。

```powershell
git clone https://github.com/qhr0727/LT_IntegratedElectronics.git
Set-Location LT_IntegratedElectronics
.\setup.ps1 BOARD=SR5E1E3
make download BOARD=SR5E1E3
.\build.ps1
```

已有主仓时，直接在根目录从 `.\setup.ps1 BOARD=SR5E1E3` 开始。若 Windows PowerShell 提示禁止运行脚本，可在检查脚本并确认信任本仓库后，先执行 `Set-ExecutionPolicy -Scope Process RemoteSigned`，仅对当前窗口生效。

1. **安装依赖**。运行 [setup.ps1](setup.ps1) 只安装所选单板的工具，不调用 Git，也不读取或改动单板目录。省略参数默认选择 SR5E1E3，也支持 `.\setup.ps1 -Board SR5E1E3`。首次安装会按 [工具清单](tools/toolchain.json) 从 [GitHub Releases](https://github.com/qhr0727/LT_IntegratedElectronics/releases) 下载约 211 MiB，校验每个 ZIP 的 SHA-256，依次安装 Make 和配套命令、GNU Arm Embedded 10.3、OpenOCD、SVD。
2. **下载代码**。在同一 PowerShell 窗口执行 `make download BOARD=SR5E1E3`，按 [单板清单](submodule.json) 下载或更新指定单板及随仓 SDK。已有代码且无需更新时可跳过。单独运行 `make download` 会同步全部单板，setup 的选板参数不会改变此行为。
3. **编译**。运行 `.\build.ps1`。若缺少单板或 SDK，脚本会提示下载命令，编译和烧录均不会主动联网。

工具与缓存均保存在 Git 忽略的 `Toolchain/` 下。setup 将 Make 所在目录加入当前 PowerShell 窗口的 PATH，不改用户或系统设置。新开窗口可直接编译和烧录。若要再次使用仓内 Make，可运行 `.\setup.ps1 -Offline` 或直接执行 `.\Toolchain\coreutils\bin\make.exe download BOARD=SR5E1E3`。

| 命令 | 用途 |
| --- | --- |
| `.\build.ps1` | 增量编译，输出 `SR5E1E3/build/sr5e1/Config/core1/Debug/fireware.elf` 和 BIN、HEX 等文件 |
| `.\build.ps1 -Rebuild` | 强制重编译，适用于更换目录、SDK 或工具链后 |
| `.\flash.ps1 -WhatIf` | 预览操作，不连接硬件 |
| `.\flash.ps1` | 编译成功后经 J-Link（JTAG）烧录、校验并复位运行。可加 `-Rebuild` |

**烧录前请确认目标板已供电、J-Link 接线正确、系统已安装兼容 OpenOCD 的 USB 驱动，并关闭正在使用探针的调试器。** 初始化不会安装驱动或写入开发板。

### VS Code 调试（可选）

用 VS Code 打开主仓根目录，安装推荐的 **Cortex-Debug** 扩展。在运行和调试中选择 **SR5E1E3: J-Link (OpenOCD)**，按 F5 自动编译、烧录并在 `main` 暂停。附加模式要求本地 ELF 与板上程序一致，**现有 OpenOCD 脚本在附加时仍会复位并清理部分 SRAM**。第三个配置使用可选的 SEGGER GDB Server，需另装支持 SR5E1 的版本并将 `JLinkGDBServerCL.exe` 所在目录加入 PATH。

### 缓存、离线安装与工具升级

- 在线安装优先使用 Windows 自带的 curl。未配置 `HTTPS_PROXY` 或 `ALL_PROXY` 时会读取 Windows 系统代理。连接中断后会在本次运行中尝试续传，最后回退到 PowerShell 下载。
- 重跑 `.\setup.ps1` 时会跳过版本一致且关键文件齐全的工具。需要重新解压可加 `-Repair`，旧目录会保留为 `Toolchain/<名称>.backup-*`。若校验失败，请移走提示的损坏 ZIP 后重试。
- 离线安装依赖只需主仓和所选板的工具包。可复制 `Toolchain/release/<tag>/` 后运行 `.\setup.ps1 BOARD=SR5E1E3 -Offline`，也可加 `-PackageDirectory D:\packages` 指向 ZIP 所在目录。离线编译需提前用 `make download BOARD=SR5E1E3` 准备好代码。
- 维护者发布新版本时运行 `.\tools\package-toolchain.ps1 -StudioRoot D:\StellarStudio-7.0 -Tag toolchain-win-v2`。检查 `Toolchain/release/toolchain-win-v2/`，将四个 ZIP 上传到同名 GitHub Release，将生成的 `toolchain.json` 复制到 `tools/` 并提交。每次发布使用新标签，避免覆盖旧项目依赖的附件。

## 原有 Make 入口与其他单板

当前仅 SR5E1E3 配置了工具包，`build.ps1` 和 `flash.ps1` 也面向该板。选择未配置的板会在下载前报错。为新板添加依赖时，在 [工具清单](tools/toolchain.json) 的 `boards` 下按板名列出包名，首项为 `coreutils`。各板可复用同一个包，独有的工具在 `packages` 中登记 ZIP 主文件名、SHA-256 及关键文件列表 `files`。新工具包还需加入打包脚本并上传到对应 Release。

使用原有 Make 流程时，可在当前窗口设置编译器路径。

```powershell
$env:PATH = "$PWD\Toolchain\coreutils\bin;$PWD\Toolchain\arm-gcc\bin;$env:PATH"
make download BOARD=SR5E1E3
make all BOARD=SR5E1E3
```

省略下载命令中的 `BOARD` 会同步所有单板。SR5E1E3 统一编译 LAN8651 网络应用和片内 Flash。[src/main.c](src/main.c) 默认启动 LAN8651 和应用内的 [lwIP](app/lan8651/lwip/)，片内 Flash 保持未初始化。接收池配置和联调步骤见 [SPI 与 LAN8651 方案](docs/SPI_HAL_PORT_LAN8651_PLAN.md)。

| BOARD | 本地目录 | 说明 |
| --- | --- | --- |
| `SR5E1E3` | `SR5E1E3/` | 默认产物为 `build/sr5e1/Config/core1/Debug/fireware.elf`，路径相对单板目录 |
| `S32K396` | `S32K396/` | 远端仓库名为 `S32K369_code.git`。可用 `make download BOARD=S32K396` 获取代码，尚未配置自动安装依赖 |

ST 工程默认使用单板仓内的 `SDK/ZFEVB_SR5E1E3/`。DMA1 和 DMA2 的中断归属分别由这份 SDK 与父仓 HAL 处理，详见 [单板移植指南](SR5E1E3/PORTING.md)。

## 强制更新单板代码

普通 `make download` 保留本地改动。**强制更新会丢弃选中子仓里所有已暂存和未暂存的跟踪改动，包括刚用 `git add` 新增的文件。** 即使本地和远端提交相同也会清理。未指定 `BOARD` 时处理清单中的全部单板，保留主仓、未跟踪文件、被忽略的构建产物和 `git stash`。如果更新会覆盖未跟踪文件或构建产物，Git 会停止切换。

```powershell
make download FORCE=1 BOARD=SR5E1E3
make download FORCE=1
```

强制更新先获取远端分支，再切换到清单中 `branch` 的最新提交。这一次会忽略 `commit`，清单文件保持原样。下一次普通下载仍遵循 `commit`。本地分支上将失去引用的提交会保留在 `backup/download-<短哈希>` 分支中。该备份不包含未提交的改动。

## 单板清单

[子仓管理脚本](tools/boards.ps1) 读取 JSON 数组。新增单板时添加一项，并把对应的下载目录加入主仓的 `.gitignore`。

| 字段 | 含义 |
| --- | --- |
| `name` | 唯一的单板名，与命令行 `BOARD` 对应 |
| `path` | 相对主仓的下载目录，用 `/` 分隔，各单板目录不能互相嵌套 |
| `url` | 子仓 Git 地址，应与本地 `origin` 一致 |
| `branch` | 跟踪的分支，例如 `main` |
| `commit` | 可省略或填空字符串。指定提交哈希时优先检出该提交，进入 detached HEAD。发布版本建议填写完整哈希 |

编辑清单后再次执行 `make download` 才会同步工作区。清空 `commit` 后会回到指定分支。已有分支只做快进更新，保留本地领先的提交。如果需要切换版本且工作区有改动，脚本会停止，先保存改动再重试。若正在其他开发分支上，请先自行切回清单指定的分支。
