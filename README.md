# LT_IntegratedElectronics

主仓维护公共代码和单板清单。每个单板都是独立的 Git 仓库，由自己的 Makefile 选择 SDK、编译器和源文件。主仓用 [submodule.json](submodule.json) 管理这些仓库，无需执行 `git submodule` 命令。

## 下载与构建

在主仓根目录打开 PowerShell。下载需要 Git 2.23 或更新版本、GNU Make 和 Windows PowerShell 5.1。编译还需将所选单板的编译器及其构建工具加入 `PATH`。

```powershell
make download
make all BOARD=SR5E1E3
```

只需要 ST 工程时可以执行 `make download BOARD=SR5E1E3`。编译只使用本地文件，主仓会在所选目录执行 `make all`。SR5E1E3 统一编译 LAN8651 网络应用和片内 Flash。[src/main.c](src/main.c) 默认启动 LAN8651 和应用内的 [lwIP](app/lan8651/lwip/)，片内 Flash 保持未初始化。接收池配置和联调步骤见 [SPI 与 LAN8651 方案](docs/SPI_HAL_PORT_LAN8651_PLAN.md)。更换目录或 SDK 后，可用 `make -B all BOARD=SR5E1E3` 强制重编译。

| BOARD | 本地目录 | 说明 |
| --- | --- | --- |
| `SR5E1E3` | `SR5E1E3/` | 默认产物为 `build/sr5e1/Config/core1/Debug/fireware.elf`，路径相对单板目录 |
| `S32K396` | `S32K396/` | 远端仓库名为 `S32K369_code.git`。空仓可以下载，待单板仓提供 Makefile 后即可构建 |

ST 工程使用 GNU Arm Embedded 10.3、GNU Make 和 GNU 命令行工具。若本机工具随 StellarStudio 7.0 安装，可在当前 PowerShell 会话中运行以下命令。使用独立工具链时按实际安装路径调整。

```powershell
$tools = 'C:\StellarStudio-7.0\SDKS\TOOLS-1.4.0'
$env:PATH = "$tools\HostTools\CoreUtils\bin;$tools\Toolchain\ARM\MINGW64_NT\10.3-2021.10\bin;$env:PATH"
```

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
