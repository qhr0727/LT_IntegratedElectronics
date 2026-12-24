# S32DS → VS Code 配置同步

`tools/sync_vscode_config.py` 读取本工程 `.cproject`，生成 `c_cpp_properties.json`。
脚本同步工程中各构建配置的头文件路径、宏、C 标准、CPU/FPU、编译器及有关编译选项。
不修改 CT、S32DS 工程文件、源码或固件。

当前 `Debug_FLASH` 使用工程内的 `Toolchain/NXP/gcc-10.2-arm32-eabi-b1728/`（Windows 版 NXP GCC 10.2.0，Build 1728）。
S32DS 使用 `${ProjDirPath}` 定位工具链。VS Code 的 `compilerPath`、`--sysroot` 和
`includePath` 均以 `${workspaceFolder}` 为基准。若某个路径跨盘，无法写成相对路径，
同步任务会报错并保留上一份配置，避免写入本机盘符。
复制工程时请一并带上完整工具链目录。更换目录后，先在 S32DS 重新生成构建文件，
因为 `Debug_FLASH` 里的参数会展开为绝对路径。直接在该目录运行 GNU Make 时，
工程根目录的 `makefile.init` 会把这份 GCC 放在构建进程的 PATH 首位。

打开本工程文件夹时，任务 **S32DS: 自动同步 IntelliSense** 会启动监测；首次出现
VS Code 的自动任务提示时选择允许。尚未允许时，也可通过“任务: 运行任务”手动启动。
保存 `.cproject`、`s32ds_paths.json` 或同步脚本后，任务会在约一秒内读取磁盘上
的最新脚本并同步。内容不变时不重写。关闭窗口后任务结束。

也可以在工程根目录立即同步：

```powershell
python tools/sync_vscode_config.py
```

不要手工修改生成的 `c_cpp_properties.json`。本机 S32DS 专用路径变量集中在
`s32ds_paths.json`，更换 SDK 安装位置或新增路径变量时在这里更新；脚本也会监测此文件。
解析失败或路径不存在时保留上一份有效配置，并在自动任务输出中说明原因。

日常源码或 CT 生成的头文件内容变化，由 IntelliSense 自行刷新，不需要运行脚本。
VS Code 与 S32DS 的**当前构建配置选择仍独立**：若切换 Debug/Release、FLASH/RAM，
在 VS Code 状态栏选择对应的 C/C++ 配置。脚本不读取 S32DS 的运行状态。
当前脚本面向本工程的统一 C 编译选项；若以后使用单独的文件/子目录编译选项，
脚本会提示改用编译数据库，避免将文件专用宏错误应用到整个工程。

自动任务运行规则：[VS Code 官方说明](https://code.visualstudio.com/docs/debugtest/tasks#_control-automatic-task-execution)。
